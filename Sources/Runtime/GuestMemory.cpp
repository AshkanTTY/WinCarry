#include "GuestMemory.h"
#include <sys/mman.h>
#include <cstring>
#include <algorithm>
#include <stdexcept>

namespace wincarry {
namespace {
constexpr uint32_t invalid = 0xc000000d, noMemory = 0xc0000017, notSupported = 0xc00000bb, notAllocated = 0xc00000a0;
bool contains(uint64_t base, uint64_t size, uint64_t address, uint64_t count) {
    return address >= base && address - base <= size && count <= size - (address - base);
}
int nativeProtection(uint32_t value) {
    switch (value) {
        case 1: return PROT_NONE;
        case 2: case 0x10: case 0x20: return PROT_READ;
        case 4: case 8: case 0x40: case 0x80: return PROT_READ | PROT_WRITE;
        default: return -1;
    }
}
bool writable(uint32_t value) { return value == 4 || value == 8 || value == 0x40 || value == 0x80; }
bool roundRange(uint64_t &address, uint64_t &size) {
    if (!size || address > UINT64_MAX - size || size > UINT64_MAX - GuestMemory::page) return false;
    uint64_t first = address & ~(GuestMemory::page - 1);
    uint64_t last = (address + size + GuestMemory::page - 1) & ~(GuestMemory::page - 1);
    if (last < first) return false;
    address = first; size = last - first; return size != 0;
}
}
GuestMemory::~GuestMemory() { for (const auto &r : regions) munmap(reinterpret_cast<void *>(r.base), r.size); }
void GuestMemory::borrow(uint64_t base, uint64_t size, bool write) {
    if (!size || base > UINT64_MAX - size) throw std::runtime_error("Invalid borrowed guest range");
    borrowed.push_back({base, size, write});
}
GuestMemory::Region *GuestMemory::find(uint64_t address, uint64_t size) {
    for (auto &r : regions) if (contains(r.base, r.size, address, size)) return &r;
    return nullptr;
}
bool GuestMemory::access(uint64_t address, uint64_t size, bool writing) const {
    if (!size || address > UINT64_MAX - size) return false;
    for (const auto &r : borrowed) if (contains(r.base, r.size, address, size)) return !writing || r.writable;
    for (const auto &r : regions) {
        if (!contains(r.base, r.size, address, size)) continue;
        uint64_t first = (address - r.base) / page, last = (address - r.base + size - 1) / page;
        for (uint64_t i = first; i <= last; ++i)
            if (!r.protection[i] || r.protection[i] == 1 || (writing && !writable(r.protection[i]))) return false;
        return true;
    }
    return false;
}
bool GuestMemory::query(uint64_t address, uint64_t &base, uint64_t &size, uint32_t &state, uint32_t &protection) const {
    for (const auto &r: borrowed) if (contains(r.base,r.size,address,1)) {
        base=r.base;size=r.size;state=0x1000;protection=r.writable?4:2;return true;
    }
    for (const auto &r: regions) if (contains(r.base,r.size,address,1)) {
        uint64_t index=(address-r.base)/page, first=index,last=index+1;
        protection=r.protection[index];
        while(first && r.protection[first-1]==protection)--first;
        while(last<r.protection.size() && r.protection[last]==protection)++last;
        base=r.base+first*page;size=(last-first)*page;state=protection?0x1000:0x2000;return true;
    }
    return false;
}
bool GuestMemory::allocation(uint64_t address,uint64_t &base,uint64_t &size,uint32_t *protection) const {
    for(const auto &r:regions)if(contains(r.base,r.size,address,1)){base=r.base;size=r.size;if(protection)*protection=r.initialProtection;return true;}
    return false;
}
void GuestMemory::setInitialProtection(uint64_t base,uint32_t protection) {
    auto *region=find(base,1);
    if(!region||region->base!=base||nativeProtection(protection)<0)throw std::runtime_error("Invalid guest allocation metadata");
    region->initialProtection=protection;
}
uint32_t GuestMemory::allocate(uint64_t &address, uint64_t &size, uint32_t type, uint32_t protection) {
    if (nativeProtection(protection) < 0 || !(type & 0x3000) || (type & ~0x3000u)) return notSupported;
    uint64_t at = address, bytes = size;
    if (!roundRange(at, bytes) || bytes > 64 * 1024 * 1024) return invalid;
    std::vector<uint64_t> committed;
    committed.reserve(bytes/page); // All bookkeeping allocations precede native memory changes.
    bool created=false;
    if (!address) {
        uint64_t total = 0;
        for (const auto &r : regions) total += r.size;
        if (regions.size() >= 1024 || bytes > 128 * 1024 * 1024 - total) return noMemory;
        std::vector<uint32_t> rights(bytes / page, 0);
        void *raw = mmap(nullptr, bytes + granularity, PROT_NONE, MAP_ANON | MAP_PRIVATE, -1, 0);
        if (raw == MAP_FAILED) return noMemory;
        uint64_t original = reinterpret_cast<uint64_t>(raw);
        at = (original + granularity - 1) & ~(granularity - 1);
        if (at > original) munmap(raw, at - original);
        uint64_t tail = original + bytes + granularity - at - bytes;
        if (tail) munmap(reinterpret_cast<void *>(at + bytes), tail);
        try { regions.push_back({at, bytes, std::move(rights),protection}); }
        catch (...) { munmap(reinterpret_cast<void *>(at), bytes); throw; }
        created=true;
    } else {
        if (type & 0x2000) return notSupported; // Fixed reservations must not overwrite host mappings.
        if (!find(at, bytes)) return notAllocated;
    }
    auto *r = find(at, bytes);
    auto rollback=[&]{
        if(created){munmap(reinterpret_cast<void *>(r->base),r->size);regions.pop_back();}
        else for(auto previous:committed){mprotect(reinterpret_cast<void *>(r->base+previous*page),page,PROT_NONE);r->protection[previous]=0;}
    };
    if (type & 0x1000) {
        for (uint64_t i = 0; i < bytes / page; ++i) {
            uint64_t index = (at - r->base) / page + i;
            if (r->protection[index]) continue;
#ifdef WINCARRY_GUEST_MEMORY_TESTS
            if(i==failCommitPage){failCommitPage=UINT32_MAX;rollback();return noMemory;}
#endif
            void *pointer = reinterpret_cast<void *>(at + i * page);
            if (mprotect(pointer, page, PROT_READ | PROT_WRITE)) {
                rollback();
                return noMemory;
            }
            std::memset(pointer,0,page);
            if (mprotect(pointer,page,nativeProtection(protection))) {
                mprotect(pointer,page,PROT_NONE);
                rollback();
                return noMemory;
            }
            committed.push_back(index); r->protection[index]=protection;
        }
    }
    address = at; size = bytes; return 0;
}
uint32_t GuestMemory::release(uint64_t &address, uint64_t &size, uint32_t type) {
    if (type == 0x8000) {
        if (size) return invalid;
        auto it = std::find_if(regions.begin(), regions.end(), [&](const auto &r) { return r.base == address; });
        if (it == regions.end()) return notAllocated;
        if (munmap(reinterpret_cast<void *>(it->base), it->size)) return invalid;
        size = it->size; regions.erase(it); return 0;
    }
    if (type != 0x4000) return notSupported;
    uint64_t at = address, bytes = size;
    if (!roundRange(at, bytes)) return invalid;
    auto *r = find(at, bytes); if (!r) return notAllocated;
    if (mprotect(reinterpret_cast<void *>(at), bytes, PROT_NONE)) return invalid;
    std::fill(r->protection.begin() + (at-r->base)/page, r->protection.begin() + (at-r->base+bytes)/page, 0);
    address = at; size = bytes; return 0;
}
uint32_t GuestMemory::protect(uint64_t &address, uint64_t &size, uint32_t protection, uint32_t &previous) {
    if (nativeProtection(protection) < 0) return notSupported;
    uint64_t at = address, bytes = size;
    if (!roundRange(at, bytes)) return invalid;
    auto *r = find(at, bytes); if (!r) return notAllocated;
    for (uint64_t i=(at-r->base)/page; i<(at-r->base+bytes)/page; ++i) if (!r->protection[i]) return notAllocated;
    if (mprotect(reinterpret_cast<void *>(at), bytes, nativeProtection(protection))) return invalid;
    previous = r->protection[(at-r->base)/page];
    std::fill(r->protection.begin()+(at-r->base)/page, r->protection.begin()+(at-r->base+bytes)/page, protection);
    address = at; size = bytes; return 0;
}
}
