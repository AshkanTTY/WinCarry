#include "EmbeddedServer.h"
#include <assert.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static void wait_test(const char *nls,const char *storage)
{
    WCWineSession *s=wc_wineserver_open(nls,storage);assert(s);
    uint32_t handles[2]={0};int state=1,manual=0;
    assert(wc_wineserver_event(s,0,0x1f0003,&handles[0],0,&state)==0);
    state=0;assert(wc_wineserver_event(s,0,0x1f0003,&handles[1],1,&state)==0);
    assert(wc_wineserver_poll(s,handles,2,1)==0x102);
    // Failed WaitAll must not consume the first auto-reset event.
    assert(wc_wineserver_query_event(s,handles[0],&manual,&state)==0&&state&&!manual);
    assert(wc_wineserver_event(s,1,0,&handles[1],0,&state)==0);
    assert(wc_wineserver_poll(s,handles,2,1)==0);
    assert(wc_wineserver_poll(s,handles,1,0)==0x102);
    assert(wc_wineserver_poll(s,handles,2,0)==1);
    assert(wc_wineserver_poll(s,handles+1,1,0)==0); // Manual event stays set.
    uint32_t limited=0,sync=0;
    assert(wc_wineserver_duplicate(s,handles[1],2,0,0,&limited)==0);
    uint32_t granted=0;
    assert(wc_wineserver_handle_access(s,limited,&granted)==0&&granted==2);
    assert(wc_wineserver_poll(s,&limited,1,0)==0xc0000022);
    assert(wc_wineserver_duplicate(s,handles[1],0x100000,0,0,&sync)==0);
    assert(wc_wineserver_handle_access(s,sync,&granted)==0&&granted==0x100000);
    assert(wc_wineserver_poll(s,&sync,1,0)==0);
    assert(wc_wineserver_query_event(s,sync,&manual,&state)==0xc0000022);
    assert(wc_wineserver_poll(s,NULL,1,0)==0xc000000d);
    assert(wc_wineserver_poll(s,handles,0,0)==0xc000000d);
    assert(wc_wineserver_poll(s,handles,65,0)==0xc000000d);
    assert(wc_wineserver_poll(s,handles,1,2)==0xc000000d);
    for(unsigned i=0;i<2;++i)assert(wc_wineserver_event(s,4,0,handles+i,0,&state)==0);
    assert(wc_wineserver_event(s,4,0,&limited,0,&state)==0);
    assert(wc_wineserver_handle_access(s,limited,&granted)==0xc0000008&&granted==0);
    assert(wc_wineserver_event(s,4,0,&sync,0,&state)==0);
    assert(wc_wineserver_poll(s,handles,1,0)==0xc0000008);
    WCWineSyncState result;uint32_t mutex=0,semaphore=0;
    assert(wc_wineserver_sync(s,WC_MUTEX_CREATE,0x1f0001,&mutex,0,0,&result)==0);
    assert(wc_wineserver_sync(s,WC_MUTEX_RELEASE,0,&mutex,0,0,&result)==0xc0000046);
    assert(wc_wineserver_poll(s,&mutex,1,0)==0);
    assert(wc_wineserver_poll(s,&mutex,1,0)==0); // Recursive acquisition.
    assert(wc_wineserver_sync(s,WC_MUTEX_QUERY,0,&mutex,0,0,&result)==0&&result.count==-1&&result.owned&&!result.abandoned);
    assert(wc_wineserver_sync(s,WC_MUTEX_RELEASE,0,&mutex,0,0,&result)==0&&result.count==-1);
    assert(wc_wineserver_sync(s,WC_MUTEX_RELEASE,0,&mutex,0,0,&result)==0&&result.count==0);
    assert(wc_wineserver_sync(s,WC_MUTEX_QUERY,0,&mutex,0,0,&result)==0&&result.count==1&&!result.owned);
    assert(wc_wineserver_sync(s,WC_SEMAPHORE_CREATE,0x1f0003,&semaphore,1,2,&result)==0);
    uint32_t alias=0;
    assert(wc_wineserver_duplicate(s,semaphore,0,0,2,&alias)==0&&alias!=semaphore);
    uint32_t aliased[]={semaphore,alias};
    assert(wc_wineserver_poll(s,aliased,2,1)==0xc000000d);
    assert(wc_wineserver_sync(s,WC_SEMAPHORE_QUERY,0,&semaphore,0,0,&result)==0&&result.count==1);
    assert(wc_wineserver_event(s,4,0,&alias,0,&state)==0);
    assert(wc_wineserver_poll(s,&semaphore,1,0)==0);
    assert(wc_wineserver_poll(s,&semaphore,1,0)==0x102);
    assert(wc_wineserver_sync(s,WC_SEMAPHORE_RELEASE,0,&semaphore,2,0,&result)==0&&result.count==0);
    assert(wc_wineserver_sync(s,WC_SEMAPHORE_RELEASE,0,&semaphore,1,0,&result)==0xc0000047);
    assert(wc_wineserver_sync(s,WC_SEMAPHORE_RELEASE,0,&semaphore,0,0,&result)==0xc000000d);
    assert(wc_wineserver_sync(s,WC_SEMAPHORE_QUERY,0,&semaphore,0,0,&result)==0&&result.count==2&&result.maximum==2);
    assert(wc_wineserver_event(s,4,0,&semaphore,0,&state)==0);
    assert(wc_wineserver_event(s,4,0,&mutex,0,&state)==0);
    wc_wineserver_close(s);
}

