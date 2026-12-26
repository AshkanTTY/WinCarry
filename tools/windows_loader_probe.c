/* Original Windows PE test. No CRT, OS syscalls, artwork, or third-party payload. */
typedef __SIZE_TYPE__ size_t;
__declspec(dllimport) size_t __stdcall RtlCompareMemory(const void *, const void *, size_t);
unsigned long wincarry_entry(void);
/* Exercise an actual DIR64 relocation as well as the imported API call. */
static void * volatile relocation_anchor = (void *)&wincarry_entry;

unsigned long wincarry_entry(void)
{
    if (relocation_anchor != (void *)&wincarry_entry) return 4;
    const unsigned char a[] = { 1, 2, 3, 4, 5, 6 };
    const unsigned char b[] = { 1, 2, 9, 4, 5, 6 };
    if (RtlCompareMemory(a, a, sizeof(a)) != sizeof(a)) return 1;
    if (RtlCompareMemory(a, b, sizeof(a)) != 2) return 2;
    if (RtlCompareMemory(a, b, 0) != 0) return 3;
    return 42;
}
