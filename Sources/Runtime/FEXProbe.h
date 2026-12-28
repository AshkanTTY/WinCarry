#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
int wc_fex_is_linked(void);
int wc_fex_smoke(void);
typedef struct { uint64_t base, size; } WCGuestRange;
typedef uint32_t (*WCGuestService)(void *opaque, uint64_t number, const uint64_t registers[16]);
typedef int (*WCGuestAccess)(void *opaque,uint64_t address,uint64_t size,int writing);
typedef int (*WCGuestExecutable)(void *opaque,uint64_t address,WCGuestRange *range,int *writable);
typedef int (*WCGuestCodeChange)(void *opaque,WCGuestRange *range);
typedef struct { uint64_t entry, stack, teb, arguments[4]; uint32_t expected; uint64_t escapeStack; WCGuestAccess access; WCGuestExecutable executable; WCGuestCodeChange codeChange; } WCGuestEntry;
// Restricted frontend for mapped x64 diagnostics. Guest pages remain non-native-executable.
int wc_fex_execute_x64(uint64_t entry, uint64_t stack, const WCGuestRange *ranges, size_t count);
int wc_fex_execute_services(uint64_t entry, uint64_t stack, const WCGuestRange *ranges, size_t count, WCGuestService service, void *opaque);
int wc_fex_execute_environment(const WCGuestEntry *entry, const WCGuestRange *ranges, size_t count, WCGuestService service, void *opaque);
#ifdef WINCARRY_HOST_SMOKE
int wc_fex_test_exception_cleanup(void);
#endif
#ifdef __cplusplus
}
#endif
