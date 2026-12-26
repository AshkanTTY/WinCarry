// Runs the same original CPU adapter on macOS to check its logic independently
// of iPhone signing and StikDebug. It does not validate iOS executable memory.
#include "FEXProbe.h"
#include "WineHost.h"
#include "GuestProcess.h"
#include "WinCarryNative.h"
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#include <libkern/OSCacheControl.h>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <cstdlib>
#include <mach/mach.h>

namespace {
constexpr size_t poolSize = 64 * 1024 * 1024;
unsigned char *rx = nullptr, *rw = nullptr;
size_t cursor = 16384;
bool verified = false;
}

extern "C" int wc_jit_pool_ready(void) { return verified; }
extern "C" int wc_jit_probe(void) {
    if (!rx || !rw) return -1;
    const uint32_t program[] = {0x52800540u, 0xd65f03c0u};
    std::memcpy(rw, program, sizeof(program));
    sys_icache_invalidate(rx, sizeof(program));
    return reinterpret_cast<int (*)(void)>(rx)();
}
extern "C" void *wc_jit_allocate_executable(uint64_t bytes) {
    if (bytes == 0 || bytes > poolSize) return nullptr;
    size_t rounded = (bytes + 16383) & ~size_t(16383);
    if (rounded > poolSize - cursor) return nullptr;
    void *result = rx + cursor; cursor += rounded; return result;
}
extern "C" int64_t wc_jit_write_offset(void) { return intptr_t(rw) - intptr_t(rx); }
extern "C" void wc_jit_reset_smoke_cursor(void) { cursor = 16384; }
extern "C" int wc_jit_pool_contains(const void *address, uint64_t size) {
    uintptr_t start = uintptr_t(address), base = uintptr_t(rx);
    return verified && start >= base && start - base <= poolSize && size <= poolSize - (start - base);
}

int main(int argc, char **argv) {
    vm_address_t writable = 0, executable = 0;
    kern_return_t status = vm_allocate(mach_task_self(), &writable, poolSize, VM_FLAGS_ANYWHERE);
    if (status != KERN_SUCCESS) { std::fprintf(stderr, "Host vm_allocate: %d\n", status); return 1; }
    vm_prot_t current = 0, maximum = 0;
    status = vm_remap(mach_task_self(), &executable, poolSize, 0, VM_FLAGS_ANYWHERE,
        mach_task_self(), writable, FALSE, &current, &maximum, VM_INHERIT_NONE);
    if (status != KERN_SUCCESS) { std::fprintf(stderr, "Host vm_remap: %d\n", status); return 2; }
    status = vm_protect(mach_task_self(), executable, poolSize, FALSE, VM_PROT_READ | VM_PROT_EXECUTE);
    if (status != KERN_SUCCESS) { std::fprintf(stderr, "Host vm_protect: %d\n", status); return 3; }
    rw = reinterpret_cast<unsigned char *>(writable);
    rx = reinterpret_cast<unsigned char *>(executable);
    std::fprintf(stderr, "[host-smoke] RW/RX pool prepared\n");
    verified = wc_jit_probe() == 42;
    std::fprintf(stderr, "[host-smoke] ARM64 native proof: %s\n", verified ? "passed" : "failed");
    if (!verified) return 4;
    int result;
    if (argc == 2 && !std::strcmp(argv[1], "--exception-check")) {
        result = wc_fex_test_exception_cleanup();
        std::printf("FEX exception cleanup and subsequent execution: %d\n", result);
    } else if (argc == 7) {
        char message[512] {};
        result=wc_wine_startup_probe(argv[1],argv[2],argv[3],argv[4],std::atoi(argv[5]),message,sizeof(message));
        std::printf("Wine startup result: %d (%s)\n",result,message);
    } else if (argc >= 3) {
        char message[512] {};
        result = argc == 5 ? wc_wine_process_probe(argv[1], argv[2], argv[3], argv[4], message, sizeof(message))
                 : (argc == 4 ? wc_wine_x64_probe(argv[1], argv[2], message, sizeof(message))
                              : wc_wine_loader_probe(argv[1], argv[2], message, sizeof(message)));
        std::printf("Wine PE loader result on macOS: %d (%s)\n", result, message);
    } else {
        result = wc_fex_smoke();
        std::printf("Original FEX x64 adapter result on macOS: %d\n", result);
    }
    vm_deallocate(mach_task_self(), executable, poolSize); vm_deallocate(mach_task_self(), writable, poolSize);
    return result == 42 ? 0 : 5;
}
