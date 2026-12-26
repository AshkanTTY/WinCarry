/* Original WinCarry embedding of the Wine library's actual request dispatcher.
 * No fork, desktop bootstrap service, process-wide signal setup, or CWD change.
 * All server objects are owned by this serial boundary. Only the protocol
 * operations below are admitted until an actual guest scheduler is supplied.
 */
#include "config.h"
#include "EmbeddedServer.h"
#include "WinCarryServerInternal.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "ntstatus.h"
#include "winternl.h"
#include "file.h"
#include "process.h"
#include "request.h"
#include "unicode.h"

const char *wc_wine_version(void) { return PACKAGE_VERSION; }

int debug_level = 0, foreground = 1;
timeout_t master_socket_timeout = TIMEOUT_INFINITE;
const char *server_argv0 = "WinCarry-embedded-server";
static pthread_mutex_t boundary_mutex = PTHREAD_MUTEX_INITIALIZER;
static _Thread_local jmp_buf *active_guard;
static int initialized, poisoned;
static char *nls_path;
static unsigned int temporary_serial, registry_creations;
#ifdef WINCARRY_SERVER_TESTS
static int fail_next_init;
void wc_wineserver_test_fail_next_init(void) { fail_next_init = 1; }
#endif

_Noreturn void wc_server_abort(void)
{
    poisoned = 1;
    if (active_guard) longjmp(*active_guard, 1);
    abort(); /* No Wine work is permitted outside the guarded boundary. */
}

const char *wc_server_nls_directory(void) { return nls_path; }

int wc_server_temporary_mapping(file_pos_t size)
{
    char name[64];
    int descriptor = -1, attempt;
    if (size > (file_pos_t)INT64_MAX) { set_error(STATUS_INVALID_PARAMETER); return -1; }
    for (attempt = 0; attempt < 64; ++attempt)
    {
        snprintf(name, sizeof(name), ".wincarry-mapping-%u", ++temporary_serial);
        descriptor = openat(server_dir_fd, name, O_CREAT | O_EXCL | O_RDWR | O_CLOEXEC, 0600);
        if (descriptor >= 0) break;
        if (errno != EEXIST) break;
    }
    if (descriptor < 0) { file_set_error(); return -1; }
    if (unlinkat(server_dir_fd, name, 0) || ftruncate(descriptor, (off_t)size))
    {
        file_set_error(); close(descriptor); return -1;
    }
    return descriptor;
}

static int make_pair(int pair[2])
{
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) return 0;
    for (int i = 0; i < 2; ++i)
    {
        fcntl(pair[i], F_SETFD, FD_CLOEXEC);
        fcntl(pair[i], F_SETFL, O_NONBLOCK);
        int yes = 1;
        setsockopt(pair[i], SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
    }
    return 1;
}

static int transfer(int fd, void *buffer, size_t size, int writing)
{
    struct timespec start, now;
    clock_gettime(CLOCK_MONOTONIC, &start);
    size_t done = 0;
    while (done < size)
    {
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (now.tv_sec - start.tv_sec >= 2) return 0;
        ssize_t count = writing ? write(fd, (char *)buffer + done, size - done) : read(fd, (char *)buffer + done, size - done);
        if (count > 0) { done += (size_t)count; continue; }
        if (!count) return 0;
        if (errno == EINTR) continue;
        if (errno != EAGAIN && errno != EWOULDBLOCK) return 0;
        struct pollfd pending = {fd, writing ? POLLOUT : POLLIN, 0};
        if (poll(&pending, 1, 50) < 0 && errno != EINTR) return 0;
    }
    return 1;
}

static int allowed(enum request request)
{
    switch (request)
    {
        case REQ_init_first_thread: case REQ_create_event: case REQ_event_op:
        case REQ_query_event: case REQ_close_handle: case REQ_open_key: case REQ_open_directory: case REQ_open_token: case REQ_get_token_sid: case REQ_create_key: case REQ_get_next_thread: return 1;
        default: return 0;
    }
}

