#include <stdarg.h>
#include "windef.h"
#include "winbase.h"
#include "winternl.h"
#ifndef WC_CONSOLE_EXIT
#define WC_CONSOLE_EXIT 42
#endif
unsigned long wincarry_entry(void *parameter);
static void *volatile anchor=(void *)&wincarry_entry;
unsigned long wincarry_entry(void *parameter){
    if(anchor!=(void *)&wincarry_entry||!GetCurrentProcessId()||!GetCurrentThreadId()||!GetModuleHandleW(0))ExitProcess(1);
    SetLastError(0x1234);if(GetLastError()!=0x1234)ExitProcess(2);
    HANDLE heap=GetProcessHeap();if(!heap)ExitProcess(3);
    unsigned char *block=HeapAlloc(heap,HEAP_ZERO_MEMORY,256);if(!block)ExitProcess(4);
    for(unsigned i=0;i<256;++i)if(block[i])ExitProcess(5);
    if(!HeapFree(heap,0,block))ExitProcess(6);
    HANDLE event=CreateEventW(0,TRUE,FALSE,0),copy=0,limited=0;
    if(!event)ExitProcess(7);
    EVENT_BASIC_INFORMATION info;ULONG returned=0;
    if(NtQueryEvent(event,EventBasicInformation,&info,sizeof(info),&returned)||returned!=sizeof(info)||info.EventType!=NotificationEvent||info.EventState)ExitProcess(8);
    if(NtQueryEvent(event,EventBasicInformation,&info,1,&returned)!=(NTSTATUS)0xc0000004||returned!=8)ExitProcess(9);
    if(NtQueryEvent(event,EventBasicInformation,(void *)1,8,&returned)!=(NTSTATUS)0xc0000005)ExitProcess(10);
    if(!DuplicateHandle(GetCurrentProcess(),event,GetCurrentProcess(),&copy,0,FALSE,DUPLICATE_SAME_ACCESS)||!copy||copy==event)ExitProcess(11);
    if(!DuplicateHandle(GetCurrentProcess(),event,GetCurrentProcess(),&limited,EVENT_MODIFY_STATE,FALSE,0))ExitProcess(12);
    if(NtQueryEvent(limited,EventBasicInformation,&info,8,0)!=(NTSTATUS)0xc0000022)ExitProcess(13);
    HANDLE rejected=0;
    if(NtDuplicateObject((HANDLE)-1,event,(HANDLE)-1,&rejected,0,0,DUPLICATE_CLOSE_SOURCE|DUPLICATE_SAME_ACCESS)!=(NTSTATUS)0xc00000bb||rejected)ExitProcess(14);
    if(!SetEvent(copy)||NtQueryEvent(event,EventBasicInformation,&info,8,0)||!info.EventState)ExitProcess(15);
    if(!CloseHandle(event)||NtQueryEvent(copy,EventBasicInformation,&info,8,0)||!info.EventState)ExitProcess(16);
    if(!ResetEvent(copy)||NtQueryEvent(copy,EventBasicInformation,&info,8,0)||info.EventState)ExitProcess(17);
    if(!CloseHandle(copy)||!CloseHandle(limited))ExitProcess(18);
    if(NtQueryEvent(copy,EventBasicInformation,&info,8,0)!=(NTSTATUS)0xc0000008)ExitProcess(19);
    if(NtDuplicateObject((HANDLE)-1,copy,(HANDLE)-1,&rejected,0,0,2)!=(NTSTATUS)0xc0000008||rejected)ExitProcess(20);
    HANDLE automatic=CreateEventW(0,FALSE,TRUE,0);
    if(!automatic||NtQueryEvent(automatic,EventBasicInformation,&info,8,0)||info.EventType!=SynchronizationEvent||!info.EventState||!CloseHandle(automatic))ExitProcess(21);
    HANDLE waits[2]={CreateEventW(0,FALSE,TRUE,0),CreateEventW(0,TRUE,FALSE,0)};
    if(!waits[0]||!waits[1])ExitProcess(22);
    if(WaitForMultipleObjects(2,waits,TRUE,0)!=WAIT_TIMEOUT)ExitProcess(23);
    if(NtQueryEvent(waits[0],EventBasicInformation,&info,8,0)||!info.EventState)ExitProcess(24);
    if(!SetEvent(waits[1])||WaitForMultipleObjects(2,waits,TRUE,0)!=WAIT_OBJECT_0)ExitProcess(25);
    if(WaitForSingleObject(waits[0],0)!=WAIT_TIMEOUT)ExitProcess(26);
    if(WaitForMultipleObjects(2,waits,FALSE,0)!=WAIT_OBJECT_0+1)ExitProcess(27);
    if(WaitForSingleObject(waits[1],0)!=WAIT_OBJECT_0||!ResetEvent(waits[1]))ExitProcess(28);
    if(WaitForSingleObject(waits[1],3)!=WAIT_TIMEOUT)ExitProcess(29);
    LARGE_INTEGER before,after,frequency;
    // Warm both clock gateways before measuring the actual relative wait.
    if(NtQueryPerformanceCounter(&before,&frequency)||frequency.QuadPart<=0)ExitProcess(56);
    if(WaitForSingleObject(waits[1],1)!=WAIT_TIMEOUT)ExitProcess(57);
    if(NtQueryPerformanceCounter(&before,0)||WaitForSingleObject(waits[1],20)!=WAIT_TIMEOUT||NtQueryPerformanceCounter(&after,0))ExitProcess(58);
    LONGLONG elapsed=after.QuadPart-before.QuadPart;
    if(elapsed<frequency.QuadPart/50||elapsed>frequency.QuadPart*2)ExitProcess(59);
    HANDLE sync=0;
    if(!DuplicateHandle((HANDLE)-1,waits[1],(HANDLE)-1,&sync,SYNCHRONIZE,FALSE,0))ExitProcess(30);
    if(!SetEvent(waits[1])||WaitForSingleObject(sync,0)!=WAIT_OBJECT_0||!CloseHandle(sync))ExitProcess(31);
    LARGE_INTEGER zero;zero.QuadPart=0;
    if(NtWaitForSingleObject((HANDLE)0x777777,0,&zero)!=(NTSTATUS)0xc0000008)ExitProcess(32);
    if(NtWaitForSingleObject(waits[1],0,(void *)1)!=(NTSTATUS)0xc0000005)ExitProcess(33);
    if(NtWaitForSingleObject(waits[1],1,&zero)!=(NTSTATUS)0xc00000bb)ExitProcess(34);
    if(NtWaitForSingleObject(waits[1],0,0)!=(NTSTATUS)0xc00000bb)ExitProcess(35);
    LARGE_INTEGER excessive;excessive.QuadPart=-10000001;
    if(NtWaitForSingleObject(waits[1],0,&excessive)!=(NTSTATUS)0xc00000bb)ExitProcess(36);
    excessive.QuadPart=1;
    if(NtWaitForSingleObject(waits[1],0,&excessive)!=(NTSTATUS)0xc00000bb)ExitProcess(37);
    HANDLE guarded=CreateEventW(0,FALSE,TRUE,0);
    if(!guarded||NtWaitForSingleObject(guarded,1,&zero)!=(NTSTATUS)0xc00000bb||
       NtWaitForSingleObject(guarded,0,0)!=(NTSTATUS)0xc00000bb||
       NtWaitForSingleObject(guarded,0,&excessive)!=(NTSTATUS)0xc00000bb)ExitProcess(60);
    if(NtQueryEvent(guarded,EventBasicInformation,&info,8,0)||!info.EventState||
       WaitForSingleObject(guarded,0)!=WAIT_OBJECT_0||WaitForSingleObject(guarded,0)!=WAIT_TIMEOUT||!CloseHandle(guarded))ExitProcess(61);
    if(NtWaitForMultipleObjects(2,(void *)1,WaitAll,0,&zero)!=(NTSTATUS)0xc0000005)ExitProcess(38);
    if(!CloseHandle(waits[0])||!CloseHandle(waits[1]))ExitProcess(39);
    if(NtWaitForSingleObject(waits[0],0,&zero)!=(NTSTATUS)0xc0000008)ExitProcess(40);
    HANDLE mutex=CreateMutexW(0,FALSE,0),semaphore=CreateSemaphoreW(0,1,2,0);
    if(!mutex||!semaphore)ExitProcess(41);
    HANDLE alias=0;
    if(!DuplicateHandle((HANDLE)-1,semaphore,(HANDLE)-1,&alias,0,FALSE,DUPLICATE_SAME_ACCESS))ExitProcess(62);
    HANDLE aliased[]={semaphore,alias};
    if(NtWaitForMultipleObjects(2,aliased,WaitAll,0,&zero)!=(NTSTATUS)0xc000000d||!CloseHandle(alias))ExitProcess(63);
    if(ReleaseMutex(mutex)||GetLastError()!=ERROR_NOT_OWNER)ExitProcess(43);
    if(WaitForSingleObject(mutex,0)!=WAIT_OBJECT_0||WaitForSingleObject(mutex,0)!=WAIT_OBJECT_0)ExitProcess(44);
    MUTANT_BASIC_INFORMATION mi;returned=0;
    if(NtQueryMutant(mutex,MutantBasicInformation,&mi,sizeof(mi),&returned)||returned!=sizeof(mi)||mi.CurrentCount!=-1||!mi.OwnedByCaller||mi.AbandonedState)ExitProcess(45);
    if(!ReleaseMutex(mutex)||!ReleaseMutex(mutex))ExitProcess(46);
    if(NtQueryMutant(mutex,MutantBasicInformation,&mi,sizeof(mi),0)||mi.CurrentCount!=1||mi.OwnedByCaller)ExitProcess(47);
    if(WaitForSingleObject(semaphore,0)!=WAIT_OBJECT_0||WaitForSingleObject(semaphore,0)!=WAIT_TIMEOUT)ExitProcess(48);
    LONG previous=-1;
    if(!ReleaseSemaphore(semaphore,2,&previous)||previous!=0)ExitProcess(49);
    if(ReleaseSemaphore(semaphore,1,0)||GetLastError()!=ERROR_TOO_MANY_POSTS)ExitProcess(50);
    SEMAPHORE_BASIC_INFORMATION si;returned=0;
    if(NtQuerySemaphore(semaphore,SemaphoreBasicInformation,&si,sizeof(si),&returned)||returned!=sizeof(si)||si.CurrentCount!=2||si.MaximumCount!=2)ExitProcess(51);
    if(NtReleaseSemaphore(semaphore,0,0)!=(NTSTATUS)0xc000000d)ExitProcess(52);
    if(NtQuerySemaphore(semaphore,SemaphoreBasicInformation,(void *)1,8,0)!=(NTSTATUS)0xc0000005)ExitProcess(53);
    if(NtQueryMutant(mutex,MutantBasicInformation,&mi,1,0)!=(NTSTATUS)0xc0000004)ExitProcess(54);
    if(!CloseHandle(mutex)||!CloseHandle(semaphore))ExitProcess(55);
    HANDLE selfThread=0,selfProcess=0,noQuery=0;
    if(!DuplicateHandle((HANDLE)-1,(HANDLE)-2,(HANDLE)-1,&selfThread,THREAD_QUERY_INFORMATION|SYNCHRONIZE,FALSE,0)||
       !DuplicateHandle((HANDLE)-1,(HANDLE)-1,(HANDLE)-1,&selfProcess,PROCESS_QUERY_INFORMATION,FALSE,0))ExitProcess(64);
    THREAD_BASIC_INFORMATION threadInfo;PROCESS_BASIC_INFORMATION processInfo;
    if(NtQueryInformationThread(selfThread,ThreadBasicInformation,&threadInfo,sizeof(threadInfo),0)||threadInfo.TebBaseAddress!=NtCurrentTeb())ExitProcess(65);
    if(NtQueryInformationProcess(selfProcess,ProcessBasicInformation,&processInfo,sizeof(processInfo),0)||processInfo.PebBaseAddress!=NtCurrentTeb()->Peb)ExitProcess(66);
    if(!DuplicateHandle((HANDLE)-1,selfProcess,(HANDLE)-1,&noQuery,SYNCHRONIZE,FALSE,0)||
       NtQueryInformationProcess(noQuery,ProcessBasicInformation,&processInfo,sizeof(processInfo),0)!=(NTSTATUS)0xc0000022)ExitProcess(67);
    if(!CloseHandle(noQuery)||!CloseHandle(selfProcess)||!CloseHandle(selfThread))ExitProcess(68);
    if(NtQueryInformationThread(selfThread,ThreadBasicInformation,&threadInfo,sizeof(threadInfo),0)!=(NTSTATUS)0xc0000008)ExitProcess(69);
    if(NtQueryInformationProcess(selfProcess,ProcessBasicInformation,&processInfo,sizeof(processInfo),0)!=(NTSTATUS)0xc0000008)ExitProcess(70);
    if(!NtCurrentTeb()->Peb->ApiSetMap)ExitProcess(71);
    HMODULE contract=LoadLibraryW(L"api-ms-win-core-synch-l1-2-0.dll");
    if(!contract||!GetProcAddress(contract,"WaitForSingleObject")||!FreeLibrary(contract))ExitProcess(72);
    void *sharedTable=(void *)1;returned=0;
    if(NtQuerySystemInformation((SYSTEM_INFORMATION_CLASS)0xf00d,&sharedTable,sizeof(sharedTable),&returned)!=(NTSTATUS)0xc00000bb||sharedTable||returned!=8)ExitProcess(73);
    HANDLE readOnly=CreateFileW(L"C:\\wine-console.exe",GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(readOnly==INVALID_HANDLE_VALUE)ExitProcess(74);
    BYTE signature[2];DWORD bytesRead=0;
    if(!ReadFile(readOnly,signature,2,&bytesRead,0)||bytesRead!=2||signature[0]!='M'||signature[1]!='Z'||!CloseHandle(readOnly))ExitProcess(75);
    if(CreateFileW(L"C:\\wincarry-must-not-create.log",GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0)!=INVALID_HANDLE_VALUE||GetLastError()!=ERROR_ACCESS_DENIED)ExitProcess(76);
    UNICODE_STRING fileName;OBJECT_ATTRIBUTES fileAttributes;IO_STATUS_BLOCK fileStatus;
    RtlInitUnicodeString(&fileName,L"C:\\wine-console.exe");InitializeObjectAttributes(&fileAttributes,&fileName,OBJ_CASE_INSENSITIVE,0,0);
    if(NtCreateFile((void *)1,FILE_READ_DATA,&fileAttributes,&fileStatus,0,0,1,FILE_OPEN,0,0,0)!=(NTSTATUS)0xc0000005)ExitProcess(77);
    ExitProcess(WC_CONSOLE_EXIT);
}
