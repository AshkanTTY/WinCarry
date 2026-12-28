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
#include <vector>

namespace {
constexpr size_t poolSize = 64 * 1024 * 1024;
unsigned char *rx = nullptr, *rw = nullptr;
size_t cursor = 16384;
bool verified = false;
struct WindowFrames {unsigned count=0;bool valid=true;};
void windowFrame(const uint8_t *pixels,uint32_t width,uint32_t height,void *context) {
    auto &frames=*static_cast<WindowFrames *>(context);++frames.count;
    if(!pixels||width!=320||height!=180){frames.valid=false;return;}
    uint32_t first=0;std::memcpy(&first,pixels,4);if(first!=0xff102030)frames.valid=false;
}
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
    } else if (argc == 8 && (!std::strcmp(argv[6],"graphics")||!std::strcmp(argv[6],"window")||!std::strcmp(argv[6],"interactive")||!std::strcmp(argv[6],"interactive-cancel")||!std::strcmp(argv[6],"interactive-bad-key"))) {
        char message[512] {};uint32_t width=0,height=0;
        std::vector<uint8_t> pixels(4*1024*1024);
        bool interactive=!std::strncmp(argv[6],"interactive",11),window=interactive||!std::strcmp(argv[6],"window");WindowFrames frames;
        WCInputChannel *input=interactive?wc_input_create():nullptr;WCInteractiveStats stats{};
        if(interactive) {
            if(!input)return 9;
            if(!std::strcmp(argv[6],"interactive-cancel"))wc_input_cancel(input);
            else for(auto event:{WCInputEvent{2,0,96,88},WCInputEvent{3,0,96,88},WCInputEvent{5,37,0,0},WCInputEvent{6,37,0,0},WCInputEvent{4,!std::strcmp(argv[6],"interactive-bad-key")?66u:65u,0,0},WCInputEvent{4,13,0,0}})
                if(!wc_input_send(input,event))return 9;
        }
        result=interactive?wc_wine_interactive_probe(argv[1],argv[2],argv[3],argv[4],input,windowFrame,&frames,&stats,pixels.data(),pixels.size(),&width,&height,message,sizeof(message))
            :window?wc_wine_window_probe(argv[1],argv[2],argv[3],argv[4],windowFrame,&frames,pixels.data(),pixels.size(),&width,&height,message,sizeof(message))
            :wc_wine_graphics_probe(argv[1],argv[2],argv[3],argv[4],pixels.data(),pixels.size(),&width,&height,message,sizeof(message));
        if(input)wc_input_release(input);
        if(window&&result==42&&(!frames.count||!frames.valid)){std::fprintf(stderr,"Native window frame callback failed\n");return 8;}
        if(result==42) {
            FILE *image=std::fopen(argv[7],"wb");if(!image)return 6;
            std::fprintf(image,"P6\n%u %u\n255\n",width,height);
            for(uint64_t i=0;i<uint64_t(width)*height;++i) {
                uint8_t rgb[]={pixels[i*4+2],pixels[i*4+1],pixels[i*4]};
                if(std::fwrite(rgb,1,3,image)!=3){std::fclose(image);return 6;}
            }
            if(std::fclose(image))return 6;
        } else if(width||height)return 7;
        std::printf("Wine graphics result: %d (%s)\n",result,message);
        if(window)std::printf("Native live window frames: %u\n",frames.count);
        if(interactive)std::printf("Interactive input=%u GPU=%u windows=%u/%u frames=%u\n",stats.input_messages,stats.gpu_commands,stats.windows_created,stats.windows_destroyed,stats.presented_frames);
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
