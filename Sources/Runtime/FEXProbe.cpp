#include "FEXProbe.h"
#include <TargetConditionals.h>
#if (TARGET_OS_IOS && !TARGET_OS_SIMULATOR) || defined(WINCARRY_HOST_SMOKE)
#include "WinCarryNative.h"
#include "RuntimeLock.h"
#ifdef DEBUG
#undef DEBUG
#endif
#include <FEXCore/Config/Config.h>
#include <FEXCore/Core/Context.h>
#include <FEXCore/Core/HostFeatures.h>
#include <FEXCore/Core/SignalDelegator.h>
#include <FEXCore/Debug/InternalThreadState.h>
#include <FEXCore/HLE/SyscallHandler.h>
#include <FEXCore/Utils/AllocatorHooks.h>
#include <FEXCore/Utils/DualMap.h>
#include <sys/mman.h>
#include <cstring>
#include <mutex>
#include <cerrno>
#include <cstdio>
#include <stdexcept>
#include <memory>
#include <signal.h>
#include <sys/ucontext.h>
#include <mach/arm/thread_status.h>
#include <atomic>
#include <libkern/OSCacheControl.h>

// FEX uses the compiler-runtime cache-flush symbol; the iOS host supplies it.
extern "C" void __clear_cache(void *begin, void *end) {
    const auto first = reinterpret_cast<uintptr_t>(begin);
    const auto last = reinterpret_cast<uintptr_t>(end);
    if (last > first) sys_icache_invalidate(begin, last - first);
}

