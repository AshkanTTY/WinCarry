#include "GuestNT.h"
#include <cstring>
#include <algorithm>
#include <time.h>
#include <cerrno>
namespace wincarry {
namespace {
constexpr uint32_t bad=0xc0000005,invalid=0xc000000d,notSupported=0xc00000bb;
template<class T> T read(uint64_t address){T value;std::memcpy(&value,reinterpret_cast<void *>(address),sizeof(value));return value;}
template<class T> void write(uint64_t address,T value){std::memcpy(reinterpret_cast<void *>(address),&value,sizeof(value));}
}
uint32_t GuestNT::synchronizationService(const std::string &name,const uint64_t *r) {
    auto valid=[&](uint64_t at,uint64_t size,bool writing=true){return guestAccess(at,size,writing);};
    auto argument=[&](unsigned index,uint64_t &value) {
        if(r[4]>UINT64_MAX-40-8*(index-4))return false;
        uint64_t at=r[4]+40+8*(index-4);
        if(!valid(at,8,false))return false;value=read<uint64_t>(at);return true;
    };
    if(name=="NtWaitForSingleObject"||name=="NtWaitForMultipleObjects") {
        bool multiple=name=="NtWaitForMultipleObjects";
        uint32_t count=multiple?uint32_t(r[10]):1;
        uint32_t type=multiple?uint32_t(r[8]):1; // WaitAll=0, WaitAny=1.
        uint64_t timeout=multiple?0:r[8];
        if(multiple&&!argument(4,timeout))return bad;
        if(!count||count>64||type>1)return invalid;
        if((multiple?r[9]:r[2])&255)return notSupported;
        // Finite non-alertable relative waits only, with a one-second budget.
        // Reject before consuming any object when the mode is unsupported.
        if(!timeout)return notSupported;
        if(!valid(timeout,8,false))return bad;
        int64_t interval=read<int64_t>(timeout);
        if(interval>0||interval<-10000000)return notSupported;
        std::array<uint32_t,64> handles{};
        if(multiple&&!valid(r[2],uint64_t(count)*8,false))return bad;
        for(uint32_t i=0;i<count;++i) {
            uint64_t handle=multiple?read<uint64_t>(r[2]+i*8):r[10];
            if(handle>UINT32_MAX)return 0xc0000008;
            // Native host file/section/graphics handles are not Wine objects.
            if(handle>=0x10000000)return 0xc0000008;
            handles[i]=uint32_t(handle);
            if(type==0)for(uint32_t j=0;j<i;++j)if(handles[j]==handles[i])return invalid;
        }
        timespec start{};if(clock_gettime(CLOCK_MONOTONIC,&start))return 0xc0000001;
        uint64_t duration=uint64_t(-interval)*100;
        for(;;) {
            uint32_t status=wc_wineserver_poll(session,handles.data(),count,type==0);
            if(status!=0x102)return status;
            timespec now{};if(clock_gettime(CLOCK_MONOTONIC,&now))return 0xc0000001;
            uint64_t elapsed=uint64_t(now.tv_sec-start.tv_sec)*1000000000+now.tv_nsec-start.tv_nsec;
            if(elapsed>=duration)return 0x102;
            uint64_t rest=std::min<uint64_t>(duration-elapsed,1000000);
            timespec delay{0,long(rest)};
            while(nanosleep(&delay,&delay))if(errno!=EINTR)return 0xc0000001;
        }
    }

    bool semaphore=name.find("Semaphore")!=std::string::npos;
    uint32_t handle=uint32_t(r[10]);WCWineSyncState state{};
    if(name=="NtCreateMutant"||name=="NtCreateSemaphore") {
        if(!valid(r[10],8))return bad;
        if(r[8]) {
            if(!valid(r[8],48,false))return bad;
            if(read<uint32_t>(r[8])!=48)return invalid;
            if(read<uint64_t>(r[8]+8)||read<uint64_t>(r[8]+16)||read<uint64_t>(r[8]+32)||read<uint64_t>(r[8]+40)||
               (read<uint32_t>(r[8]+24)&~0xc0u))return notSupported;
        }
        uint64_t maximum=0;
        if(semaphore&&!argument(4,maximum))return bad;
        int32_t initial=semaphore?int32_t(r[9]):!!(r[9]&255);
        handle=0;
        uint32_t status=wc_wineserver_sync(session,semaphore?WC_SEMAPHORE_CREATE:WC_MUTEX_CREATE,
            uint32_t(r[2]),&handle,initial,int32_t(maximum),&state);
        if(!status)write<uint64_t>(r[10],handle);return status;
    }
    if(r[10]>UINT32_MAX||r[10]>=0x10000000)return 0xc0000008;
    if(name=="NtReleaseMutant"||name=="NtReleaseSemaphore") {
        uint64_t output=semaphore?r[8]:r[2];
        if(output&&!valid(output,4))return bad;
        uint32_t status=wc_wineserver_sync(session,semaphore?WC_SEMAPHORE_RELEASE:WC_MUTEX_RELEASE,
            0,&handle,semaphore?int32_t(r[2]):0,0,&state);
        if(!status&&output)write<int32_t>(output,state.count);return status;
    }
    if(name=="NtQueryMutant"||name=="NtQuerySemaphore") {
        uint64_t returned=0;if(!argument(4,returned)||(returned&&!valid(returned,4)))return bad;
        if(uint32_t(r[2]))return 0xc0000003;
        if(uint32_t(r[9])!=8)return 0xc0000004;
        if(!valid(r[8],8))return bad;
        uint32_t status=wc_wineserver_sync(session,semaphore?WC_SEMAPHORE_QUERY:WC_MUTEX_QUERY,0,&handle,0,0,&state);
        if(!status) {
            uint8_t data[8]={};std::memcpy(data,&state.count,4);
            if(semaphore)std::memcpy(data+4,&state.maximum,4);
            else {data[4]=!!state.owned;data[5]=!!state.abandoned;}
            std::memcpy(reinterpret_cast<void *>(r[8]),data,8);
            if(returned)write<uint32_t>(returned,8);
        }
        return status;
    }
    return stopAt(name);
}
}