static int transact_io(struct thread *thread, int request_fd, int reply_fd,
                    union generic_request *request, union generic_reply *reply, const void *data, size_t size,
                    void *output,size_t capacity,size_t *received)
{
    memset(reply, 0, sizeof(*reply));
    if(received)*received=0;
    if (capacity>4096 || (capacity&&!output) || size > 4096 || (size && !data) || !allowed(request->request_header.req))
    {
        reply->reply_header.error = STATUS_NOT_SUPPORTED;
        return 1;
    }
    request->request_header.request_size = size;
    request->request_header.reply_size = capacity;
    if (!transfer(request_fd, request, sizeof(*request), 1)) return 0;
    if (size && !transfer(request_fd,(void *)data,size,1)) return 0;
    read_request(thread); /* The real Wine dispatcher and object implementations. */
    if (thread->state == TERMINATED) { reply->reply_header.error = STATUS_THREAD_IS_TERMINATING; return 0; }
    if (!transfer(reply_fd, reply, sizeof(*reply), 0)) return 0;
    if (reply->reply_header.reply_size > capacity) return 0;
    if(!transfer(reply_fd,output,reply->reply_header.reply_size,0))return 0;
    if(received)*received=reply->reply_header.reply_size;
    return 1;
}

static int transact_data(struct thread *thread,int request_fd,int reply_fd,
                    union generic_request *request,union generic_reply *reply,const void *data,size_t size)
{
    unsigned char ignored[32];
    return transact_io(thread,request_fd,reply_fd,request,reply,data,size,ignored,sizeof(ignored),NULL);
}

static int transact(struct thread *thread,int request_fd,int reply_fd,
                    union generic_request *request,union generic_reply *reply)
{
    return transact_data(thread,request_fd,reply_fd,request,reply,NULL,0);
}

