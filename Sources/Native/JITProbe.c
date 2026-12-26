#include "WinCarryNative.h"
#include <TargetConditionals.h>
#include <stdint.h>
#include <string.h>
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>
#include <libkern/OSCacheControl.h>
#include <sys/sysctl.h>
#include <mach/mach.h>
extern int csops(pid_t, unsigned int, void *, size_t);
#endif

#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR && defined(__aarch64__)
static void *pool_rx = 0, *pool_rw = 0;
static size_t pool_size = 64 * 1024 * 1024, pool_cursor = 16384;
static int pool_verified = 0;

// StikDebug's published universal protocol. These calls must never run without
// the exact script attached; the coordinator establishes that acquisition flow.
__attribute__((noinline, optnone, naked))
static void *wc_prepare_region(void *address, size_t length) {
    __asm__("mov x16, #1\n" "brk #0xf00d\n" "ret\n");
}
__attribute__((noinline, optnone, naked))
static void wc_detach_script(void) {
    __asm__("mov x16, #0\n" "brk #0xf00d\n" "ret\n");
}
#endif

uint32_t wc_signing_flags(void) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR
    uint32_t flags = 0;
    return csops(getpid(), 0, &flags, sizeof(flags)) == 0 ? flags : 0;
#else
    return 0;
#endif
}

int wc_development_signed(void) { return (wc_signing_flags() & 0x00000004u) != 0; }

int wc_debugger_attached(void) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR
    int mib[] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid() };
    struct kinfo_proc process = {0};
    size_t size = sizeof(process);
    return sysctl(mib, 4, &process, &size, 0, 0) == 0 && size == sizeof(process)
        && (process.kp_proc.p_flag & P_TRACED) != 0;
#else
    return 0;
#endif
}

int wc_jit_pool_ready(void) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR && defined(__aarch64__)
    return pool_verified;
#else
    return 0;
#endif
}

int wc_prepare_jit_pool(void) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR && defined(__aarch64__)
    if (pool_verified) return 42;
    if (!wc_development_signed()) return -2;
    if (!(wc_signing_flags() & 0x10000000u)) return -3;
    int txm = wc_txm_state();
    if (txm < 0) return -4;
    if (txm == 1 && !wc_debugger_attached()) return -9;
    vm_address_t rx = 0, rw = 0;
    int result = -6;
    if (txm == 1) {
        // The debug connection allocates and prepares RX before the RW alias exists.
        rx = (vm_address_t)wc_prepare_region(0, pool_size);
    } else if (vm_allocate(mach_task_self(), &rx, pool_size, VM_FLAGS_ANYWHERE) != KERN_SUCCESS) {
        return -6;
    }
    if (rx) {
        vm_prot_t current = 0, maximum = 0;
        kern_return_t remap = vm_remap(mach_task_self(), &rw, pool_size, 0,
            VM_FLAGS_ANYWHERE, mach_task_self(), rx, FALSE, &current, &maximum, VM_INHERIT_NONE);
        if (remap == KERN_SUCCESS) {
            // Keep each mapping W^X: RW is never executable and RX is never writable.
            kern_return_t write = vm_protect(mach_task_self(), rw, pool_size, FALSE, VM_PROT_READ | VM_PROT_WRITE);
            kern_return_t execute = vm_protect(mach_task_self(), rx, pool_size, FALSE, VM_PROT_READ | VM_PROT_EXECUTE);
            if (write == KERN_SUCCESS && execute == KERN_SUCCESS) {
                pool_rx = (void *)rx; pool_rw = (void *)rw; result = 0;
            } else { result = -7; }
        }
    }
    // Complete the script protocol even if alias setup failed, so it does not keep waiting.
    if (txm == 1) wc_detach_script();
    if (result != 0) {
        if (rw) vm_deallocate(mach_task_self(), rw, pool_size);
        if (rx) vm_deallocate(mach_task_self(), rx, pool_size);
        pool_rx = pool_rw = 0;
        return result;
    }
    const uint32_t program[] = { 0x52800540u, 0xd65f03c0u };
    memcpy(pool_rw, program, sizeof(program));
    sys_icache_invalidate(pool_rx, sizeof(program));
    int value = ((int (*)(void))pool_rx)();
    pool_verified = value == 42;
    return pool_verified ? 42 : -8;
#else
    return -1;
#endif
}

void *wc_jit_allocate_executable(uint64_t size) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR && defined(__aarch64__)
    if (!pool_verified || size == 0 || size > pool_size) return 0;
    size_t rounded = ((size_t)size + 16383) & ~(size_t)16383;
    if (rounded > pool_size - pool_cursor) return 0;
    void *result = (char *)pool_rx + pool_cursor;
    pool_cursor += rounded;
    return result;