namespace {
struct ActiveExecution {
    FEXCore::Context::Context *context=nullptr;
    FEXCore::Core::InternalThreadState *thread=nullptr;
    WCGuestAccess access=nullptr;
    void *opaque=nullptr;
};
thread_local ActiveExecution activeExecution;
std::once_flag alignmentHandlerOnce;
struct sigaction priorAlignmentHandler {};
void alignmentSignal(int signal,siginfo_t *info,void *rawContext) {
    auto *context=static_cast<ucontext_t *>(rawContext);
    auto &state=context->uc_mcontext->__ss;
    uintptr_t pc=arm_thread_state64_get_pc(state);
    if(info && info->si_code==BUS_ADRALN && wc_jit_pool_contains(reinterpret_cast<void *>(pc),4) &&
       activeExecution.context && activeExecution.thread && activeExecution.context->IsAddressInCodeBuffer(activeExecution.thread,pc)) {
        uint64_t registers[32];std::memcpy(registers,state.__x,29*sizeof(uint64_t));
        registers[29]=arm_thread_state64_get_fp(state);registers[30]=arm_thread_state64_get_lr(state);registers[31]=state.__sp;
        uint32_t instruction;std::memcpy(&instruction,reinterpret_cast<void *>(pc),4);
        uint32_t operation=instruction&0x3ffffc00u;
        bool reading=operation==0x08dffc00u,writing=operation==0x089ffc00u;
        unsigned width=1u<<(instruction>>30),source=(instruction>>5)&31,destination=instruction&31;
        uint64_t address=registers[source];
        // This frontend admits one guest thread only. Bytewise emulation is
        // therefore valid for ordinary unaligned acquire/release loads/stores;
        // exclusive/atomic instructions and unknown encodings are not claimed.
        if((reading||writing) && (address&(width-1)) && activeExecution.access &&
           activeExecution.access(activeExecution.opaque,address,width,writing)) {
            auto *memory=reinterpret_cast<volatile uint8_t *>(address);
            if(reading) {
                uint64_t value=0;for(unsigned i=0;i<width;++i)value|=uint64_t(memory[i])<<(8*i);
                std::atomic_thread_fence(std::memory_order_acquire);
                if(destination!=31)registers[destination]=value;
            } else {
                std::atomic_thread_fence(std::memory_order_release);
                uint64_t value=destination==31?0:registers[destination];
                for(unsigned i=0;i<width;++i)memory[i]=uint8_t(value>>(8*i));
            }
            std::memcpy(state.__x,registers,29*sizeof(uint64_t));
            arm_thread_state64_set_fp(state,registers[29]);arm_thread_state64_set_lr_presigned_fptr(state,registers[30]);state.__sp=registers[31];
            arm_thread_state64_set_pc_fptr(state,reinterpret_cast<void (*)()>(pc+4));
            return;
        }
    }
    if(priorAlignmentHandler.sa_handler==SIG_IGN)return;
    if(priorAlignmentHandler.sa_handler==SIG_DFL) {
        sigaction(signal,&priorAlignmentHandler,nullptr);raise(signal);return;
    }
    if(priorAlignmentHandler.sa_flags&SA_SIGINFO)priorAlignmentHandler.sa_sigaction(signal,info,rawContext);
    else priorAlignmentHandler.sa_handler(signal);
}
struct ExecutionScope {
    ActiveExecution previous=activeExecution;
    ExecutionScope(FEXCore::Context::Context *context,FEXCore::Core::InternalThreadState *thread,WCGuestAccess access,void *opaque) {
        // The handler belongs to the app runtime for its lifetime. It delegates
        // unrelated faults and only touches library-owned JIT instructions.
        std::call_once(alignmentHandlerOnce,[]{
            struct sigaction action{};action.sa_sigaction=alignmentSignal;action.sa_flags=SA_SIGINFO;
            sigemptyset(&action.sa_mask);
            if(sigaction(SIGBUS,&action,&priorAlignmentHandler))throw std::runtime_error("Cannot install FEX alignment handler");
        });
        activeExecution={context,thread,access,opaque};
    }
    ~ExecutionScope(){activeExecution=previous;}
};
#ifdef WINCARRY_HOST_SMOKE
bool failNextFEXInitialization = false;
#endif
// This smoke workload has no OS calls. This is not a Windows syscall provider.
class SmokeSyscalls final : public FEXCore::HLE::SyscallHandler {
    const WCGuestRange *ranges;
    size_t rangeCount;
    WCGuestService service;
    void *opaque;
    uint64_t escapeStack;
    WCGuestExecutable executable;
    WCGuestCodeChange codeChange;
public:
    bool unsupportedCall = false;
    SmokeSyscalls(const WCGuestRange *input, size_t count, WCGuestService callback, void *user, uint64_t escape, WCGuestExecutable query, WCGuestCodeChange changes) : ranges(input), rangeCount(count), service(callback), opaque(user), escapeStack(escape),executable(query),codeChange(changes) { OSABI = FEXCore::HLE::SyscallOSABI::OS_GENERIC; }
    uint64_t HandleSyscall(FEXCore::Core::CpuStateFrame *frame, FEXCore::HLE::SyscallArguments *) override {
        if (!service) { unsupportedCall = true; return uint64_t(-1); }
        uint32_t status = service(opaque, frame->State.gregs[0], frame->State.gregs);
        if(codeChange) {
            try {
                WCGuestRange change{};
                while(codeChange(opaque,&change)) {
                    if(!activeExecution.context||!activeExecution.thread||!change.size||change.base>UINT64_MAX-change.size)throw std::runtime_error("Invalid code change");
                    std::unique_lock lock(activeExecution.context->GetCodeInvalidationMutex());
                    activeExecution.context->InvalidateCodeBuffersCodeRange(change.base,change.size);
                    activeExecution.context->InvalidateThreadCachedCodeRange(activeExecution.thread,change.base,change.size);
                }
            } catch(...) {unsupportedCall=true;status=service(opaque,0,frame->State.gregs);}
        }
        if (escapeStack && status == 0xc0000002) { unsupportedCall = true; frame->State.gregs[4] = escapeStack; }
        frame->State.gregs[0] = status;
        return status;
    }
    FEXCore::HLE::ExecutableRangeInfo QueryGuestExecutableRange(FEXCore::Core::InternalThreadState *, uint64_t address) override {
        for (size_t i = 0; i < rangeCount; ++i)
            if (address >= ranges[i].base && address - ranges[i].base < ranges[i].size)
                return {ranges[i].base, ranges[i].size, false};
        WCGuestRange range{};int writable=0;
        if(executable&&executable(opaque,address,&range,&writable)&&range.size&&range.base<=address&&
           range.base<=UINT64_MAX-range.size&&address-range.base<range.size)return {range.base,range.size,writable!=0};
        return {address, 0, false};
    }
    std::optional<FEXCore::ExecutableFileSectionInfo> LookupExecutableFileSection(FEXCore::Core::InternalThreadState *, uint64_t) override {
        return std::nullopt;
    }
};
void *smokeMap(void *address, size_t length, int protection, int flags, int fd, off_t offset) {
    if (protection & PROT_EXEC) {
        if (address || fd != -1) { errno = EINVAL; return MAP_FAILED; }
        void *mapped = wc_jit_allocate_executable(length);
        if (!mapped) { errno = ENOMEM; return MAP_FAILED; }
        return mapped;
    }
    return ::mmap(address, length, protection, flags, fd, offset);
}
int smokeUnmap(void *address, size_t length) {
    if (wc_jit_pool_contains(address, length)) return 0;
    return ::munmap(address, length);
}
struct FEXSession {
    decltype(FEXCore::Allocator::mmap) oldMap = FEXCore::Allocator::mmap;
    decltype(FEXCore::Allocator::munmap) oldUnmap = FEXCore::Allocator::munmap;
    decltype(FEXCore::DualMap::WriteOffset) oldOffset = FEXCore::DualMap::WriteOffset;
    bool configured = false, logging = false;
    ~FEXSession() {
        if (configured) FEXCore::Config::Shutdown();
        if (logging) LogMan::Msg::UnInstallHandler();
        FEXCore::Allocator::mmap = oldMap;
        FEXCore::Allocator::munmap = oldUnmap;
        FEXCore::DualMap::WriteOffset = oldOffset;
    }
};
struct CallReturnStack {
    void *mapping = MAP_FAILED;
    size_t size = 0;
    explicit CallReturnStack(FEXCore::Core::InternalThreadState *thread) {
        constexpr size_t guard = 16384;
        size = FEXCore::Core::InternalThreadState::CALLRET_STACK_SIZE + 2 * guard;
        mapping = mmap(nullptr, size, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (mapping == MAP_FAILED) throw std::runtime_error("Cannot reserve FEX call/return stack");
        auto *base = static_cast<uint8_t *>(mapping) + guard;
        if (mprotect(base, size - 2 * guard, PROT_READ | PROT_WRITE)) {
            munmap(mapping, size); mapping = MAP_FAILED;
            throw std::runtime_error("Cannot prepare FEX call/return stack");
        }
        thread->CallRetStackBase = base;
        thread->CurrentFrame->State.callret_sp_base = reinterpret_cast<uint64_t>(base);
        thread->CurrentFrame->State.callret_sp = reinterpret_cast<uint64_t>(base) + FEXCore::Core::InternalThreadState::CALLRET_DEFAULT_OFFSET;
    }
    ~CallReturnStack() { if (mapping != MAP_FAILED) munmap(mapping, size); }
};
struct FEXThreadLifetime {
    FEXCore::Context::Context *context;
    FEXCore::Core::InternalThreadState *thread;
    std::unique_ptr<CallReturnStack> calls;
    ~FEXThreadLifetime() { context->DestroyThread(thread); }
};
}

#ifdef WINCARRY_HOST_SMOKE
// Local debugger helper; never linked into the iOS application.
extern "C" uint64_t wc_fex_debug_guest_rip(uint64_t hostPC) {
    if(!activeExecution.context||!activeExecution.thread)return 0;
    return activeExecution.context->RestoreRIPFromHostPC(activeExecution.thread,hostPC);
}
#endif
int wc_fex_is_linked(void) { return 1; }

int wc_fex_execute_environment(const WCGuestEntry *initial, const WCGuestRange *ranges, size_t count, WCGuestService service, void *opaque) {
    try {
    std::lock_guard<std::mutex> lock(wincarry::runtimeMutex);
    if (!wc_jit_pool_ready() || wc_jit_probe() != 42) return -10;
    if (!initial) return -11;
    uint64_t entry = initial->entry, stack = initial->stack;
    if (!ranges || !count || count > 64 || !stack) return -11;
    bool foundEntry = false;
    for (size_t i = 0; i < count; ++i) {
        if (!ranges[i].size || ranges[i].base > UINT64_MAX - ranges[i].size) return -11;
        if (entry >= ranges[i].base && entry - ranges[i].base < ranges[i].size) foundEntry = true;
    }
    if (!foundEntry) return -11;
    wc_jit_reset_smoke_cursor();
    FEXSession session;
    FEXCore::Allocator::mmap = smokeMap;
    FEXCore::Allocator::munmap = smokeUnmap;
    FEXCore::DualMap::WriteOffset = wc_jit_write_offset();
    session.logging = true;
    LogMan::Msg::InstallHandler([](LogMan::DebugLevels, const char *message) {
        std::fprintf(stderr, "[FEX] %s\n", message);
    });
    session.configured = true;
    FEXCore::Config::Initialize();
#ifdef WINCARRY_HOST_SMOKE
    if (failNextFEXInitialization) { failNextFEXInitialization = false; throw std::runtime_error("Injected FEX initialization failure"); }
#endif
    std::fprintf(stderr, "[WinCarry-FEX] configuration initialized\n");
    FEXCore::Config::Set(FEXCore::Config::CONFIG_IS64BIT_MODE, "1");
    FEXCore::HostFeatures features {};
    features.DCacheLineSize = 64; features.ICacheLineSize = 64;
    features.CPUMIDRs.push_back(0);
    // Conservative feature set for the A15 smoke test; this is not a game CPU profile.
    FEXCore::SignalDelegator signals;
    SmokeSyscalls syscalls(ranges, count, service, opaque, initial->escapeStack,initial->executable,initial->codeChange);
    auto context = FEXCore::Context::Context::CreateNewContext(features);
    std::fprintf(stderr, "[WinCarry-FEX] context created\n");
    context->SetSignalDelegator(&signals);
    context->SetSyscallHandler(&syscalls);
    context->EnableExitOnHLT();
    int result = -12;
    if (context->InitCore()) {
        std::fprintf(stderr, "[WinCarry-FEX] dispatcher initialized\n");
        auto *thread = context->CreateThread(entry, stack);
        if (thread) {
            FEXThreadLifetime lifetime {context.get(), thread, nullptr};
            lifetime.calls = std::make_unique<CallReturnStack>(thread);
            // A standalone frontend must provide its guest segment table. This
            // is normally supplied by an OS frontend, not CreateThread itself.
            auto &state = thread->CurrentFrame->State;
            state.gs_cached = initial->teb;
            state.gregs[1] = initial->arguments[0]; state.gregs[2] = initial->arguments[1];
            state.gregs[8] = initial->arguments[2]; state.gregs[9] = initial->arguments[3];
            state.segment_arrays[FEXCore::Core::CPUState::SEGMENT_ARRAY_INDEX_GDT] = state.private_gdt;
            constexpr unsigned codeIndex = FEXCore::Core::CPUState::DEFAULT_USER_CS;
            auto &code = state.private_gdt[codeIndex];
            code.L = 1; code.S = 1; code.P = 1; code.DPL = 3; code.Type = 0xb; code.G = 1;
            FEXCore::Core::CPUState::SetGDTLimit(&code, 0xfffff);
            state.cs_idx = codeIndex << 3;
            std::fprintf(stderr, "[WinCarry-FEX] guest thread created\n");
            ExecutionScope execution(context.get(),thread,initial->access,opaque);
            context->ExecuteThread(thread);
            std::fprintf(stderr, "[WinCarry-FEX] guest execution returned\n");
            std::fprintf(stderr, "[WinCarry-FEX] guest RAX=%llu RIP=%llx\n",
                static_cast<unsigned long long>(state.gregs[0]), static_cast<unsigned long long>(state.rip));
            result = syscalls.unsupportedCall ? -14 : (thread->CurrentFrame->State.gregs[0] == initial->expected ? 42 : -13);
        }
    }
    context.reset();
    return result;
    } catch (const std::exception &error) {
        std::fprintf(stderr, "[WinCarry-FEX] %s\n", error.what());
        return -15;
    } catch (...) { return -15; }
}

int wc_fex_execute_services(uint64_t entry, uint64_t stack, const WCGuestRange *ranges, size_t count, WCGuestService service, void *opaque) {
    WCGuestEntry initial {entry, stack, 0, {0,0,0,0}, 42};
    return wc_fex_execute_environment(&initial, ranges, count, service, opaque);
}

int wc_fex_execute_x64(uint64_t entry, uint64_t stack, const WCGuestRange *ranges, size_t count) {
    return wc_fex_execute_services(entry, stack, ranges, count, nullptr, nullptr);
}

int wc_fex_smoke(void) {
    constexpr size_t page = 16384, stackSize = 1024 * 1024;
    void *guest = mmap(nullptr, page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    void *stack = mmap(nullptr, stackSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (guest == MAP_FAILED || stack == MAP_FAILED) {
        if (guest != MAP_FAILED) munmap(guest, page);
        if (stack != MAP_FAILED) munmap(stack, stackSize);
        return -11;
    }
    const unsigned char program[] = {0xb8, 0x2a, 0, 0, 0, 0xf4};
    std::memcpy(guest, program, sizeof(program));
    WCGuestRange range {reinterpret_cast<uint64_t>(guest), page};
    int result = wc_fex_execute_x64(range.base, (reinterpret_cast<uint64_t>(stack) + stackSize - 16) & ~uint64_t(15), &range, 1);
    munmap(guest, page); munmap(stack, stackSize);
    return result;
}
#ifdef WINCARRY_HOST_SMOKE
int wc_fex_test_exception_cleanup(void) {
    const auto oldMap = FEXCore::Allocator::mmap;
    const auto oldUnmap = FEXCore::Allocator::munmap;
    const auto oldOffset = FEXCore::DualMap::WriteOffset;
    failNextFEXInitialization = true;
    if (wc_fex_smoke() != -15 || FEXCore::Allocator::mmap != oldMap ||
        FEXCore::Allocator::munmap != oldUnmap || FEXCore::DualMap::WriteOffset != oldOffset) return -1;
    return wc_fex_smoke();
}
#endif
#else
int wc_fex_is_linked(void) { return 0; }
int wc_fex_smoke(void) { return -1; }
int wc_fex_execute_x64(uint64_t, uint64_t, const WCGuestRange *, size_t) { return -1; }
int wc_fex_execute_services(uint64_t, uint64_t, const WCGuestRange *, size_t, WCGuestService, void *) { return -1; }
int wc_fex_execute_environment(const WCGuestEntry *, const WCGuestRange *, size_t, WCGuestService, void *) { return -1; }
#endif