static int initialize(const char *nls, const char *storage)
{
    if (initialized) {
        struct stat existing, requested;
        int candidate = open(storage, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
        if (candidate < 0) return 0;
        int same = !strcmp(nls_path, nls) && !fstat(config_dir_fd, &existing) && !fstat(candidate, &requested) &&
            existing.st_dev == requested.st_dev && existing.st_ino == requested.st_ino;
        close(candidate);
        return same;
    }
    nls_path = strdup(nls);
    if (!nls_path) return 0;
    config_dir_fd = open(storage, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (config_dir_fd < 0) return 0;
    server_dir_fd = dup(config_dir_fd);
    if (server_dir_fd < 0) return 0;
    set_current_time();
    server_start_time = current_time;
    init_memory();
    native_machine = IMAGE_FILE_MACHINE_ARM64;
    supported_machines[0] = IMAGE_FILE_MACHINE_ARM64;
    supported_machines[1] = IMAGE_FILE_MACHINE_AMD64;
    supported_machines_count = 2;
    init_directories(load_intl_file());
    wc_server_init_registry();
    initialized = 1;
    return 1;
}

struct WCWineSession {
    struct process *process;
    struct thread *thread;
    int messages[2], requests[2], replies[2], waits[2];
    unsigned int pid, tid;
};
void wc_wineserver_identity(const WCWineSession *session,uint32_t *process,uint32_t *thread)
{
    if(process)*process=session?session->pid:0;
    if(thread)*thread=session?session->tid:0;
}

static void close_session(WCWineSession *session)
{
    if (!poisoned) {
        if (session->thread) {
            session->thread->unix_pid = session->thread->unix_tid = -1;
            session->process->unix_pid = -1;
            if (session->thread->state != TERMINATED) kill_thread(session->thread, 0);
            release_object(session->thread);
        }
        if (session->process) release_object(session->process);
    }
    current = NULL;
    for (int i = 0; i < 2; ++i) {
        if (session->messages[i] >= 0) close(session->messages[i]);
        if (session->requests[i] >= 0) close(session->requests[i]);
        if (session->replies[i] >= 0) close(session->replies[i]);
        if (session->waits[i] >= 0) close(session->waits[i]);
    }
    free(session);
}

WCWineSession *wc_wineserver_open(const char *nls, const char *storage)
{
    WCWineSession *session = calloc(1, sizeof(*session));
    if (!session) return NULL;
    for (int i = 0; i < 2; ++i) session->messages[i] = session->requests[i] = session->replies[i] = session->waits[i] = -1;
    pthread_mutex_lock(&boundary_mutex);
    jmp_buf guard;
    active_guard = &guard;
    if (setjmp(guard) || poisoned) goto failed;
    if (!nls || !storage) goto failed;
    if (!initialize(nls, storage)) { if (!initialized) poisoned = 1; goto failed; }
    if (!make_pair(session->messages) || !make_pair(session->requests) || !make_pair(session->replies) || !make_pair(session->waits)) goto failed;
    session->process = create_process(session->messages[0], NULL, 0, NULL, NULL, NULL, 0, NULL);
    session->messages[0] = -1;
    if (!session->process) goto failed;
    session->thread = create_thread(session->requests[0], session->process, NULL);
    session->requests[0] = -1;
    if (!session->thread) goto failed;
    grab_object(session->thread);
    int server_reply = session->replies[0], server_wait = session->waits[0];
    session->replies[0] = session->waits[0] = -1;
    if (thread_add_inflight_fd(session->thread, 100, server_reply) < 0) { close(server_wait); goto failed; }
#ifdef WINCARRY_SERVER_TESTS
    if (fail_next_init) { fail_next_init = 0; close(server_wait); }
    else
#endif
    if (thread_add_inflight_fd(session->thread, 101, server_wait) < 0) goto failed;
    union generic_request request = {0};
    union generic_reply reply = {0};
    request.request_header.req = REQ_init_first_thread;
    request.init_first_thread_request.unix_pid = -1;
    request.init_first_thread_request.unix_tid = -1;
    request.init_first_thread_request.reply_fd = 100;
    request.init_first_thread_request.wait_fd = 101;
    if (!transact(session->thread, session->requests[1], session->replies[1], &request, &reply) || reply.reply_header.error) goto failed;
    session->pid = reply.init_first_thread_reply.pid; session->tid = reply.init_first_thread_reply.tid;
    if (!session->pid || !session->tid) goto failed;
    active_guard = NULL;
    pthread_mutex_unlock(&boundary_mutex);
    return session;
failed:
    close_session(session);
    active_guard = NULL;
    pthread_mutex_unlock(&boundary_mutex);
    return NULL;
}

uint32_t wc_wineserver_event(WCWineSession *session, int operation, uint32_t access,
                            uint32_t *handle, int manual, int *state)
{
    volatile uint32_t status = STATUS_UNSUCCESSFUL;
    pthread_mutex_lock(&boundary_mutex);
    jmp_buf guard;
    active_guard = &guard;
    if (setjmp(guard) || poisoned || !session || !handle || !state) goto finished;
    if (session->thread->state == TERMINATED) { status = STATUS_THREAD_IS_TERMINATING; goto finished; }
    union generic_request request = {0};
    union generic_reply reply = {0};
    switch (operation) {
        case 0:
            request.request_header.req = REQ_create_event;
            request.create_event_request.access = access;
            request.create_event_request.manual_reset = !!manual;
            request.create_event_request.initial_state = !!*state;
            break;
        case 1: case 2:
            request.request_header.req = REQ_event_op;
            request.event_op_request.handle = *handle;
            request.event_op_request.op = operation == 1 ? SET_EVENT : RESET_EVENT;
            break;
        case 3:
            request.request_header.req = REQ_query_event;
            request.query_event_request.handle = *handle;
            break;
        case 4:
            request.request_header.req = REQ_close_handle;
            request.close_handle_request.handle = *handle;
            break;
        default: status = STATUS_NOT_SUPPORTED; goto finished;
    }
    if (!transact(session->thread, session->requests[1], session->replies[1], &request, &reply)) goto finished;
    status = reply.reply_header.error;
    if (!status) {
        if (operation == 0) *handle = reply.create_event_reply.handle;
        if (operation == 1 || operation == 2) *state = reply.event_op_reply.state;
        if (operation == 3) *state = reply.query_event_reply.state;
    }
finished:
    active_guard = NULL;
    pthread_mutex_unlock(&boundary_mutex);
    return status;
}

uint32_t wc_wineserver_open_name(WCWineSession *session,int kind,uint32_t parent,uint32_t access,
    uint32_t attributes,const uint16_t *name,size_t bytes,uint32_t *handle)
{
    volatile uint32_t status=STATUS_UNSUCCESSFUL;
    if (!handle || bytes>4096 || bytes%2 || (bytes && !name)) return STATUS_INVALID_PARAMETER;
    *handle=0;
    if (kind!=0 && kind!=1) return STATUS_NOT_SUPPORTED;
    pthread_mutex_lock(&boundary_mutex);
    jmp_buf guard; active_guard=&guard;
    if (setjmp(guard) || poisoned || !session) goto finished;
    if (session->thread->state==TERMINATED) {status=STATUS_THREAD_IS_TERMINATING;goto finished;}
    union generic_request request={0}; union generic_reply reply={0};
    if (kind==0) {
        request.request_header.req=REQ_open_key;
        request.open_key_request.parent=parent;request.open_key_request.access=access;
        request.open_key_request.attributes=attributes;
    } else {
        request.request_header.req=REQ_open_directory;
        request.open_directory_request.rootdir=parent;request.open_directory_request.access=access;
        request.open_directory_request.attributes=attributes;
    }
    if (!transact_data(session->thread,session->requests[1],session->replies[1],&request,&reply,name,bytes)) goto finished;
    status=reply.reply_header.error;
    if (!status) *handle=kind==0?reply.open_key_reply.hkey:reply.open_directory_reply.handle;
finished:
    active_guard=NULL;pthread_mutex_unlock(&boundary_mutex);return status;
}

uint32_t wc_wineserver_create_key(WCWineSession *session,uint32_t parent,uint32_t access,uint32_t attributes,
    uint32_t options,const uint16_t *name,size_t bytes,uint32_t *handle)
{
    volatile uint32_t status=STATUS_UNSUCCESSFUL;
    if(!handle||bytes>4080||bytes%2||(bytes&&!name))return STATUS_INVALID_PARAMETER;
    *handle=0;
    if(options&~REG_OPTION_VOLATILE)return STATUS_NOT_SUPPORTED;
    unsigned char data[4096]={0};
    struct object_attributes attributes_data={parent,attributes|OBJ_OPENIF|OBJ_CASE_INSENSITIVE,0,bytes};
    memcpy(data,&attributes_data,sizeof(attributes_data));
    if(bytes)memcpy(data+sizeof(attributes_data),name,bytes);
    size_t length=(sizeof(attributes_data)+bytes+3)&~(size_t)3;
    pthread_mutex_lock(&boundary_mutex);
    jmp_buf guard;active_guard=&guard;
    if(setjmp(guard)||poisoned||!session)goto finished;
    if(session->thread->state==TERMINATED){status=STATUS_THREAD_IS_TERMINATING;goto finished;}
    // Diagnostic-sized namespace; a future persistent prefix needs its own quota.
    if(registry_creations>=1024){status=STATUS_INSUFFICIENT_RESOURCES;goto finished;}
    union generic_request request={0};union generic_reply reply={0};
    request.request_header.req=REQ_create_key;request.create_key_request.access=access;
    request.create_key_request.options=options;
    if(!transact_data(session->thread,session->requests[1],session->replies[1],&request,&reply,data,length))goto finished;
    status=reply.reply_header.error;
    if(status==STATUS_SUCCESS||status==STATUS_OBJECT_NAME_EXISTS)*handle=reply.create_key_reply.hkey;
    if(status==STATUS_SUCCESS)++registry_creations;
finished:
    active_guard=NULL;pthread_mutex_unlock(&boundary_mutex);return status;
}

uint32_t wc_wineserver_open_token(WCWineSession *session,uint32_t handle,uint32_t access,
    uint32_t attributes,uint32_t flags,uint32_t *token)
{
    volatile uint32_t status=STATUS_UNSUCCESSFUL;
    if(!token)return STATUS_INVALID_PARAMETER;
    *token=0;
    if(flags&~(OPEN_TOKEN_THREAD|OPEN_TOKEN_AS_SELF))return STATUS_NOT_SUPPORTED;
    pthread_mutex_lock(&boundary_mutex);
    jmp_buf guard;active_guard=&guard;
    if(setjmp(guard)||poisoned||!session)goto finished;
    if(session->thread->state==TERMINATED){status=STATUS_THREAD_IS_TERMINATING;goto finished;}
    union generic_request request={0};union generic_reply reply={0};
    request.request_header.req=REQ_open_token;
    request.open_token_request.handle=handle;request.open_token_request.access=access;
    request.open_token_request.attributes=attributes;request.open_token_request.flags=flags;
    if(!transact(session->thread,session->requests[1],session->replies[1],&request,&reply))goto finished;
    status=reply.reply_header.error;if(!status)*token=reply.open_token_reply.token;
finished:
    active_guard=NULL;pthread_mutex_unlock(&boundary_mutex);return status;
}

uint32_t wc_wineserver_token_user(WCWineSession *session,uint32_t token,void *sid,size_t capacity,size_t *length)
{
    volatile uint32_t status=STATUS_UNSUCCESSFUL;
    if(!length||capacity>68||(capacity&&!sid))return STATUS_INVALID_PARAMETER;
    *length=0;
    pthread_mutex_lock(&boundary_mutex);
    jmp_buf guard;active_guard=&guard;
    if(setjmp(guard)||poisoned||!session)goto finished;
    if(session->thread->state==TERMINATED){status=STATUS_THREAD_IS_TERMINATING;goto finished;}
    union generic_request request={0};union generic_reply reply={0};size_t received=0;
    request.request_header.req=REQ_get_token_sid;
    request.get_token_sid_request.handle=token;request.get_token_sid_request.which_sid=TokenUser;
    if(!transact_io(session->thread,session->requests[1],session->replies[1],&request,&reply,NULL,0,sid,capacity,&received))goto finished;
    status=reply.reply_header.error;*length=reply.get_token_sid_reply.sid_len;
    if(!status&&received!=*length)status=STATUS_UNSUCCESSFUL;
finished:
    active_guard=NULL;pthread_mutex_unlock(&boundary_mutex);return status;
}

uint32_t wc_wineserver_next_thread(WCWineSession *session,uint32_t process,uint32_t last,uint32_t access,
    uint32_t attributes,uint32_t flags,uint32_t *handle)
{
    volatile uint32_t status=STATUS_UNSUCCESSFUL;
    if(!handle)return STATUS_INVALID_PARAMETER;*handle=0;
    pthread_mutex_lock(&boundary_mutex);
    jmp_buf guard;active_guard=&guard;
    if(setjmp(guard)||poisoned||!session)goto finished;
    if(session->thread->state==TERMINATED){status=STATUS_THREAD_IS_TERMINATING;goto finished;}
    union generic_request request={0};union generic_reply reply={0};
    request.request_header.req=REQ_get_next_thread;
    request.get_next_thread_request.process=process;request.get_next_thread_request.last=last;
    request.get_next_thread_request.access=access;request.get_next_thread_request.attributes=attributes;request.get_next_thread_request.flags=flags;
    if(!transact(session->thread,session->requests[1],session->replies[1],&request,&reply))goto finished;
    status=reply.reply_header.error;if(!status)*handle=reply.get_next_thread_reply.handle;
finished:
    active_guard=NULL;pthread_mutex_unlock(&boundary_mutex);return status;
}

void wc_wineserver_close(WCWineSession *session)
{
    if (!session) return;
    pthread_mutex_lock(&boundary_mutex);
    jmp_buf guard;
    active_guard = &guard;
    if (!setjmp(guard)) close_session(session);
    active_guard = NULL;
    pthread_mutex_unlock(&boundary_mutex);
}

int wc_wineserver_probe(const char *nls, const char *storage, char *message, size_t capacity)
{
    WCWineSession *session = wc_wineserver_open(nls, storage);
    if (!session) {
        if (message && capacity) snprintf(message, capacity, "Wine server session initialization failed");
        return -1;
    }
    unsigned pid = session->pid, tid = session->tid;
    uint32_t handle = 0, status;
    int state = 0, result = -1;
    if ((status = wc_wineserver_event(session, 0, EVENT_ALL_ACCESS, &handle, 1, &state)) || !handle) goto finished;
    for (int step = 0; step < 3; ++step) {
        if (step && (status = wc_wineserver_event(session, step, 0, &handle, 0, &state))) goto finished;
        if ((status = wc_wineserver_event(session, 3, 0, &handle, 0, &state)) || state != (step == 1)) goto finished;
    }
    if ((status = wc_wineserver_event(session, 4, 0, &handle, 0, &state))) goto finished;
    if (wc_wineserver_event(session, 3, 0, &handle, 0, &state) != STATUS_INVALID_HANDLE) goto finished;
    if (wc_wineserver_event(session, 99, 0, &handle, 0, &state) != STATUS_NOT_SUPPORTED) goto finished;
    result = 42;
finished:
    wc_wineserver_close(session);
    if (message && capacity) {
        if (result == 42) snprintf(message, capacity, "Wine server process %u/thread %u: event lifecycle passed; scheduler unavailable", pid, tid);
        else snprintf(message, capacity, "Wine server protocol failed: NTSTATUS 0x%08x", status);
    }
    return result;
}
