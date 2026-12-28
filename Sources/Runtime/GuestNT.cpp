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
void GuestNT::refreshSharedData() {
    if(!sharedData)return;
    timespec mono{},real{};if(clock_gettime(CLOCK_MONOTONIC,&mono)||clock_gettime(CLOCK_REALTIME,&real))throw std::runtime_error("Cannot read guest metadata clocks");
    uint64_t base=sharedData,size=GuestMemory::page;uint32_t old=0;
    if(memory.protect(base,size,4,old))throw std::runtime_error("Cannot update shared metadata");
    auto systemTime=[&](unsigned offset,uint64_t value){write<uint32_t>(sharedData+offset,uint32_t(value));write<uint32_t>(sharedData+offset+4,uint32_t(value>>32));write<uint32_t>(sharedData+offset+8,uint32_t(value>>32));};
    systemTime(8,uint64_t(mono.tv_sec)*10000000+mono.tv_nsec/100);
    systemTime(0x14,116444736000000000ull+uint64_t(real.tv_sec)*10000000+real.tv_nsec/100);
    systemTime(0x320,uint64_t(mono.tv_sec)*1000+mono.tv_nsec/1000000);
    write<uint32_t>(sharedData,uint32_t(uint64_t(mono.tv_sec)*1000+mono.tv_nsec/1000000));
    if(memory.protect(base,size,2,old))throw std::runtime_error("Cannot restore shared metadata protection");
}
void GuestNT::bind(PEImage &image,uint64_t address,bool unixDispatcher) {
    std::set<uint32_t> patched;
    for(const auto &item:image.exports()) {
        if(item.name.size()<3 || item.name.substr(0,2)!="Nt" || patched.contains(item.rva))continue;
        if(item.rva>image.size() || image.size()-item.rva<24)continue;
        auto *code=reinterpret_cast<uint8_t *>(address+item.rva);
        const uint8_t prefix[]={0x4c,0x8b,0xd1,0xb8};
        if(std::memcmp(code,prefix,4))continue;
        if(names.size()>=gatewayLimit)throw std::runtime_error("Too many NT gateways");
        names.push_back(item.name);
        uint32_t number=uint32_t(names.size());
        uint8_t gateway[]={0x4c,0x8b,0xd1,0xb8,0,0,0,0,0x0f,0x05,0x49,0xbb,0,0,0,0,0,0,0,0,0x41,0xff,0x23,0xc3};
        returnTargets[number-1]=address+item.rva+23;
        resumeTargets[number-1]=returnTargets[number-1];
        uint64_t cell=reinterpret_cast<uint64_t>(&returnTargets[number-1]);
        std::memcpy(gateway+12,&cell,8);
        std::memcpy(gateway+4,&number,4);std::memcpy(code,gateway,sizeof(gateway));
        patched.insert(item.rva);
    }
    if(!unixDispatcher)return;
    uint32_t slot=image.exportedWritableData("__wine_unix_call_dispatcher",8);
    uint64_t gateway=0,size=GuestMemory::page;
    if(memory.allocate(gateway,size,0x3000,4))throw std::runtime_error("Cannot allocate Unix gateway");
    if(names.size()>=gatewayLimit)throw std::runtime_error("Too many NT gateways");
    names.push_back("WineUnixCall");uint32_t number=uint32_t(names.size());
    uint8_t code[]={0x4c,0x8b,0xd1,0xb8,0,0,0,0,0x0f,0x05,0x49,0xbb,0,0,0,0,0,0,0,0,0x41,0xff,0x23,0xc3};
    returnTargets[number-1]=gateway+23;
    resumeTargets[number-1]=returnTargets[number-1];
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
    self.activeGateway=unsigned(number-1);self.returnTargets[number-1]=self.resumeTargets[number-1];
    uint32_t status;
    try{self.refreshSharedData();status=self.dispatch(name,registers);}catch(...){return self.stopAt("NT host failure");}
    std::fprintf(stderr,"[WinCarry-NT] %s -> %08x\n",name.c_str(),status);
    return status;
}
uint32_t GuestNT::dispatch(const std::string &name,const uint64_t *r) {
    if(name.starts_with("NtUser")||name=="WinCarryWindowCallback")return windowService(name,r);
    if(name.starts_with("NtGdi"))return graphicsService(name,r);
    if(name=="NtWaitForSingleObject"||name=="NtWaitForMultipleObjects"||name=="NtCreateMutant"||name=="NtReleaseMutant"||name=="NtQueryMutant"||name=="NtCreateSemaphore"||name=="NtReleaseSemaphore"||name=="NtQuerySemaphore")return synchronizationService(name,r);
    if(name=="NtInitializeNlsFiles"||name=="NtGetNlsSectionPtr"||name=="NtQueryDefaultLocale"||
       name=="NtQueryDefaultUILanguage"||name=="NtQueryInstallUILanguage")return nlsService(name,r);
    if(name=="NtAreMappedFilesTheSame"||name=="NtCreateSection"||name=="NtQuerySection"||name=="NtMapViewOfSection"||name=="NtUnmapViewOfSection"||
       (name=="NtClose"&&r[10]<=UINT32_MAX&&sections.contains(uint32_t(r[10]))))return sectionService(name,r);
    if(name=="NtOpenFile"||name=="NtCreateFile"||name=="NtQueryAttributesFile"||name=="NtQueryFullAttributesFile"||name=="NtReadFile"||name=="NtFsControlFile"||name=="NtQueryInformationFile"||name=="NtQueryVolumeInformationFile"||
       (name=="NtClose"&&r[10]<=UINT32_MAX&&files.contains(uint32_t(r[10]))))return fileService(name,r);
    auto valid=[&](uint64_t at,uint64_t size,bool writing=true){return guestAccess(at,size,writing);};
    auto argument=[&](unsigned index,uint64_t &value) {
        if(index<4) {const unsigned regs[]={10,2,8,9};value=r[regs[index]];return true;}
        if(r[4]>UINT64_MAX-40-8*(index-4))return false;
        uint64_t at=r[4]+40+8*(index-4);
        if(!valid(at,8,false))return false;value=read<uint64_t>(at);return true;
    };
    uint64_t fifth=0,sixth=0;
    if(name=="NtContinue") {
        if(!startupContext||contextContinued||r[10]!=startupContext)return stopAt("NtContinue outside initial thread startup");
        if(!valid(r[10],0x4d0,false)||!valid(r[4]-8,8))return stopAt("NtContinue invalid initial context");
        uint64_t context=r[10];
        if(read<uint32_t>(context+0x30)!=0x100003||read<uint16_t>(context+0x38)!=0x33||read<uint16_t>(context+0x42)!=0x2b)return stopAt("NtContinue unsupported initial context flags");
        uint32_t flags=read<uint32_t>(context+0x44);
        if(flags&~0xed7u)return stopAt("NtContinue unsupported initial flags");
        uint64_t rip=read<uint64_t>(context+0xf8),rsp=read<uint64_t>(context+0x98);
        if(rip!=startupRip||rsp!=startupRsp||read<uint64_t>(context+0x80)!=startupRoutine||read<uint64_t>(context+0x88)!=peb||!valid(rsp,8))return stopAt("NtContinue initial context mismatch");
        constexpr unsigned offsets[]={0x78,0x80,0x88,0x90,0x98,0xa0,0xa8,0xb0,0xb8,0xc0,0xc8,0xd0,0xd8,0xe0,0xe8,0xf0};
        std::vector<uint8_t> code;code.reserve(192);
        auto immediate=[&](uint64_t value,unsigned bytes){for(unsigned i=0;i<bytes;++i)code.push_back(uint8_t(value>>(8*i)));};
        code.push_back(0x68);immediate(flags|2,4);code.push_back(0x9d);
        for(unsigned i=0;i<16;++i){code.push_back(i<8?0x48:0x49);code.push_back(uint8_t(0xb8+(i&7)));immediate(read<uint64_t>(context+offsets[i]),8);}
        code.insert(code.end(),{0xff,0x25,0,0,0,0});immediate(rip,8);
        uint64_t gateway=0,size=GuestMemory::page;uint32_t status=memory.allocate(gateway,size,0x3000,0x40);
        if(status)return stopAt("NtContinue trampoline allocation failed");
        std::memcpy(reinterpret_cast<void *>(gateway),code.data(),code.size());queueCodeChange(gateway,size);
        for(size_t i=0;i<names.size();++i)if(names[i]=="NtContinue")returnTargets[i]=gateway;
        contextContinued=true;return 0;
    }
    if(name=="NtTerminateProcess") {
        if(r[10]&&r[10]!=UINT64_MAX)return notSupported;
        uint32_t code=uint32_t(r[2]);uint32_t status=wc_wineserver_terminate_self(session,r[10]!=0,code);
        if(!status&&r[10]) {
            processExited=true;processExitCode=code;
            for(size_t i=0;i<names.size();++i)returnTargets[i]=stop;
        }
        return status;
    }
    if(name=="WineUnixCall") {
        uint32_t code=uint32_t(r[2]);
        if(code==10) {
            // Pinned Wine's optional anonymous-JIT-alias query (v1, 88 bytes).
            // WinCarry guest allocations have no RX/RW aliases: only FEX's
            // separate native code pool does. Report that actual absence.
            if(!valid(r[8],88)||read<uint32_t>(r[8])!=88||read<uint32_t>(r[8]+4)!=1)return invalid;
            if(!valid(read<uint64_t>(r[8]+8),1,false))return bad;
            std::memset(reinterpret_cast<void *>(r[8]+16),0,72);return 0;
        }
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
        if(infoClass==0xf00d) {
            // Optional shared-futex-table query in the pinned Wine port. Our
            // process owns one ntdll copy; Wine's private-table fallback applies.
            // Never expose a native host pointer or import another host runtime.
            if(r[9])write<uint32_t>(r[9],8);
            if(length!=8)return 0xc0000004;
            if(!valid(r[2],8))return bad;
            write<uint64_t>(r[2],0);return notSupported;
        }
        std::vector<uint8_t> data;
        bool exact=false;
        if(infoClass==1000) { // Wine extension: four NUL-terminated byte strings.
            utsname host{};if(uname(&host))return 0xc0000001;
            const std::string build=std::string("WinCarry original host (Wine ")+wc_wine_version()+")";
            for(const char *part:std::initializer_list<const char *>{wc_wine_version(),build.c_str(),host.sysname,host.release}) {
                size_t count=std::strlen(part)+1;
                data.insert(data.end(),part,part+count);
            }
        } else if(infoClass==93||infoClass==102) {
            data.resize(infoClass==102?432:172); // Explicit initial guest timezone: UTC, no DST.
            const char16_t zone[]=u"UTC";
            std::memcpy(data.data()+4,zone,sizeof(zone));std::memcpy(data.data()+88,zone,sizeof(zone));
            if(infoClass==102){std::memcpy(data.data()+172,zone,sizeof(zone));data[428]=1;}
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
    if(name=="NtQueryValueKey"||name=="NtSetValueKey") {
        if(r[10]>UINT32_MAX)return 0xc0000008;
        if(!valid(r[2],16,false))return bad;
        uint16_t nameLength=read<uint16_t>(r[2]),maximum=read<uint16_t>(r[2]+2);
        uint64_t namePointer=read<uint64_t>(r[2]+8);
        if(nameLength%2||nameLength>4096||nameLength>maximum)return invalid;
        if(nameLength&&!valid(namePointer,nameLength,false))return bad;
        std::u16string valueName(nameLength/2,u'\0');
        if(nameLength)std::memcpy(valueName.data(),reinterpret_cast<void *>(namePointer),nameLength);
        if(!argument(4,fifth)||!argument(5,sixth))return bad;
        if(name=="NtSetValueKey") {
            uint32_t length=uint32_t(sixth),type=uint32_t(r[9]);
            if(length>4096-nameLength)return notSupported;
            if(length&&!valid(fifth,length,false))return bad;
            std::vector<uint8_t> data(length);if(length)std::memcpy(data.data(),reinterpret_cast<void *>(fifth),length);
            size_t size=length;
            return wc_wineserver_value(session,1,uint32_t(r[10]),reinterpret_cast<const uint16_t *>(valueName.data()),nameLength,&type,data.data(),&size);
        }
        if(!valid(sixth,4))return bad;
        uint32_t infoClass=uint32_t(r[8]),length=uint32_t(fifth),type=0;
        uint32_t header=infoClass==1?20:infoClass==4?8:12;
        if(infoClass!=0&&infoClass!=1&&infoClass!=2&&infoClass!=4)return stopAt("NtQueryValueKey(class="+std::to_string(infoClass)+")");
        uint8_t value[4096]={};size_t size=sizeof(value);
        uint32_t status=wc_wineserver_value(session,0,uint32_t(r[10]),reinterpret_cast<const uint16_t *>(valueName.data()),nameLength,&type,value,&size);
        if(status)return status;
        if(size>sizeof(value))return notSupported;
        size_t fixed=header+((infoClass==0||infoClass==1)?nameLength:0);
        size_t required=fixed+(infoClass==0?0:size);
        std::vector<uint8_t> output(required);
        auto set=[&](size_t at,uint32_t number){std::memcpy(output.data()+at,&number,4);};
        set(infoClass==4?0:4,type);
        if(infoClass==0)set(8,nameLength);
        else if(infoClass==1){set(8,uint32_t(fixed));set(12,uint32_t(size));set(16,nameLength);}
        else set(infoClass==4?4:8,uint32_t(size));
        if(infoClass==0||infoClass==1)std::memcpy(output.data()+header,valueName.data(),nameLength);
        if(infoClass!=0&&size)std::memcpy(output.data()+fixed,value,size);
        size_t copied=std::min<size_t>(length,required);
        if(copied&&!valid(r[9],copied))return bad;
        if(copied)std::memcpy(reinterpret_cast<void *>(r[9]),output.data(),copied);
        write<uint32_t>(sixth,uint32_t(required));
        if(length<header)return 0xc0000023;
        return length<required?0x80000005:0;
    }
    if(name=="NtOpenKey" || name=="NtOpenKeyEx" || name=="NtOpenDirectoryObject" || name=="NtCreateKey") {
        if(!valid(r[10],8)||!valid(r[8],48,false))return bad;
        uint64_t attr=r[8],parent=read<uint64_t>(attr+8),string=read<uint64_t>(attr+16);
        if(read<uint32_t>(attr)!=48)return invalid;
        if(parent>UINT32_MAX)return 0xc0000008;
        if(read<uint64_t>(attr+32)||read<uint64_t>(attr+40))return notSupported;
        if(name=="NtOpenKeyEx"&&uint32_t(r[9]))return notSupported;
        uint32_t attributes=read<uint32_t>(attr+24);
        if(attributes&~(name=="NtCreateKey"?0xc0u:0x40u))return notSupported;
        if(!valid(string,16,false))return bad;
        uint16_t length=read<uint16_t>(string),maximum=read<uint16_t>(string+2);
        uint64_t data=read<uint64_t>(string+8);
        if(length%2||length>4096||length>maximum)return invalid;
        if(length&&!valid(data,length,false))return bad;
        uint64_t options=0,disposition=0;
        if(name=="NtCreateKey") {
            if(uint32_t(r[9]))return invalid;
            if(!argument(4,fifth)||!argument(5,options)||!argument(6,disposition))return bad;
            if(fifth){if(!valid(fifth,16,false))return bad;if(read<uint16_t>(fifth))return notSupported;}
            if(uint32_t(options)&~1u)return notSupported;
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
        } else if(!thread&&r[10]!=UINT64_MAX) {
            if(r[10]>UINT32_MAX||!processHandles.contains(uint32_t(r[10])))return 0xc0000008;
            if(!(processHandles.at(uint32_t(r[10]))&(0x400u|0x1000u)))return 0xc0000022;
        }
        if(!thread&&(uint32_t(r[2])==26||uint32_t(r[2])==7)) { // WOW64 pointer / guest debug port
            if(!argument(4,fifth)||(fifth&&!valid(fifth,4)))return bad;
            if(uint32_t(r[9])<8){if(fifth)write<uint32_t>(fifth,8);return 0xc0000004;}
            if(!valid(r[8],8))return bad;
            write<uint64_t>(r[8],0);if(fifth)write<uint32_t>(fifth,8);return 0;
        }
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
        if(uint32_t(r[9])<48||!argument(4,fifth))return invalid;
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
            if(name=="NtFreeVirtualMemory"&&uint32_t(r[9])==0x8000){if(!memory.allocation(at,first,count))return invalid;}
            else {
                uint64_t unit=GuestMemory::page;
                if(name=="NtProtectVirtualMemory")for(const auto &[base,view]:imageViews)if(at>=base&&at-base<view.size){unit=4096;break;}
                if(!size||at>UINT64_MAX-size||at+size>UINT64_MAX-(unit-1))return invalid;
                first=at&~(unit-1);count=((at+size+unit-1)&~(unit-1))-first;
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
        if(name!="NtAllocateVirtualMemory"&&bitmapAllocation(at))return notSupported;
        if(name!="NtAllocateVirtualMemory"&&sharedData&&at>=sharedData&&at-sharedData<GuestMemory::page)return notSupported;
        if(name!="NtAllocateVirtualMemory"&&apiSetData&&at>=apiSetData&&at-apiSetData<apiSetBytes)return notSupported;
        if(name!="NtAllocateVirtualMemory")for(const auto &[id,window]:userWindows)
            if(at>=window.payload&&at-window.payload<window.payloadSize)return notSupported;
        uint32_t status;
        if(name=="NtAllocateVirtualMemory") {
            if(r[8])return notSupported;
            if(!argument(4,fifth)||!argument(5,sixth))return bad;
            status=memory.allocate(at,size,uint32_t(fifth),uint32_t(sixth));
        } else if(name=="NtFreeVirtualMemory") status=memory.release(at,size,uint32_t(r[9]));
        else {
            if(!argument(4,fifth)||!valid(fifth,4))return bad;
            uint32_t old=0;bool image=false;
            for(const auto &[base,view]:imageViews)if(at>=base&&at-base<view.size){image=true;break;}
            status=image?protectImage(at,size,uint32_t(r[9]),old):memory.protect(at,size,uint32_t(r[9]),old);
            if(!status) {
                write<uint32_t>(fifth,old);

            }
        }
        if(!status) {queueCodeChange(at,size);write<uint64_t>(basePointer,at);write<uint64_t>(sizePointer,size);}
        return status;
    }
    if(name=="NtQueryVirtualMemory") {
        if(r[10]!=UINT64_MAX)return notSupported;
        // Native Unix libraries are deliberately unavailable. Wine's PE win32u
        // uses our syscall boundary instead; do not hand out a fictitious Unix table.
        if(uint32_t(r[8])==1000) {
            if(!argument(4,fifth)||!argument(5,sixth))return bad;
            if(fifth<8)return 0xc0000004;
            if(!valid(r[9],8)||(sixth&&!valid(sixth,8)))return bad;
            write<uint64_t>(r[9],0);if(sixth)write<uint64_t>(sixth,0);
            if(auto image=imageViews.find(r[2]);image!=imageViews.end()&&image->second.section->vulkan)
                return stopAt("Wine Vulkan Unix driver unavailable");
            return notSupported;
        }
        if(uint32_t(r[8]))return stopAt("NtQueryVirtualMemory(class="+std::to_string(uint32_t(r[8]))+")");
        if(!argument(4,fifth)||!argument(5,sixth)||fifth<48)return invalid;
        if(!valid(r[9],48)||(sixth&&!valid(sixth,8)))return bad;
        uint64_t base=0,size=0;uint32_t state=0,protection=0;
        if(!memory.query(r[2],base,size,state,protection))return invalid;
        imageQuery(r[2],base,size,protection);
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
    if(name=="NtDelayExecution") {
        if(r[10]&255)return notSupported;
        if(!valid(r[2],8,false))return bad;
        int64_t interval=read<int64_t>(r[2]);
        if(interval>0||interval<-10000000)return stopAt("NtDelayExecution interval exceeds diagnostic support");
        uint64_t ns=uint64_t(-interval)*100;
        timespec delay{time_t(ns/1000000000),long(ns%1000000000)};
        while(nanosleep(&delay,&delay))if(errno!=EINTR)return 0xc0000001;
        return 0;
    }
    if(name=="NtQuerySystemTime" || name=="NtQueryPerformanceCounter") {
        if(!valid(r[10],8) || (name=="NtQueryPerformanceCounter"&&r[2]&&!valid(r[2],8)))return bad;
        timespec time{};bool counter=name=="NtQueryPerformanceCounter";
        if(clock_gettime(counter?CLOCK_MONOTONIC:CLOCK_REALTIME,&time))return 0xc0000001;
        uint64_t value=counter?uint64_t(time.tv_sec)*1000000000+time.tv_nsec:116444736000000000ULL+uint64_t(time.tv_sec)*10000000+time.tv_nsec/100;
        write<uint64_t>(r[10],value);if(counter&&r[2])write<uint64_t>(r[2],1000000000);return 0;
    }
    int state=0;uint32_t handle=uint32_t(r[10]);
    if(name=="NtQueryEvent") {
        if(uint32_t(r[2]))return stopAt("NtQueryEvent(class="+std::to_string(uint32_t(r[2]))+")");
        if(!argument(4,fifth)||(fifth&&!valid(fifth,4)))return bad;
        if(uint32_t(r[9])<8){if(fifth)write<uint32_t>(fifth,8);return 0xc0000004;}
        if(!valid(r[8],8))return bad;
        if(r[10]>UINT32_MAX)return 0xc0000008;
        int manual=0;uint32_t status=wc_wineserver_query_event(session,handle,&manual,&state);
        if(!status){write<uint32_t>(r[8],manual?0:1);write<int32_t>(r[8]+4,state);if(fifth)write<uint32_t>(fifth,8);}
        return status;
    }
    if(name=="NtDuplicateObject") {
        if(r[10]!=UINT64_MAX||r[8]!=UINT64_MAX)return notSupported;
        bool selfThread=r[2]==UINT64_MAX-1,selfProcess=r[2]==UINT64_MAX;
        if(!selfThread&&!selfProcess&&(r[2]>UINT32_MAX||r[2]>=0x10000000))return 0xc0000008;
        uint64_t access,attributes,options;
        if(!argument(4,access)||!argument(5,attributes)||!argument(6,options)||!valid(r[9],8))return bad;
        if(uint32_t(options)&~2u||uint32_t(attributes)&~2u)return notSupported;
        if(duplicateHandles.size()>=256)return 0xc000009a;
        uint32_t output=0,status=wc_wineserver_duplicate(session,uint32_t(r[2]),uint32_t(access),uint32_t(attributes),uint32_t(options),&output);
        if(!status) {
            uint32_t granted=0;
            status=wc_wineserver_handle_access(session,output,&granted);
            if(status){int ignored=0;wc_wineserver_event(session,4,0,&output,0,&ignored);write<uint64_t>(r[9],0);return status;}
            try {
                duplicateHandles.insert(output);
                if(auto source=threadHandles.find(uint32_t(r[2]));source!=threadHandles.end())
                    threadHandles.emplace(output,granted);
                if(selfThread)threadHandles.emplace(output,granted);
                if(selfProcess)processHandles.emplace(output,granted);
                if(auto source=processHandles.find(uint32_t(r[2]));source!=processHandles.end())
                    processHandles.emplace(output,granted);
            }catch(...){int ignored=0;wc_wineserver_event(session,4,0,&output,0,&ignored);duplicateHandles.erase(output);threadHandles.erase(output);processHandles.erase(output);throw;}
        }
        write<uint64_t>(r[9],output);return status;
    }
    if(name=="NtCreateEvent") {
        if(uint32_t(r[9])>1)return notSupported;
        if(r[8]) {
            if(!valid(r[8],48,false))return bad;
            if(read<uint32_t>(r[8])!=48)return invalid;
            if(read<uint64_t>(r[8]+8)||read<uint64_t>(r[8]+16)||read<uint64_t>(r[8]+32)||read<uint64_t>(r[8]+40)||
               (read<uint32_t>(r[8]+24)&~0xc0u))return notSupported;
        }
        if(!valid(r[10],8)||!argument(4,fifth))return bad;
        state=fifth&255;
        uint32_t status=wc_wineserver_event(session,0,uint32_t(r[2]),&handle,uint32_t(r[9])==0,&state);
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
        if(!status){threadHandles.erase(handle);processHandles.erase(handle);duplicateHandles.erase(handle);}return status;
    }
    return stopAt(name);
}
}
