#include <stdarg.h>
#include "windef.h"
#include "winternl.h"
#ifdef WC_STOP_UNIX
__declspec(dllimport) NTSTATUS (WINAPI *__wine_unix_call_dispatcher)(ULONGLONG,ULONG,void *);
#endif
unsigned long wincarry_entry(void);
static void * volatile anchor=(void *)&wincarry_entry;
unsigned long wincarry_entry(void){
    if(anchor!=(void *)&wincarry_entry)return 1;
    MEMORY_BASIC_INFORMATION info;SIZE_T length=0;
    if(NtQueryVirtualMemory((HANDLE)-1,(void *)&NtDeleteKey,MemoryBasicInformation,&info,sizeof(info),&length))return 2;
    void *base=info.AllocationBase;SIZE_T size=info.RegionSize;ULONG previous=0;
    if(NtProtectVirtualMemory((HANDLE)-1,&base,&size,2,&previous))return 3;
    // NtDeleteKey is deliberately unimplemented. Controlled stop must still work
    // while all ntdll image pages are read-only.
#ifdef WC_STOP_UNIX
    static const char message[]="WinCarry Unix debug-write fixture\n";
    struct {const char *text;ULONG length;} parameters={message,sizeof(message)-1};
    if(__wine_unix_call_dispatcher(0,2,&parameters)!=sizeof(message)-1)return 5;
    parameters.text=(const char *)1;
    if((ULONG)__wine_unix_call_dispatcher(0,2,&parameters)!=0xc0000005UL)return 6;
    if((ULONG)__wine_unix_call_dispatcher(0,2,(void *)1)!=0xc0000005UL)return 7;
    __wine_unix_call_dispatcher(0,0xeeee,0);
#elif defined(WC_STOP_SYSTEM_CLASS)
    NtQuerySystemInformation((SYSTEM_INFORMATION_CLASS)0xffffffff,0,0,0);
#else
    NtDeleteKey(0);
#endif
    return 4;
}
