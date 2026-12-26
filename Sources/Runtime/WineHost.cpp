#include "WineHost.h"
#include "PEImage.h"
#include "RuntimeLock.h"
#include "WinCarryNative.h"
#include <TargetConditionals.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <libkern/OSCacheControl.h>

int wc_wine_loader_probe(const char *dllPath, const char *exePath, char *message, size_t capacity) {
#if (TARGET_OS_IOS && !TARGET_OS_SIMULATOR) || defined(WINCARRY_HOST_SMOKE)
    std::lock_guard<std::mutex> lock(wincarry::runtimeMutex);
    auto report = [&](const char *text) { if (message && capacity) std::snprintf(message, capacity, "%s", text); };
    try {
        if (!wc_jit_pool_ready() || wc_jit_probe() != 42) throw std::runtime_error("Native JIT is not verified");
        auto dll = wincarry::PEImage::read(dllPath), exe = wincarry::PEImage::read(exePath);
        if (dll.machine() != 0xaa64 || exe.machine() != 0xaa64 || !dll.isDLL() || exe.isDLL() || !exe.entryPoint())
            throw std::runtime_error("The Wine loader diagnostic requires its ARM64 DLL and original ARM64 test executable");
        if (dll.hasTLS() || exe.hasTLS()) throw std::runtime_error("TLS initialization is not implemented");
        wc_jit_reset_smoke_cursor();
        auto dllRX = static_cast<uint8_t *>(wc_jit_allocate_executable(dll.size()));
        auto exeRX = static_cast<uint8_t *>(wc_jit_allocate_executable(exe.size()));
        if (!dllRX || !exeRX) throw std::runtime_error("Diagnostic JIT pool is too small for these images");
        uint64_t dllBase = reinterpret_cast<uint64_t>(dllRX), exeBase = reinterpret_cast<uint64_t>(exeRX);
        dll.prepare(dllBase, {});
        exe.prepare(exeBase, [&](const std::string &library, const std::string &symbol, uint16_t ordinal) -> uint64_t {
            std::string lower = library;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) {
                return c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : char(c);
            });
            // Deliberately restricted: this API needs neither DLL initialization
            // nor Windows thread/process state. Do not generalize this into a
            // launcher until TEB, exceptions, imports, and DLL init are present.
            if (lower != "ntdll.dll" || symbol != "RtlCompareMemory" || ordinal) return 0;
            return dllBase + dll.exportedFunction(symbol);
        });
        const intptr_t writeOffset = wc_jit_write_offset();
        std::memcpy(reinterpret_cast<void *>(intptr_t(dllRX) + writeOffset), dll.bytes().data(), dll.size());
        std::memcpy(reinterpret_cast<void *>(intptr_t(exeRX) + writeOffset), exe.bytes().data(), exe.size());
        sys_icache_invalidate(dllRX, dll.size());
        sys_icache_invalidate(exeRX, exe.size());
        // This specific original PE entry returns to its caller and only reads
        // image data. Arbitrary Windows entry points are not safe to call here.
        using Entry = uint32_t (__attribute__((ms_abi)) *)(void);
        auto entry = reinterpret_cast<Entry>(exeRX + exe.entryPoint());
        uint32_t result = entry();
        if (result != 42) throw std::runtime_error("Wine memory API diagnostic returned an unexpected result");
        report("Wine PE loader test returned 42; Steam services remain unavailable");
        return 42;
    } catch (const std::exception &error) {
        report(error.what());
        return -1;
    }
#else
    if (message && capacity) std::snprintf(message, capacity, "The Wine loader execution test requires the physical device");
    return -2;
#endif
}