#else
    return 0;
#endif
}

int64_t wc_jit_write_offset(void) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR && defined(__aarch64__)
    return (int64_t)((uintptr_t)pool_rw - (uintptr_t)pool_rx);
#else
    return 0;
#endif
}

void wc_jit_reset_smoke_cursor(void) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR && defined(__aarch64__)
    pool_cursor = 16384;
#endif
}

int wc_jit_pool_contains(const void *address, uint64_t size) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR && defined(__aarch64__)
    uintptr_t start = (uintptr_t)address, base = (uintptr_t)pool_rx;
    return pool_verified && start >= base && start - base <= pool_size && size <= pool_size - (start - base);
#else
    return 0;
#endif
}

int wc_txm_state(void) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR
    // Same device-tree capability used by StikJIT. Resolve IOKit dynamically
    // because its declarations are not part of the public iOS SDK.
    void *library = dlopen("/System/Library/Frameworks/IOKit.framework/IOKit", RTLD_LAZY | RTLD_LOCAL);
    if (!library) return -1;
    typedef unsigned int (*entry_fn)(unsigned int, const char *);
    typedef CFTypeRef (*property_fn)(unsigned int, CFStringRef, CFAllocatorRef, uint32_t);
    typedef int (*release_fn)(unsigned int);
    entry_fn entry = (entry_fn)dlsym(library, "IORegistryEntryFromPath");
    property_fn property = (property_fn)dlsym(library, "IORegistryEntryCreateCFProperty");
    release_fn release = (release_fn)dlsym(library, "IOObjectRelease");
    int result = -1;
    if (entry && property && release) {
        unsigned int object = entry(0, "IODeviceTree:/chosen/memory-map");
        if (object) {
            CFTypeRef keys = property(object, CFSTR("IORegistryEntryPropertyKeys"), kCFAllocatorDefault, 0);
            if (keys && CFGetTypeID(keys) == CFArrayGetTypeID()) {
                CFArrayRef array = (CFArrayRef)keys;
                result = CFArrayContainsValue(array, CFRangeMake(0, CFArrayGetCount(array)), CFSTR("TXM")) ? 1 : 0;
            }
            if (keys) CFRelease(keys);
            release(object);
        }
    }
    dlclose(library);
    return result;
#else
    return 2;
#endif
}

int wc_jit_probe(void) {
#if TARGET_OS_IOS && !TARGET_OS_SIMULATOR && defined(__aarch64__)
    if (pool_verified) {
        const uint32_t program[] = { 0x52800540u, 0xd65f03c0u };
        memcpy(pool_rw, program, sizeof(program));
        sys_icache_invalidate(pool_rx, sizeof(program));
        return ((int (*)(void))pool_rx)() == 42 ? 42 : -8;
    }
    if (!wc_development_signed()) return -2;
    if (!(wc_signing_flags() & 0x10000000u)) return -3;
    int txm = wc_txm_state();
    if (txm < 0) return -4;
    // TXM requires the universal breakpoint allocator; never run a bare BRK
    // based only on CS_DEBUGGED, which could be set by the wrong debugger.
    if (txm != 0) return -5;
    size_t size = (size_t)getpagesize();
    void *memory = mmap(0, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (memory == MAP_FAILED) return -6;
    // Original AArch64 smoke program: mov w0, #42; ret. This is not an x86/FEX test.
    const uint32_t program[] = { 0x52800540u, 0xd65f03c0u };
    memcpy(memory, program, sizeof(program));
    sys_icache_invalidate(memory, sizeof(program));
    if (mprotect(memory, size, PROT_READ | PROT_EXEC) != 0) { munmap(memory, size); return -7; }
    int value = ((int (*)(void))memory)();
    munmap(memory, size);
    return value == 42 ? 42 : -8;
#else
    return -1;
#endif
}

const char *wc_jit_probe_description(int result) {
    switch (result) {
        case 42: return "Native ARM64 JIT probe returned 42. Wine/FEX execution is a separate test.";
        case -1: return "JIT validation requires a physical ARM64 iPhone; the simulator cannot prove device JIT.";
        case -2: return "This installation lacks get-task-allow. Sign with a development identity that preserves it.";
        case -3: return "StikDebug has not enabled debugging for this app process.";
        case -4: return "TXM capability could not be determined; execution was held.";
        case -5: return "This device requires the configured StikDebug universal script to prepare its executable-memory pool.";
        case -6: return "The native JIT probe could not allocate memory.";
        case -7: return "iOS refused executable protection for the native JIT probe.";
        case -9: return "The universal script must be actively attached before executable-region preparation.";
        default: return "The native JIT probe did not return the expected value.";
    }
}
