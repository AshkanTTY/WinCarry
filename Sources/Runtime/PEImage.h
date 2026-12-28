#pragma once
#include <cstdint>
#include <array>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace wincarry {
// Original, bounded PE32+ mapper. Mapping is separate from execution and DLL
// initialization. It does not create a TEB, run TLS callbacks, or emulate Windows.
class PEImage {
public:
    using Resolver = std::function<uint64_t(const std::string &, const std::string &, uint16_t)>;
    static PEImage parse(std::span<const uint8_t> file);
    static PEImage read(const char *path);
    uint16_t machine() const { return machine_; }
    uint64_t preferredBase() const { return preferredBase_; }
    uint32_t entryPoint() const { return entry_; }
    bool isDLL() const { return dll_; }
    bool hasTLS() const { return directories_[9].size != 0; }
    size_t size() const { return bytes_.size(); }
    std::span<const uint8_t> bytes() const { return bytes_; }
    // Each image is prepared only once; unresolved imports fail, never stub.
    void prepare(uint64_t loadBase, const Resolver &resolve);
    uint32_t exportedFunction(const std::string &name) const;
    uint32_t exportedWritableData(const std::string &name,size_t bytes) const;
    uint32_t uniqueWritablePointer(uint64_t value) const;
    struct Export { std::string name; uint32_t rva; };
    std::vector<Export> exports() const;
    struct TLS { uint32_t indexRVA = 0, zeroFill = 0; std::vector<uint8_t> data; std::vector<uint32_t> callbacks; };
    TLS tls(uint64_t loadBase) const;
    std::array<uint8_t,64> imageInformation(uint64_t loadBase) const;
    std::vector<uint32_t> pageProtections(uint64_t page) const;
    std::vector<uint8_t> apiSetSchema() const;
private:
    struct Range { uint32_t rva = 0, size = 0; };
    struct Section { uint32_t rva, size, flags; };
    uint16_t machine_ = 0;
    uint64_t preferredBase_ = 0;
    uint32_t entry_ = 0, headers_ = 0, fileSize_ = 0;
    bool dll_ = false, prepared_ = false;
    Range directories_[16] {};
    std::vector<Section> sections_;
    std::vector<uint8_t> bytes_;
    uint32_t exportedRVA(const std::string &name) const;
    bool mapped(uint64_t rva, uint64_t count) const;
    bool executable(uint32_t rva) const;
    std::string stringAt(uint32_t rva) const;
    uint16_t u16(uint64_t rva) const;
    uint32_t u32(uint64_t rva) const;
    uint64_t u64(uint64_t rva) const;
    void set64(uint64_t rva, uint64_t value);
};
}
