#pragma once
#include <cstdint>
#include <vector>
#include <cstddef>

namespace wincarry {
// Guest pages are interpreted by FEX, never executed as native host instructions.
class GuestMemory {
public:
    static constexpr uint64_t page = 16384, granularity = 65536;
    GuestMemory() = default;
    ~GuestMemory();
    GuestMemory(const GuestMemory &) = delete;
    GuestMemory &operator=(const GuestMemory &) = delete;
    void borrow(uint64_t base, uint64_t size, bool writable);
    bool access(uint64_t address, uint64_t size, bool writing) const;
    uint32_t allocate(uint64_t &address, uint64_t &size, uint32_t type, uint32_t protection);
    uint32_t release(uint64_t &address, uint64_t &size, uint32_t type);
    uint32_t protect(uint64_t &address, uint64_t &size, uint32_t protection, uint32_t &previous);
    bool query(uint64_t address, uint64_t &base, uint64_t &size, uint32_t &state, uint32_t &protection) const;
    bool allocation(uint64_t address,uint64_t &base,uint64_t &size,uint32_t *protection=nullptr) const;
#ifdef WINCARRY_GUEST_MEMORY_TESTS
    unsigned failCommitPage=UINT32_MAX;
#endif
    void setInitialProtection(uint64_t base,uint32_t protection);
    size_t allocations() const { return regions.size(); }
private:
    struct Region { uint64_t base, size; std::vector<uint32_t> protection; uint32_t initialProtection; };
    struct Borrowed { uint64_t base, size; bool writable; };
    std::vector<Region> regions;
    std::vector<Borrowed> borrowed;
    Region *find(uint64_t address, uint64_t size);
};
}
