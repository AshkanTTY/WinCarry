#include "WineHost.h"
#include "FEXProbe.h"
#include "PEImage.h"
#include "EmbeddedServer.h"
#include <TargetConditionals.h>
#include <sys/mman.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <memory>

namespace {
struct GuestMapping {
    void *address = MAP_FAILED;
    size_t size;
    explicit GuestMapping(size_t bytes) : size(bytes) {
        address = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
        if (address == MAP_FAILED) throw std::runtime_error("Cannot allocate guest image or stack");
    }
    ~GuestMapping() { if (address != MAP_FAILED) munmap(address, size); }
    GuestMapping(const GuestMapping &) = delete;
    GuestMapping &operator=(const GuestMapping &) = delete;
    uint64_t base() const { return reinterpret_cast<uint64_t>(address); }
};
struct ServerGateway {
    WCWineSession *session;
    uint64_t stackBase, stackSize;
    unsigned calls = 0;
    bool valid(uint64_t address, size_t count) const {
        return address >= stackBase && address - stackBase <= stackSize && count <= stackSize - (address - stackBase);
    }
    static uint32_t invoke(void *opaque, uint64_t number, const uint64_t *registers) {
        auto &self = *static_cast<ServerGateway *>(opaque);
        ++self.calls;
        constexpr uint32_t invalid = 0xc000000d, unsupported = 0xc00000bb, badAddress = 0xc0000005;
        auto r = registers;
        uint32_t handle = uint32_t(r[10]);
        int state = 0;
        if (number == 1) {
            if (r[8] || r[9]) return unsupported; // Named objects and auto-reset are outside this diagnostic.
            if (!self.valid(r[10], 8) || !self.valid(r[4] + 40, 8)) return badAddress;
            uint64_t initial;
            std::memcpy(&initial, reinterpret_cast<void *>(r[4] + 40), 8);
            state = initial & 0xff;
            uint32_t status = wc_wineserver_event(self.session, 0, uint32_t(r[2]), &handle, 1, &state);
            if (!status) { uint64_t value = handle; std::memcpy(reinterpret_cast<void *>(r[10]), &value, 8); }
            return status;
        }
        if (r[10] > UINT32_MAX) return 0xc0000008;
        if (number == 2 || number == 3) {
            if (r[2] && !self.valid(r[2], 4)) return badAddress;
            uint32_t status = wc_wineserver_event(self.session, number == 2 ? 1 : 2, 0, &handle, 0, &state);
            if (!status && r[2]) std::memcpy(reinterpret_cast<void *>(r[2]), &state, 4);
            return status;
        }
        if (number == 4) {
            if (r[2] || r[9] < 8) return invalid;
            if (!self.valid(r[8], 8) || !self.valid(r[4] + 40, 8)) return badAddress;
            uint64_t lengthPointer;
            std::memcpy(&lengthPointer, reinterpret_cast<void *>(r[4] + 40), 8);
            if (lengthPointer && !self.valid(lengthPointer, 4)) return badAddress;
            uint32_t status = wc_wineserver_event(self.session, 3, 0, &handle, 0, &state);
            if (!status) {
                const int32_t info[] = {0, state};
                std::memcpy(reinterpret_cast<void *>(r[8]), info, 8);
                if (lengthPointer) { uint32_t size = 8; std::memcpy(reinterpret_cast<void *>(lengthPointer), &size, 4); }
            }
            return status;
        }
        if (number == 5) return wc_wineserver_event(self.session, 4, 0, &handle, 0, &state);
        return unsupported;
    }
};
}