static void namespace_test(const char *nls,const char *storage)
{
    static const uint16_t machine[]=u"\\Registry\\Machine";
    static const uint16_t missing[]=u"Missing-WinCarry-Fixture";
    static const uint16_t directory[]=u"\\KernelObjects";
    WCWineSession *session=wc_wineserver_open(nls,storage);assert(session);
    uint32_t key=0,handle=0;int state=0;
    uint32_t event=0,copy=0,limited=0;int manual=0;
    assert(wc_wineserver_event(session,0,0x1f0003,&event,1,&state)==0&&event);
    assert(wc_wineserver_query_event(session,event,&manual,&state)==0&&manual&&!state);
    assert(wc_wineserver_duplicate(session,event,0,0,2,&copy)==0&&copy&&copy!=event);
    assert(wc_wineserver_duplicate(session,event,2,0,0,&limited)==0&&limited);
    assert(wc_wineserver_query_event(session,limited,&manual,&state)==0xc0000022u);
    assert(wc_wineserver_event(session,1,0,&copy,0,&state)==0);
    assert(wc_wineserver_query_event(session,event,&manual,&state)==0&&manual&&state==1);
    assert(wc_wineserver_event(session,4,0,&event,0,&state)==0);
    assert(wc_wineserver_query_event(session,copy,&manual,&state)==0&&state==1);
    uint32_t rejected=0;
    assert(wc_wineserver_duplicate(session,copy,0,0,3,&rejected)==0xc00000bbu&&!rejected);
    assert(wc_wineserver_event(session,4,0,&copy,0,&state)==0);
    assert(wc_wineserver_event(session,4,0,&limited,0,&state)==0);
    assert(wc_wineserver_duplicate(session,copy,0,0,2,&rejected)==0xc0000008u&&!rejected);
    assert(wc_wineserver_query_event(session,copy,&manual,&state)==0xc0000008u);
    assert(wc_wineserver_open_name(session,0,0,1,0x40,machine,sizeof(machine)-2,&key)==0 && key);
    assert(wc_wineserver_open_name(session,0,key,1,0x40,missing,sizeof(missing)-2,&handle)==0xc0000034u && !handle);
    assert(wc_wineserver_open_name(session,0,0xffff0000,1,0x40,missing,sizeof(missing)-2,&handle)==0xc0000008u);
    static const uint16_t child[]=u"WinCarry-Startup-Test";
    uint32_t created=0;
    uint32_t status=wc_wineserver_create_key(session,key,1,0x40,1,child,sizeof(child)-2,&created);
    assert((status==0||status==0x40000000u)&&created);
    static const uint16_t valueName[]=u"Value";uint32_t valueType=4,valueData=42;size_t valueSize=4;
    assert(wc_wineserver_value(session,1,created,valueName,sizeof(valueName)-2,&valueType,&valueData,&valueSize)==0xc0000022u);
    assert(wc_wineserver_event(session,4,0,&created,0,&state)==0);
    assert(wc_wineserver_create_key(session,key,3,0x40,1,child,sizeof(child)-2,&created)==0x40000000u&&created);
    valueSize=4;assert(wc_wineserver_value(session,1,created,valueName,sizeof(valueName)-2,&valueType,&valueData,&valueSize)==0);
    valueSize=0;valueType=0;assert(wc_wineserver_value(session,0,created,valueName,sizeof(valueName)-2,&valueType,NULL,&valueSize)==0&&valueSize==4&&valueType==4);
    valueData=0;valueSize=4;assert(wc_wineserver_value(session,0,created,valueName,sizeof(valueName)-2,&valueType,&valueData,&valueSize)==0&&valueData==42&&valueSize==4);
    assert(wc_wineserver_event(session,4,0,&created,0,&state)==0);
    assert(wc_wineserver_create_key(session,key,1,0x40,0,child,4082,&created)==0xc000000du);
    assert(wc_wineserver_event(session,4,0,&key,0,&state)==0);
    assert(wc_wineserver_open_name(session,1,0,1,0x40,directory,sizeof(directory)-2,&handle)==0 && handle);
    assert(wc_wineserver_event(session,4,0,&handle,0,&state)==0);
    assert(wc_wineserver_open_name(session,0,0,1,0x40,machine,4098,&handle)==0xc000000du);
    uint32_t token=0;unsigned char sid[68]={},pseudo[68]={};size_t length=0,pseudoLength=0;
    assert(wc_wineserver_open_token(session,0xffffffff,8,0,0,&token)==0&&token);
    assert(wc_wineserver_token_user(session,token,sid,4,&length)==0xc0000023u&&length>4&&sid[0]==0);
    assert(wc_wineserver_token_user(session,token,sid,sizeof(sid),&length)==0&&sid[0]==1&&length==8+4*(size_t)sid[1]);
    assert(wc_wineserver_token_user(session,0xfffffffa,pseudo,sizeof(pseudo),&pseudoLength)==0&&length==pseudoLength&&!memcmp(sid,pseudo,length));
    assert(wc_wineserver_event(session,4,0,&token,0,&state)==0);
    assert(wc_wineserver_token_user(session,token,sid,sizeof(sid),&length)==0xc0000008u);
    assert(wc_wineserver_open_token(session,0xfffffffe,8,0,1,&token)==0xc000007cu&&!token);
    assert(wc_wineserver_token_user(session,0xfffffffa,sid,69,&length)==0xc000000du);
    uint32_t enumerated=0,next=0;
    assert(wc_wineserver_next_thread(session,0xffffffff,0,0x800,0,0,&enumerated)==0&&enumerated);
    assert(wc_wineserver_next_thread(session,0xffffffff,enumerated,0x800,0,0,&next)==0x8000001au&&!next);
    assert(wc_wineserver_event(session,4,0,&enumerated,0,&state)==0);
    assert(wc_wineserver_next_thread(session,0xffffffff,enumerated,0x800,0,0,&next)==0xc0000008u);
    assert(wc_wineserver_terminate_self(session,0,42)==0);
    assert(wc_wineserver_terminate_self(session,1,42)==0);
    wc_wineserver_close(session);
}

