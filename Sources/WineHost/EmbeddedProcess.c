/* Original WinCarry process policy for Wine server objects in one iOS app.
 * Virtual Wine PIDs are never passed to kill(), ptrace(), or task_for_pid().
 * Cross-process debugging and suspension require an actual guest scheduler;
 * until that exists those operations fail explicitly.
 */
#include "config.h"
#include <errno.h>
#include <signal.h>
#include "ntstatus.h"
#include "winternl.h"
#include "process.h"
#include "thread.h"

void init_tracing_mechanism(void) {}
void init_process_tracing(struct process *process) { (void)process; }
void finish_process_tracing(struct process *process) { (void)process; }
void sigchld_callback(void) {}
void init_thread_context(struct thread *thread) { (void)thread; }
void get_thread_context(struct thread *thread, struct context_data *context, unsigned int flags)
{
    (void)thread; (void)context; (void)flags;
    set_error(STATUS_NOT_SUPPORTED);
}
void set_thread_context(struct thread *thread, const struct context_data *context, unsigned int flags)
{
    (void)thread; (void)context; (void)flags;
    set_error(STATUS_NOT_SUPPORTED);
}
int send_thread_signal(struct thread *thread, int signal)
{
    (void)thread; (void)signal;
    errno = ENOTSUP;
    return -1;
}
int read_process_memory(struct process *process, client_ptr_t address, data_size_t size, char *data)
{
    (void)process; (void)address; (void)size; (void)data;
    set_error(STATUS_NOT_SUPPORTED);
    return 0;
}
int write_process_memory(struct process *process, client_ptr_t address, data_size_t size,
                         const char *data, data_size_t *written)
{
    (void)process; (void)address; (void)size; (void)data;
    *written = 0;
    set_error(STATUS_NOT_SUPPORTED);
    return 0;
}