static int executeProbe(const char *dllPath, const char *exePath, const char *nls, const char *storage, char *message, size_t capacity) {
#if (TARGET_OS_IOS && !TARGET_OS_SIMULATOR) || defined(WINCARRY_HOST_SMOKE)
    try {
        auto dll = wincarry::PEImage::read(dllPath), exe = wincarry::PEImage::read(exePath);
        if (dll.machine() != 0x8664 || exe.machine() != 0x8664 || !dll.isDLL() || exe.isDLL() || !exe.entryPoint())
            throw std::runtime_error("The FEX/Wine test requires the bundled AMD64 images");
        if (dll.hasTLS() || exe.hasTLS()) throw std::runtime_error("TLS initialization is not implemented");
        std::unique_ptr<WCWineSession, decltype(&wc_wineserver_close)> session(nullptr, wc_wineserver_close);
        if (nls) {
            session.reset(wc_wineserver_open(nls, storage));
            if (!session) throw std::runtime_error("Wine process/server session could not start");
        }
        GuestMapping library(dll.size()), program(exe.size()), stack(1024 * 1024), stop(16384), thunks(16384);
        const char *services[] = {"NtCreateEvent", "NtSetEvent", "NtResetEvent", "NtQueryEvent", "NtClose"};
        // Original host gateways. These delegate to real Wine server operations;
        // they do not claim to be Wine's full native syscall dispatcher.
        for (unsigned i = 0; i < 5; ++i) {
            uint8_t code[] = {0x4c,0x8b,0xd1,0xb8,uint8_t(i + 1),0,0,0,0x0f,0x05,0xc3};
            std::memcpy(static_cast<uint8_t *>(thunks.address) + i * 16, code, sizeof(code));
        }
        dll.prepare(library.base(), {});
        exe.prepare(program.base(), [&](const std::string &module, const std::string &symbol, uint16_t ordinal) -> uint64_t {
            std::string lower = module;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
                return c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : char(c);
            });
            if (lower != "ntdll.dll" || ordinal) return 0;
            if (symbol == "RtlCompareMemory") return library.base() + dll.exportedFunction(symbol);
            if (session) for (unsigned i = 0; i < 5; ++i) if (symbol == services[i]) return thunks.base() + i * 16;
            return 0;
        });
        std::memcpy(library.address, dll.bytes().data(), dll.size());
        std::memcpy(program.address, exe.bytes().data(), exe.size());
        // Return from this original PE entry lands at FEX's exit-on-HLT marker.
        // Windows x64 requires RSP=8 mod 16 at entry and 32 bytes of shadow space.
        *static_cast<uint8_t *>(stop.address) = 0xf4;
        uint64_t rsp = ((stack.base() + stack.size - 64) & ~uint64_t(15)) - 8;
        uint64_t returnAddress = stop.base();
        std::memcpy(reinterpret_cast<void *>(rsp), &returnAddress, sizeof(returnAddress));
        WCGuestRange ranges[] = {{library.base(), library.size}, {program.base(), program.size}, {stop.base(), stop.size}, {thunks.base(), thunks.size}};
        ServerGateway gateway {session.get(), stack.base(), stack.size, 0};
        int result = wc_fex_execute_services(program.base() + exe.entryPoint(), rsp, ranges, 4,
            session ? ServerGateway::invoke : nullptr, &gateway);
        if (result != 42) throw std::runtime_error("FEX/Wine x64 execution failed with code " + std::to_string(result));
        if (session && gateway.calls < 8) throw std::runtime_error("The x64 test did not exercise the server gateway");
        if (message && capacity) std::snprintf(message, capacity, session
            ? "x64 Windows code, Wine API and server events passed: 42; Steam startup unavailable"
            : "FEX ran x64 Windows code and Wine API: 42; process startup unavailable");
        return 42;
    } catch (const std::exception &error) {
        if (message && capacity) std::snprintf(message, capacity, "%s", error.what());
        return -1;
    }
#else
    if (message && capacity) std::snprintf(message, capacity, "FEX/Wine execution requires the physical device");
    return -2;
#endif
}

int wc_wine_x64_probe(const char *dll, const char *exe, char *message, size_t capacity) {
    return executeProbe(dll, exe, nullptr, nullptr, message, capacity);
}
int wc_wine_process_probe(const char *dll, const char *exe, const char *nls, const char *storage, char *message, size_t capacity) {
    return executeProbe(dll, exe, nls, storage, message, capacity);
}
