#include "GuestMemory.h"
#include <cassert>
#include <cstring>
#include <cstdio>
int main() {
    wincarry::GuestMemory memory;
    uint64_t base=0,size=65536;
    assert(!memory.allocate(base,size,0x2000,4));
    assert(base%65536==0 && !memory.access(base,1,false));
    uint64_t at=base,bytes=1;
    assert(!memory.allocate(at,bytes,0x1000,4) && bytes==16384);
    assert(memory.access(base,16384,true) && !memory.access(base,16385,false));
    std::memset(reinterpret_cast<void *>(base),0x5a,16384);
    uint32_t old=0;
    assert(!memory.protect(at,bytes,2,old) && old==4 && !memory.access(base,1,true));
    assert(!memory.allocate(at,bytes,0x1000,4) && !memory.access(base,1,true));
    assert(!memory.release(at,bytes,0x4000) && !memory.access(base,1,false));
    assert(!memory.allocate(at,bytes,0x1000,4));
    for (unsigned i=0;i<16384;++i) assert(reinterpret_cast<unsigned char *>(base)[i]==0);
    uint64_t bad=base+65536,badSize=1;
    assert(memory.allocate(bad,badSize,0x1000,4)!=0);
    bad=UINT64_MAX-3;badSize=32;
    assert(memory.protect(bad,badSize,4,old)!=0);
    assert(!memory.access(UINT64_MAX,32,true));
    bad=base+1;badSize=0;
    assert(memory.release(bad,badSize,0x8000)!=0);
    uint64_t queryBase=0,querySize=0;uint32_t queryState=0,queryProtection=0;
    at=base+16384;bytes=16384;assert(!memory.allocate(at,bytes,0x1000,4));
    assert(!memory.protect(at,bytes,2,old));
    assert(memory.query(at,queryBase,querySize,queryState,queryProtection)&&queryBase==at&&queryProtection==2);
    assert(memory.allocation(at,queryBase,querySize,&queryProtection)&&queryBase==base&&querySize==65536&&queryProtection==4);
    bytes=0;at=base;
    assert(!memory.release(at,bytes,0x8000) && memory.allocations()==0);
    assert(!memory.access(base,1,false));
#ifdef WINCARRY_GUEST_MEMORY_TESTS
    memory.failCommitPage=1;at=0;bytes=32768;
    assert(memory.allocate(at,bytes,0x3000,4)!=0 && memory.allocations()==0);
    at=0;bytes=32768;assert(!memory.allocate(at,bytes,0x2000,4));base=at;
    memory.failCommitPage=1;
    assert(memory.allocate(at,bytes,0x1000,4)!=0 && !memory.access(base,1,false));
    assert(!memory.allocate(at,bytes,0x1000,4));
    at=base;bytes=0;assert(!memory.release(at,bytes,0x8000));
#endif
    puts("Guest VM reserve/commit/protect/decommit/release, zeroing, bounds and cleanup passed");
}
