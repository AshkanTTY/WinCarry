#include "GuestNT.h"
#include <cstring>
#include <set>
#include <stdexcept>
#include <time.h>
#include <cstdio>
#include <sys/utsname.h>
#include <vector>
#include <unistd.h>
#include <cerrno>

namespace wincarry {
namespace {
constexpr uint32_t bad=0xc0000005,invalid=0xc000000d,notSupported=0xc00000bb;
template<class T> T read(uint64_t address) { T value; std::memcpy(&value,reinterpret_cast<void *>(address),sizeof(value));return value; }
template<class T> void write(uint64_t address,T value) { std::memcpy(reinterpret_cast<void *>(address),&value,sizeof(value)); }
}
void GuestNT::bind(PEImage &image,uint64_t address) {
    std::set<uint32_t> patched;
    for(const auto &item:image.exports()) {
        if(item.name.size()<3 || item.name.substr(0,2)!="Nt" || patched.contains(item.rva))continue;
        if(item.rva>image.size() || image.size()-item.rva<24)continue;
        auto *code=reinterpret_cast<uint8_t *>(address+item.rva);
        const uint8_t prefix[]={0x4c,0x8b,0xd1,0xb8};
        if(std::memcmp(code,prefix,4))continue;
        if(names.size()>=1024)throw std::runtime_error("Too many NT gateways");
        names.push_back(item.name);
        uint32_t number=uint32_t(names.size());
        uint8_t gateway[]={0x4c,0x8b,0xd1,0xb8,0,0,0,0,0x0f,0x05,0x49,0xbb,0,0,0,0,0,0,0,0,0x41,0xff,0x23,0xc3};
        returnTargets[number-1]=address+item.rva+23;
        uint64_t cell=reinterpret_cast<uint64_t>(&returnTargets[number-1]);
        std::memcpy(gateway+12,&cell,8);
        std::memcpy(gateway+4,&number,4);std::memcpy(code,gateway,sizeof(gateway));
        patched.insert(item.rva);
    }
    uint32_t slot=image.exportedWritableData("__wine_unix_call_dispatcher",8);
    uint64_t gateway=0,size=GuestMemory::page;
    if(memory.allocate(gateway,size,0x3000,4))throw std::runtime_error("Cannot allocate Unix gateway");
    if(names.size()>=1024)throw std::runtime_error("Too many NT gateways");
    names.push_back("WineUnixCall");uint32_t number=uint32_t(names.size());
    uint8_t code[]={0x4c,0x8b,0xd1,0xb8,0,0,0,0,0x0f,0x05,0x49,0xbb,0,0,0,0,0,0,0,0,0x41,0xff,0x23,0xc3};
    returnTargets[number-1]=gateway+23;
    uint64_t cell=reinterpret_cast<uint64_t>(&returnTargets[number-1]);
    std::memcpy(code+4,&number,4);std::memcpy(code+12,&cell,8);
    std::memcpy(reinterpret_cast<void *>(gateway),code,sizeof(code));
    std::memcpy(reinterpret_cast<void *>(address+slot),&gateway,8);unixGateway=gateway;
}
uint32_t GuestNT::stopAt(std::string_view name) noexcept{
    try{unsupported.assign(name);}catch(...){unsupported="NT failure";}
    if(stop)for(size_t i=0;i<names.size();++i)returnTargets[i]=stop;
    return 0xc0000002;
}
uint32_t GuestNT::invoke(void *opaque,uint64_t number,const uint64_t *registers) noexcept {
    auto &self=*static_cast<GuestNT *>(opaque);
    if(!number || number>self.names.size())return self.stopAt("Unknown NT service number");
    if(++self.calls>100000)return self.stopAt("Startup NT call budget exceeded");
    const auto &name=self.names[number-1];
    uint32_t status;
    try{status=self.dispatch(name,registers);}catch(...){return self.stopAt("NT host failure");}
    std::fprintf(stderr,"[WinCarry-NT] %s -> %08x\n",name.c_str(),status);
    return status;
}
uint32_t GuestNT::dispatch(const std::string &name,const uint64_t *r) {
    if(name=="NtInitializeNlsFiles"||name=="NtGetNlsSectionPtr"||name=="NtQueryDefaultLocale"||
       name=="NtQueryDefaultUILanguage"||name=="NtQueryInstallUILanguage")return nlsService(name,r);
    if(name=="NtAreMappedFilesTheSame"||name=="NtCreateSection"||name=="NtQuerySection"||name=="NtMapViewOfSection"||name=="NtUnmapViewOfSection"||
       (name=="NtClose"&&r[10]<=UINT32_MAX&&sections.contains(uint32_t(r[10]))))return sectionService(name,r);
    if(name=="NtOpenFile"||name=="NtReadFile"||name=="NtFsControlFile"||name=="NtQueryInformationFile"||name=="NtQueryVolumeInformationFile"||
       (name=="NtClose"&&r[10]<=UINT32_MAX&&files.contains(uint32_t(r[10]))))return fileService(name,r);
    auto valid=[&](uint64_t at,uint64_t size,bool writing=true){return memory.access(at,size,writing);};
    auto argument=[&](unsigned index,uint64_t &value) {
        if(index<4) {const unsigned regs[]={10,2,8,9};value=r[regs[index]];return true;}
        if(r[4]>UINT64_MAX-40-8*(index-4))return false;
        uint64_t at=r[4]+40+8*(index-4);
        if(!valid(at,8,false))return false;value=read<uint64_t>(at);return true;
    };
    uint64_t fifth=0,sixth=0;
    if(name=="WineUnixCall") {
        uint32_t code=uint32_t(r[2]);
        if(code!=2)return stopAt("WineUnixCall(code="+std::to_string(code)+")");
        if(!valid(r[8],16,false))return bad;
        uint64_t data=read<uint64_t>(r[8]);uint32_t length=read<uint32_t>(r[8]+8);
        if(length>16384||length>1024*1024-debugBytes)return stopAt("Wine debug output budget");
        if(length&&!valid(data,length,false))return bad;
        if(!length)return 0;
        debugBytes+=length;
        ssize_t count;do{count=::write(STDERR_FILENO,reinterpret_cast<void *>(data),length);}while(count<0&&errno==EINTR);
        return uint32_t(count);
    }
    if(name=="NtGetNextThread") {
        if(r[10]!=UINT64_MAX)return notSupported;
        if(r[2]>UINT32_MAX&&r[2]!=UINT64_MAX-1)return 0xc0000008;
        if(!argument(4,fifth)||!argument(5,sixth)||!valid(sixth,8))return bad;
        if(uint32_t(r[9])&~2u)return notSupported;
        if(uint32_t(r[8])&~(0x40u|0x800u|0x100000u|0x20000u))return notSupported;
        if(threadHandles.size()>=256)return 0xc000009a;
        uint32_t handle=0,status=wc_wineserver_next_thread(session,uint32_t(r[10]),uint32_t(r[2]),uint32_t(r[8]),uint32_t(r[9]),uint32_t(fifth),&handle);
        if(!status) {
            try{threadHandles.emplace(handle,uint32_t(r[8]));}
            catch(...){int state=0;wc_wineserver_event(session,4,0,&handle,0,&state);throw;}
        }
        write<uint64_t>(sixth,handle);return status;
    }
    if(name=="NtOpenProcessToken"||name=="NtOpenProcessTokenEx"||name=="NtOpenThreadToken"||name=="NtOpenThreadTokenEx") {
        bool thread=name=="NtOpenThreadToken"||name=="NtOpenThreadTokenEx";
        bool extended=name.ends_with("Ex");
        uint64_t output=thread?r[9]:r[8];uint32_t attributes=0;
        if(extended){attributes=uint32_t(thread?r[9]:r[8]);if(thread){if(!argument(4,output))return bad;}else output=r[9];}
        if(attributes&~2u)return notSupported;
        if(!valid(output,8))return bad;
        if(r[10]>UINT32_MAX && r[10]!=(thread?UINT64_MAX-1:UINT64_MAX))return 0xc0000008;
        uint32_t token=0;
        uint32_t status=wc_wineserver_open_token(session,uint32_t(r[10]),uint32_t(r[2]),attributes,
            thread?(1|((r[8]&255)?2:0)):0,&token);
        write<uint64_t>(output,token);return status;
    }
    if(name=="NtQueryInformationToken") {
        if(uint32_t(r[2])!=1)return stopAt("NtQueryInformationToken(class="+std::to_string(uint32_t(r[2]))+")");
        if(!argument(4,fifth)||(fifth&&!valid(fifth,4)))return bad;
        if(r[10]>UINT32_MAX && (r[10]<UINT64_MAX-5||r[10]>UINT64_MAX-3))return 0xc0000008;
        uint8_t sid[68]={};size_t sidLength=0;
        uint32_t status=wc_wineserver_token_user(session,uint32_t(r[10]),sid,sizeof(sid),&sidLength);
        if(status)return status;
        if(sidLength<8||sid[0]!=1||sid[1]>15||sidLength!=8+4*size_t(sid[1]))return 0xc0000001;
        uint32_t required=uint32_t(16+sidLength);
        if(uint32_t(r[9])<required){if(fifth)write<uint32_t>(fifth,required);return 0xc0000023;}
        if(!valid(r[8],required))return bad;
        uint8_t data[84]={};uint64_t pointer=r[8]+16;
        std::memcpy(data,&pointer,8);std::memcpy(data+16,sid,sidLength);
        std::memcpy(reinterpret_cast<void *>(r[8]),data,required);
        if(fifth)write<uint32_t>(fifth,required);return 0;
    }
    if(name=="NtQuerySystemInformation") {
        uint32_t infoClass=uint32_t(r[10]),length=uint32_t(r[8]);
        if(r[9]&&!valid(r[9],4))return bad;
        std::vector<uint8_t> data;
        bool exact=false;
        if(infoClass==1000) { // Wine extension: four NUL-terminated byte strings.
            utsname host{};if(uname(&host))return 0xc0000001;
            const std::string build=std::string("WinCarry original host (Wine ")+wc_wine_version()+")";
            for(const char *part:std::initializer_list<const char *>{wc_wine_version(),build.c_str(),host.sysname,host.release}) {
                size_t count=std::strlen(part)+1;
                data.insert(data.end(),part,part+count);
            }
        } else if(infoClass==0||infoClass==114) {
            // SYSTEM_BASIC_INFORMATION, AMD64 ABI. This is the admitted guest
            // configuration, not a report of unrestricted host RAM/CPU access.
            data.resize(64);exact=true;
            auto set=[&](size_t offset,auto value){std::memcpy(data.data()+offset,&value,sizeof(value));};
            set(4,uint32_t(156250));set(8,uint32_t(GuestMemory::page));
            constexpr uint32_t pages=128*1024*1024/GuestMemory::page;
            set(12,pages);set(16,uint32_t(0));set(20,pages-1);
            set(24,uint64_t(GuestMemory::granularity));set(32,uint64_t(65536));
            set(40,uint64_t(0x7ffffffeffffULL));set(48,uint64_t(1));data[56]=1;
        } else return stopAt("NtQuerySystemInformation(class="+std::to_string(infoClass)+")");
        uint32_t required=uint32_t(data.size());
        if((exact&&length!=required)||length<required) {
            if(r[9])write<uint32_t>(r[9],required);
            return 0xc0000004;
        }
        if(!valid(r[2],required))return bad;
        std::memcpy(reinterpret_cast<void *>(r[2]),data.data(),data.size());
        if(r[9])write<uint32_t>(r[9],required);return 0;
    }
    if(name=="NtOpenKey" || name=="NtOpenKeyEx" || name=="NtOpenDirectoryObject" || name=="NtCreateKey") {
        if(!valid(r[10],8)||!valid(r[8],48,false))return bad;
        uint64_t attr=r[8],parent=read<uint64_t>(attr+8),string=read<uint64_t>(attr+16);
        if(read<uint32_t>(attr)!=48)return invalid;
        if(parent>UINT32_MAX)return 0xc0000008;
        if(read<uint64_t>(attr+32)||read<uint64_t>(attr+40))return notSupported;
        if(name=="NtOpenKeyEx"&&uint32_t(r[9]))return notSupported;
        uint32_t attributes=read<uint32_t>(attr+24);
        if(attributes&~0x40u)return notSupported;
        if(!valid(string,16,false))return bad;
        uint16_t length=read<uint16_t>(string),maximum=read<uint16_t>(string+2);
        uint64_t data=read<uint64_t>(string+8);
        if(length%2||length>4096||length>maximum)return invalid;
        if(length&&!valid(data,length,false))return bad;
        uint64_t options=0,disposition=0;
        if(name=="NtCreateKey") {
            if(uint32_t(r[9]))return invalid;
            if(!argument(4,fifth)||!argument(5,options)||!argument(6,disposition))return bad;
            if(fifth||(uint32_t(options)&~1u))return notSupported;
            if(disposition&&!valid(disposition,4))return bad;
            if(length>4080)return invalid;
        }
        // Copy input before host work: guest output may alias its attributes/name.
        std::u16string copy(length/2,u'\0');
        if(length)std::memcpy(copy.data(),reinterpret_cast<void *>(data),length);
        uint32_t handle=0,status;
        if(name=="NtCreateKey") {
            status=wc_wineserver_create_key(session,uint32_t(parent),uint32_t(r[2]),attributes,uint32_t(options),
                reinterpret_cast<const uint16_t *>(copy.data()),length,&handle);
            if(status==0||status==0x40000000u) {
                if(disposition)write<uint32_t>(disposition,status==0?1:2);
                status=0;
            }
        } else status=wc_wineserver_open_name(session,name=="NtOpenDirectoryObject"?1:0,
            uint32_t(parent),uint32_t(r[2]),attributes|(name=="NtOpenDirectoryObject"?0:0x40),
            reinterpret_cast<const uint16_t *>(copy.data()),length,&handle);
        write<uint64_t>(r[10],handle);return status;
    }
    if(name=="NtQueryInformationProcess"||name=="NtQueryInformationThread"){
        bool thread=name=="NtQueryInformationThread";
        if(thread&&r[10]!=UINT64_MAX-1) {
            if(r[10]>UINT32_MAX||!threadHandles.contains(uint32_t(r[10])))return 0xc0000008;
            if(!(threadHandles.at(uint32_t(r[10]))&(0x40u|0x800u)))return 0xc0000022;
        } else if(!thread&&r[10]!=UINT64_MAX)return notSupported;
        if(!thread&&uint32_t(r[2])==37) { // ProcessImageInformation
            if(!hasMainImageInformation)return notSupported;
            if(!argument(4,fifth)||(fifth&&!valid(fifth,4)))return bad;
            if(uint32_t(r[9])<mainImageInformation.size()){
                if(fifth)write<uint32_t>(fifth,uint32_t(mainImageInformation.size()));return 0xc0000004;
            }
            if(!valid(r[8],mainImageInformation.size()))return bad;
            std::memcpy(reinterpret_cast<void *>(r[8]),mainImageInformation.data(),mainImageInformation.size());
            if(fifth)write<uint32_t>(fifth,uint32_t(mainImageInformation.size()));return 0;
        }
        if(uint32_t(r[2]))return stopAt(name+"(class="+std::to_string(uint32_t(r[2]))+")");
        if(r[9]<48||!argument(4,fifth))return invalid;
        if(!valid(r[8],48)||(fifth&&!valid(fifth,4)))return bad;
        uint8_t info[48]={};uint32_t pending=0x103,priority=8;uint64_t affinity=1;
        std::memcpy(info,&pending,4);
        if(thread){std::memcpy(info+8,&teb,8);std::memcpy(info+16,&pid,8);std::memcpy(info+24,&tid,8);std::memcpy(info+32,&affinity,8);std::memcpy(info+40,&priority,4);std::memcpy(info+44,&priority,4);}
        else {std::memcpy(info+8,&peb,8);std::memcpy(info+16,&affinity,8);std::memcpy(info+24,&priority,4);std::memcpy(info+32,&pid,8);}
        std::memcpy(reinterpret_cast<void *>(r[8]),info,48);if(fifth)write<uint32_t>(fifth,48);return 0;
    }
    if(name=="NtAllocateVirtualMemory" || name=="NtFreeVirtualMemory" || name=="NtProtectVirtualMemory") {
        if(r[10]!=UINT64_MAX)return notSupported;
        uint64_t basePointer=r[2],sizePointer=name=="NtAllocateVirtualMemory"?r[9]:r[8];
        if(!valid(basePointer,8) || !valid(sizePointer,8))return bad;
        uint64_t at=read<uint64_t>(basePointer),size=read<uint64_t>(sizePointer);
        if(name!="NtAllocateVirtualMemory"){
            uint64_t first=at,count=size;
            if(name=="NtFreeVirtualMemory"&&r[9]==0x8000){if(!memory.allocation(at,first,count))return invalid;}
            else {
                if(!size||at>UINT64_MAX-size||at+size>UINT64_MAX-(GuestMemory::page-1))return invalid;
                first=at&~(GuestMemory::page-1);count=((at+size+GuestMemory::page-1)&~(GuestMemory::page-1))-first;
            }
            auto overlaps=[&](uint64_t pointer,uint64_t bytes){return pointer<=UINT64_MAX-bytes&&pointer<first+count&&first<pointer+bytes;};
            if(overlaps(basePointer,8)||overlaps(sizePointer,8))return bad;
            if(name=="NtProtectVirtualMemory"){
                if(!argument(4,fifth)||!valid(fifth,4))return bad;
                if(overlaps(fifth,4))return bad;
            }
        }
        if(name=="NtFreeVirtualMemory")
            for(const auto &[base,image]:registeredImages)if(at>=base&&at-base<image.size)return notSupported;
        if(name=="NtFreeVirtualMemory")
            for(const auto &[base,length]:nlsViews)if(at>=base&&at-base<length)return notSupported;
        if(name=="NtFreeVirtualMemory")
            for(const auto &[base,view]:imageViews)if(at>=base&&at-base<view.size)return notSupported;
        uint32_t status;
        if(name=="NtAllocateVirtualMemory") {
            if(r[8])return notSupported;
            if(!argument(4,fifth)||!argument(5,sixth))return bad;
            status=memory.allocate(at,size,uint32_t(fifth),uint32_t(sixth));
        } else if(name=="NtFreeVirtualMemory") status=memory.release(at,size,uint32_t(r[9]));
        else {
            if(!argument(4,fifth)||!valid(fifth,4))return bad;
            uint32_t old=0;status=memory.protect(at,size,uint32_t(r[9]),old);
            if(!status)write<uint32_t>(fifth,old);
        }
        if(!status) {write<uint64_t>(basePointer,at);write<uint64_t>(sizePointer,size);}
        return status;
    }
    if(name=="NtQueryVirtualMemory") {
        if(r[10]!=UINT64_MAX)return notSupported;
        if(uint32_t(r[8]))return stopAt("NtQueryVirtualMemory(class="+std::to_string(uint32_t(r[8]))+")");
        if(!argument(4,fifth)||!argument(5,sixth)||fifth<48)return invalid;
        if(!valid(r[9],48)||(sixth&&!valid(sixth,8)))return bad;
        uint64_t base=0,size=0;uint32_t state=0,protection=0;
        if(!memory.query(r[2],base,size,state,protection))return invalid;
        uint64_t allocationBase=base,allocationSize=0;uint32_t allocationProtection=protection;
        memory.allocation(r[2],allocationBase,allocationSize,&allocationProtection);
        uint8_t info[48]={};std::memcpy(info,&base,8);std::memcpy(info+8,&allocationBase,8);
        std::memcpy(info+16,&allocationProtection,4);std::memcpy(info+24,&size,8);
        std::memcpy(info+32,&state,4);std::memcpy(info+36,&protection,4);
        uint32_t type=0x20000;
        for(const auto &[imageBase,view]:imageViews)if(r[2]>=imageBase&&r[2]-imageBase<view.size){type=0x1000000;break;}
        for(const auto &[imageBase,image]:registeredImages)if(r[2]>=imageBase&&r[2]-imageBase<image.size){type=0x1000000;break;}
        for(const auto &[mappedBase,length]:nlsViews)if(r[2]>=mappedBase&&r[2]-mappedBase<length){type=0x40000;break;}
        std::memcpy(info+40,&type,4);
        std::memcpy(reinterpret_cast<void *>(r[9]),info,48);if(sixth)write<uint64_t>(sixth,48);return 0;
    }
    if(name=="NtQuerySystemTime" || name=="NtQueryPerformanceCounter") {
        if(!valid(r[10],8) || (name=="NtQueryPerformanceCounter"&&r[2]&&!valid(r[2],8)))return bad;
        timespec time{};bool counter=name=="NtQueryPerformanceCounter";
        if(clock_gettime(counter?CLOCK_MONOTONIC:CLOCK_REALTIME,&time))return 0xc0000001;
        uint64_t value=counter?uint64_t(time.tv_sec)*1000000000+time.tv_nsec:116444736000000000ULL+uint64_t(time.tv_sec)*10000000+time.tv_nsec/100;
        write<uint64_t>(r[10],value);if(counter&&r[2])write<uint64_t>(r[2],1000000000);return 0;
    }
    int state=0;uint32_t handle=uint32_t(r[10]);
    if(name=="NtCreateEvent") {
        if(r[8] || r[9]>1)return notSupported;
        if(!valid(r[10],8)||!argument(4,fifth))return bad;
        state=fifth&255;
        uint32_t status=wc_wineserver_event(session,0,uint32_t(r[2]),&handle,r[9]==0,&state);
        if(!status)write<uint64_t>(r[10],handle);return status;
    }
    if(name=="NtSetEvent" || name=="NtResetEvent") {
        if(r[10]>UINT32_MAX)return 0xc0000008;
        if(r[2]&&!valid(r[2],4))return bad;
        uint32_t status=wc_wineserver_event(session,name=="NtSetEvent"?1:2,0,&handle,0,&state);
        if(!status&&r[2])write<int32_t>(r[2],state);return status;
    }
    if(name=="NtClose") {
        if(r[10]>UINT32_MAX)return 0xc0000008;
        uint32_t status=wc_wineserver_event(session,4,0,&handle,0,&state);
        if(!status)threadHandles.erase(handle);return status;
    }
    return stopAt(name);
}
}