static int descriptors(void)
{
    int result = 0;
    for (int fd = 0; fd < 1024; ++fd) if (fcntl(fd, F_GETFD) >= 0) ++result;
    return result;
}

int main(int argc, char **argv)
{
    assert(argc == 3);
    char before[4096], after[4096], message[512];
    assert(getcwd(before, sizeof(before)));
    int steady = -1;
    for (int i = 0; i < 20; ++i)
    {
        int result = wc_wineserver_probe(argv[1], argv[2], message, sizeof(message));
        printf("Wine server test %d: %d (%s)\n", i + 1, result, message);
        if (result != 42) return 1;
        namespace_test(argv[1],argv[2]);
        wait_test(argv[1],argv[2]);
        assert(getcwd(after, sizeof(after)) && !strcmp(before, after));
        int count = descriptors();
        if (steady < 0) steady = count;
        assert(count == steady);
    }
    puts("Real Wine server: 20 process/thread sessions and event/key/directory/token lifecycles passed; CWD and descriptor count stable");
    puts("Atomic Wine waits: WaitAny index, WaitAll auto-reset atomicity, manual state, synchronize-only rights, invalid/closed handles and repeated cleanup passed");
    puts("Wine mutex/semaphore: recursion, ownership, counts, consumption, WaitAll alias rejection, overflow and invalid release passed");
    char other[4096];
    assert(snprintf(other, sizeof(other), "%s/other", argv[2]) < sizeof(other));
    assert(!mkdir(other, 0700) || access(other, F_OK) == 0);
    assert(wc_wineserver_open(argv[1], other) == NULL);
    assert(wc_wineserver_probe(argv[1], argv[2], message, sizeof(message)) == 42);
    assert(descriptors() == steady);
    puts("Different storage directory rejected without poisoning the existing session namespace");
#ifdef WINCARRY_SERVER_TESTS
    extern void wc_wineserver_test_fail_next_init(void);
    wc_wineserver_test_fail_next_init();
    assert(wc_wineserver_probe(argv[1], argv[2], message, sizeof(message)) == -1);
    assert(descriptors() == steady);
    assert(wc_wineserver_probe(argv[1], argv[2], message, sizeof(message)) == 42);
    assert(descriptors() == steady);
    puts("Dispatcher-driven thread destruction and subsequent session recovery passed");
#endif
    return 0;
}
