/* Original x64 Windows program exercising Wine code and server-backed NT APIs. */
typedef __SIZE_TYPE__ size_t;
typedef unsigned long ULONG;
typedef long NTSTATUS;
typedef void *HANDLE;
__declspec(dllimport) size_t __stdcall RtlCompareMemory(const void *, const void *, size_t);
__declspec(dllimport) NTSTATUS __stdcall NtCreateEvent(HANDLE *, ULONG, void *, int, unsigned char);
__declspec(dllimport) NTSTATUS __stdcall NtSetEvent(HANDLE, long *);
__declspec(dllimport) NTSTATUS __stdcall NtResetEvent(HANDLE, long *);
__declspec(dllimport) NTSTATUS __stdcall NtQueryEvent(HANDLE, int, void *, ULONG, ULONG *);
__declspec(dllimport) NTSTATUS __stdcall NtClose(HANDLE);
unsigned long wincarry_entry(void);
static void * volatile relocation_anchor = (void *)&wincarry_entry;
unsigned long wincarry_entry(void)
{
    const unsigned char a[] = {1,2,3,4}, b[] = {1,2,9,4};
    HANDLE event = 0;
    struct { long type, state; } info = {0};
    ULONG length = 0;
    long previous = -1;
    if (relocation_anchor != (void *)&wincarry_entry || RtlCompareMemory(a,b,4) != 2) return 1;
    if ((ULONG)NtCreateEvent((HANDLE *)1,0x1f0003,0,0,0) != 0xc0000005UL) return 10;
    if ((ULONG)NtCreateEvent(&event,0x1f0003,(void *)1,0,0) != 0xc00000bbUL) return 11;
    if (NtCreateEvent(&event, 0x1f0003, 0, 0, 0) || !event) return 2;
    if ((ULONG)NtSetEvent(event,(long *)1) != 0xc0000005UL) return 12;
    if (NtQueryEvent(event,0,&info,sizeof(info),&length) || info.state || info.type || length != sizeof(info)) return 3;
    if (NtSetEvent(event,&previous) || previous) return 4;
    if ((ULONG)NtQueryEvent(event,0,(void *)1,sizeof(info),0) != 0xc0000005UL) return 13;
    if (NtQueryEvent(event,0,&info,sizeof(info),0) || info.state != 1) return 5;
    if (NtResetEvent(event,&previous) || previous != 1) return 6;
    if (NtQueryEvent(event,0,&info,sizeof(info),0) || info.state) return 7;
    if (NtClose(event)) return 8;
    if ((ULONG)NtQueryEvent(event,0,&info,sizeof(info),0) != 0xc0000008UL) return 9;
    return 42;
}
