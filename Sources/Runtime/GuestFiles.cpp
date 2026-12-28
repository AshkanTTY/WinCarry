#include "GuestNT.h"
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <algorithm>
#include <stdexcept>
#include <cerrno>

namespace wincarry {
namespace {
template<class T>T get(uint64_t at){T value;std::memcpy(&value,reinterpret_cast<void *>(at),sizeof(value));return value;}
template<class T>void put(uint64_t at,T value){std::memcpy(reinterpret_cast<void *>(at),&value,sizeof(value));}
constexpr uint32_t bad=0xc0000005,invalid=0xc000000d,ntUnsupported=0xc00000bb;
uint64_t filetime(time_t seconds){return 116444736000000000ULL+uint64_t(seconds)*10000000;}
uint32_t error(){switch(errno){case ENOENT:return 0xc0000034;case EACCES:case EPERM:case ELOOP:return 0xc0000022;case ENOTDIR:return 0xc0000103;default:return 0xc0000001;}}
}
GuestNT::~GuestNT(){for(const auto &[handle,file]:files)close(file.descriptor);if(root>=0)close(root);if(nlsRoot>=0)close(nlsRoot);}
void GuestNT::openRoot(const char *path){root=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);if(root<0)throw std::runtime_error("Cannot open private runtime directory");}
void GuestNT::openNls(const char *path){nlsRoot=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);if(nlsRoot<0)throw std::runtime_error("Cannot open NLS directory");}
uint32_t GuestNT::fileService(const std::string &name,const uint64_t *r){
    auto valid=[&](uint64_t at,uint64_t size,bool writing=true){return guestAccess(at,size,writing);};
    auto arg=[&](unsigned i,uint64_t &value){if(r[4]>UINT64_MAX-40-8*(i-4))return false;uint64_t at=r[4]+40+8*(i-4);if(!valid(at,8,false))return false;value=get<uint64_t>(at);return true;};
    auto io=[&](uint64_t at,uint32_t status,uint64_t bytes){put<uint64_t>(at,status);put<uint64_t>(at+8,bytes);};
    if(name=="NtOpenFile"||name=="NtCreateFile"||name=="NtQueryAttributesFile"||name=="NtQueryFullAttributesFile"){
        bool create=name=="NtCreateFile",query=name=="NtQueryAttributesFile"||name=="NtQueryFullAttributesFile",full=name=="NtQueryFullAttributesFile";
        uint64_t attributes=query?r[10]:r[8];
        if(root<0)return ntUnsupported;
        if(!valid(attributes,48,false))return bad;
        if(query){if(!valid(r[2],full?56:40))return bad;}
        else if(!valid(r[10],8)||!valid(r[9],16))return bad;
        if(get<uint32_t>(attributes)!=48||get<uint64_t>(attributes+8))return ntUnsupported;
        if((query||create)&&(get<uint64_t>(attributes+32)||get<uint64_t>(attributes+40)||
                   (get<uint32_t>(attributes+24)&~0x40u)))return ntUnsupported;
        uint64_t string=get<uint64_t>(attributes+16);
        if(!valid(string,16,false))return bad;
        uint16_t length=get<uint16_t>(string),maximum=get<uint16_t>(string+2);
        uint64_t pointer=get<uint64_t>(string+8);
        if(length>4096||length%2||length>maximum)return invalid;
        if(!valid(pointer,length,false))return bad;
        std::u16string path(length/2,u'\0');std::memcpy(path.data(),reinterpret_cast<void *>(pointer),length);
        std::string ascii;
        for(auto c:path){if(!c||c>127)return 0xc0000033;ascii.push_back(c>='A'&&c<='Z'?char(c+32):char(c));}
        if(ascii.starts_with("\\??\\"))ascii.erase(0,4);
        if(!ascii.starts_with("c:\\"))return 0xc0000033;
        ascii.erase(0,3);
        if(ascii.starts_with("windows\\system32\\"))ascii.erase(0,17);
        if(ascii.find_first_of("/\\:")!=std::string::npos||ascii=="."||ascii=="..")return 0xc0000033;
        // This fixture runtime is read-only. No access to host paths or writes.
        if(!query&&(uint32_t(r[2])&(2|4|16|256|0x10000u|0x40000u|0x80000u|0x40000000u|0x10000000u)))return 0xc0000022;
        uint64_t sharing=0,options=0;
        if(create) {
            uint64_t allocation=0,attributes=0,disposition=0,ea=0,eaLength=0;
            if(!arg(4,allocation)||!arg(5,attributes)||!arg(6,sharing)||!arg(7,disposition)||!arg(8,options)||!arg(9,ea)||!arg(10,eaLength))return bad;
            if(allocation&&!valid(allocation,8,false))return bad;
            if(uint32_t(disposition)>5)return invalid;
            if(uint32_t(disposition)!=1)return 0xc0000022; // Read-only runtime; never create/truncate.
            if((allocation&&get<uint64_t>(allocation))||ea||uint32_t(eaLength)||(uint32_t(attributes)&~0x80u))return ntUnsupported;
        } else if(!query&&(!arg(4,sharing)||!arg(5,options)))return bad;
        sharing=uint32_t(sharing);options=uint32_t(options);
        if(sharing&~7ULL)return invalid;
        if(options&~(1ULL|0x20ULL|0x40ULL))return ntUnsupported;
        int descriptor=ascii.empty()?dup(root):openat(root,ascii.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        if(descriptor<0) {
            uint32_t status=error();
#ifdef WINCARRY_HOST_SMOKE
            std::fprintf(stderr,"[WinCarry-PrivateFile] %s -> %08x\n",ascii.c_str(),status);
#endif
            return status;
        }
        if(fcntl(descriptor,F_SETFD,FD_CLOEXEC)){uint32_t status=error();close(descriptor);return status;}
        struct stat stat{};if(fstat(descriptor,&stat)){uint32_t status=error();close(descriptor);return status;}
        if(!S_ISREG(stat.st_mode)&&!S_ISDIR(stat.st_mode)){close(descriptor);return ntUnsupported;}
        if(query) {
            close(descriptor);
            uint8_t output[56]={};
            auto set=[&](size_t offset,auto value){std::memcpy(output+offset,&value,sizeof(value));};
            set(0,filetime(stat.st_birthtimespec.tv_sec));set(8,filetime(stat.st_atimespec.tv_sec));
            set(16,filetime(stat.st_mtimespec.tv_sec));set(24,filetime(stat.st_ctimespec.tv_sec));
            uint32_t flags=S_ISDIR(stat.st_mode)?0x10:0x20;
            if(full){set(32,uint64_t(stat.st_blocks)*512);set(40,uint64_t(stat.st_size));set(48,flags);}
            else set(32,flags);
            std::memcpy(reinterpret_cast<void *>(r[2]),output,full?56:40);return 0;
        }
        if((options&1)&&!S_ISDIR(stat.st_mode)){close(descriptor);return 0xc0000103;}
        if((options&0x40)&&S_ISDIR(stat.st_mode)){close(descriptor);return 0xc00000ba;}
        if(files.size()>=256){close(descriptor);return 0xc000011f;}
        uint32_t handle=nextFile++;
        try{files.emplace(handle,File{descriptor,std::move(path),ascii});}catch(...){close(descriptor);throw;}
        put<uint64_t>(r[10],handle);io(r[9],0,1);return 0;
    }
    if(r[10]>UINT32_MAX)return 0xc0000008;
    auto it=files.find(uint32_t(r[10]));if(it==files.end())return 0xc0000008;
    auto &file=it->second;
    if(name=="NtClose"){close(file.descriptor);files.erase(it);return 0;}
    if(name=="NtReadFile"){
        uint64_t statusPointer,buffer,length,offset,key;
        if(r[2]||r[8]||r[9])return ntUnsupported;
        if(!arg(4,statusPointer)||!arg(5,buffer)||!arg(6,length)||!arg(7,offset)||!arg(8,key))return bad;
        length=uint32_t(length);
        if(key)return ntUnsupported;
        if(!valid(statusPointer,16)||length>16*1024*1024||(length&&!valid(buffer,length)))return bad;
        if(offset&&!valid(offset,8,false))return bad;
        int64_t position=offset?get<int64_t>(offset):-2;
        if(position<0&&position!=-2)return invalid;
        ssize_t count;
        do{count=position==-2?read(file.descriptor,reinterpret_cast<void *>(buffer),length):pread(file.descriptor,reinterpret_cast<void *>(buffer),length,position);}while(count<0&&errno==EINTR);
        uint32_t status=count<0?error():(count==0&&length?0xc0000011:0);
        io(statusPointer,status,count<0?0:uint64_t(count));return status;
    }
    if(name=="NtFsControlFile") {
        uint64_t statusPointer,code;
        if(r[2]||r[8]||r[9])return ntUnsupported;
        if(!arg(4,statusPointer)||!arg(5,code)||!valid(statusPointer,16))return bad;
        if(uint32_t(code)!=0x9009c)return stopAt("NtFsControlFile(code="+std::to_string(uint32_t(code))+")");
        // This filesystem has no persistent Windows object IDs. Wine checks
        // this optional request and can continue using its filename identity.
        io(statusPointer,ntUnsupported,0);return ntUnsupported;
    }
    if(name=="NtQueryInformationFile"||name=="NtQueryVolumeInformationFile"){
        uint64_t infoClass;if(!arg(4,infoClass))return bad;infoClass=uint32_t(infoClass);
        if(!valid(r[2],16))return bad;
        struct stat stat{};if(fstat(file.descriptor,&stat))return error();
        uint8_t data[4096]={};uint64_t size=0;
        if(name=="NtQueryVolumeInformationFile")switch(infoClass){
            case 4:{size=8;uint32_t type=8,characteristics=2;std::memcpy(data,&type,4);std::memcpy(data+4,&characteristics,4);break;}
            case 3:{struct statvfs fs{};if(fstatvfs(file.descriptor,&fs))return error();size=24;uint64_t total=fs.f_blocks,available=fs.f_bavail;uint32_t sectors=uint32_t(fs.f_frsize/512),sectorSize=512;std::memcpy(data,&total,8);std::memcpy(data+8,&available,8);std::memcpy(data+16,&sectors,4);std::memcpy(data+20,&sectorSize,4);break;}
            case 5:{const char16_t label[]=u"WinCarry";size=12+sizeof(label)-2;uint32_t attributes=0x80006,maximum=255,length=sizeof(label)-2;std::memcpy(data,&attributes,4);std::memcpy(data+4,&maximum,4);std::memcpy(data+8,&length,4);std::memcpy(data+12,label,length);break;}
            default:return ntUnsupported;
        }else switch(infoClass){
            case 4:{size=40;uint64_t times[]={filetime(stat.st_birthtimespec.tv_sec),filetime(stat.st_atimespec.tv_sec),filetime(stat.st_mtimespec.tv_sec),filetime(stat.st_ctimespec.tv_sec)};std::memcpy(data,times,32);uint32_t attributes=S_ISDIR(stat.st_mode)?16:1;std::memcpy(data+32,&attributes,4);break;}
            case 5:{size=24;uint64_t allocation=uint64_t(stat.st_blocks)*512,end=uint64_t(stat.st_size);std::memcpy(data,&allocation,8);std::memcpy(data+8,&end,8);uint32_t links=uint32_t(stat.st_nlink);std::memcpy(data+16,&links,4);data[21]=S_ISDIR(stat.st_mode);break;}
            case 6:{size=8;uint64_t inode=stat.st_ino;std::memcpy(data,&inode,8);break;}
            case 14:{size=8;off_t position=lseek(file.descriptor,0,SEEK_CUR);if(position<0)return error();std::memcpy(data,&position,8);break;}
            default:return ntUnsupported;
        }
        if(r[9]<size)return 0xc0000004;
        if(!valid(r[8],size))return bad;
        std::memcpy(reinterpret_cast<void *>(r[8]),data,size);io(r[2],0,size);return 0;
    }
    return ntUnsupported;
}
uint32_t GuestNT::sectionService(const std::string &name,const uint64_t *r) {
    constexpr uint32_t invalidHandle=0xc0000008,lengthMismatch=0xc0000004;
    auto valid=[&](uint64_t at,uint64_t size,bool writing=true){return guestAccess(at,size,writing);};
    auto arg=[&](unsigned i,uint64_t &value){
        if(r[4]>UINT64_MAX-40-8*(i-4))return false;
        uint64_t at=r[4]+40+8*(i-4);if(!valid(at,8,false))return false;value=get<uint64_t>(at);return true;
    };
    if(name=="NtAreMappedFilesTheSame") {
        auto identity=[&](uint64_t address,uint64_t &device,uint64_t &inode){
            for(const auto &[base,view]:imageViews)if(address>=base&&address-base<view.size){device=view.section->device;inode=view.section->inode;return true;}
            for(const auto &[base,image]:registeredImages)if(address>=base&&address-base<image.size){device=image.device;inode=image.inode;return true;}
            return false;
        };
        uint64_t firstDevice,firstInode,secondDevice,secondInode;
        if(!identity(r[10],firstDevice,firstInode)||!identity(r[2],secondDevice,secondInode))return 0xc0000141;
        return firstDevice==secondDevice&&firstInode==secondInode?0:0xc00000d4;
    }
    if(name=="NtUnmapViewOfSection") {
        if(r[10]!=UINT64_MAX)return ntUnsupported;
        auto data=nlsViews.upper_bound(r[2]);
        if(data!=nlsViews.begin()) {
            --data;if(r[2]-data->first<data->second) {
                uint64_t base=data->first,size=0;uint32_t status=memory.release(base,size,0x8000);
                if(!status){nlsBytes-=data->second;nlsViews.erase(data);}return status;
            }
        }
        auto view=imageViews.upper_bound(r[2]);
        if(view==imageViews.begin())return 0xc0000019;
        --view;if(r[2]-view->first>=view->second.size)return 0xc0000019;
        uint64_t base=view->first,size=0;queueCodeChange(base,view->second.size);
        uint32_t status=memory.release(base,size,0x8000);
        if(!status)imageViews.erase(view);return status;
    }
    if(name=="NtCreateSection") {
        if(!valid(r[10],8))return bad;
        if(r[8])return ntUnsupported; // No named/shared/native sections yet.
        if(r[9]&&(!valid(r[9],8,false)||get<uint64_t>(r[9])))return ntUnsupported;
        uint64_t protection,attributes,file;
        if(!arg(4,protection)||!arg(5,attributes)||!arg(6,file))return bad;
        if(uint32_t(attributes)!=0x1000000||uint32_t(protection)!=0x20)return ntUnsupported;
        if(file>UINT32_MAX)return invalidHandle;
        auto source=files.find(uint32_t(file));if(source==files.end())return invalidHandle;
        struct stat stat{};
        if(fstat(source->second.descriptor,&stat)||!S_ISREG(stat.st_mode))return invalid;
        if(stat.st_size<64||stat.st_size>64*1024*1024)return 0xc000007b;
        if(sections.size()>=24)return 0xc000009a;
        std::vector<uint8_t> bytes(size_t(stat.st_size));size_t done=0;
        while(done<bytes.size()) {
            ssize_t count=pread(source->second.descriptor,bytes.data()+done,bytes.size()-done,off_t(done));
            if(count<0&&errno==EINTR)continue;
            if(count<=0)return 0xc000007b;done+=size_t(count);
        }
        std::shared_ptr<ImageSection> section;
        try {
            auto image=PEImage::parse(bytes);
            if(image.machine()!=0x8664)return 0xc000007b;
            if(image.size()>64*1024*1024-*sectionBytes)return 0xc000009a;
            section=std::make_shared<ImageSection>(std::move(image),uint32_t(r[2]),uint64_t(stat.st_dev),uint64_t(stat.st_ino),sectionBytes);
            section->graphics=source->second.basename=="win32u.dll";
            section->vulkan=source->second.basename=="winevulkan.dll";
        } catch(const std::runtime_error &){return 0xc000007b;}
        uint32_t handle=nextSection;
        sections.emplace(handle,section);++nextSection;
        put<uint64_t>(r[10],handle);return 0;
    }
    if(r[10]>UINT32_MAX)return invalidHandle;
    auto item=sections.find(uint32_t(r[10]));if(item==sections.end())return invalidHandle;
    auto section=item->second;
    if(name=="NtClose"){sections.erase(item);return 0;}
    if(name=="NtQuerySection") {
        if(!(section->access&1))return 0xc0000022;
        uint64_t returned;if(!arg(4,returned))return bad;
        if(returned&&!valid(returned,8))return bad;
        uint32_t infoClass=uint32_t(r[2]);
        uint8_t basic[24]={};auto image=section->image.imageInformation(section->image.preferredBase());
        const uint8_t *data;uint64_t length;
        if(infoClass==1){data=image.data();length=image.size();}
        else if(infoClass==0){uint32_t flags=0x1000000;uint64_t size=section->image.size();
            std::memcpy(basic+8,&flags,4);std::memcpy(basic+16,&size,8);data=basic;length=sizeof(basic);}
        else return stopAt("NtQuerySection(class="+std::to_string(infoClass)+")");
        if(r[9]<length){if(returned)put<uint64_t>(returned,length);return lengthMismatch;}
        if(!valid(r[8],length))return bad;
        std::memcpy(reinterpret_cast<void *>(r[8]),data,length);if(returned)put<uint64_t>(returned,length);return 0;
    }
    if(name=="NtMapViewOfSection") {
        if(r[2]!=UINT64_MAX)return ntUnsupported;
        if((section->access&12)!=12)return 0xc0000022;
        if(!valid(r[8],8))return bad;
        uint64_t commit,offset,sizePointer,inherit,type,protection;
        if(!arg(4,commit)||!arg(5,offset)||!arg(6,sizePointer)||!arg(7,inherit)||!arg(8,type)||!arg(9,protection))return bad;
        if(!valid(sizePointer,8))return bad;
        if(offset&&!valid(offset,8,false))return bad;
        if(r[9]||commit||uint32_t(type)||(offset&&get<uint64_t>(offset))||uint32_t(inherit)!=1||uint32_t(protection)!=0x20)return ntUnsupported;
        if(get<uint64_t>(r[8]))return 0xc0000018; // Never overwrite a host mapping.
        uint64_t requested=get<uint64_t>(sizePointer);
        if(requested&&requested<section->image.size())return ntUnsupported;
        if(imageViews.size()>=24)return 0xc000009a;
        uint64_t base=0,size=section->image.size();
        uint32_t status=memory.allocate(base,size,0x3000,0x80);if(status)return status;
        try {
            auto logical=section->image.pageProtections(4096);logical.resize(size/4096,1);
            imageViews.emplace(base,ImageView{section,size,std::move(logical)});
        }
        catch(...){uint64_t releaseSize=0;memory.release(base,releaseSize,0x8000);throw;}
        // Copy the validated raw image layout. Wine performs relocations and
        // import binding itself after NtMapViewOfSection returns.
        std::memcpy(reinterpret_cast<void *>(base),section->image.bytes().data(),section->image.size());
        // This private fixture root reserves win32u.dll for the Wine syscall DLL.
        // Patch before making image pages read-only, retaining ordinary Wine
        // relocation/import/DllMain initialization for the rest of the image.
        if(section->graphics)bind(section->image,base,false);
        auto rights=section->image.pageProtections(GuestMemory::page);
        for(size_t first=0;first<rights.size();) {
            size_t last=first+1;while(last<rights.size()&&rights[last]==rights[first])++last;
            uint64_t at=base+first*GuestMemory::page,bytes=(last-first)*GuestMemory::page;uint32_t previous=0;
            status=memory.protect(at,bytes,rights[first],previous);
            if(status){uint64_t released=0;memory.release(base,released,0x8000);imageViews.erase(base);return status;}
            first=last;
        }
#ifdef WINCARRY_HOST_SMOKE
        std::fprintf(stderr,"[WinCarry-ImageView] base=%llx size=%llx preferred=%llx\n",(unsigned long long)base,(unsigned long long)size,(unsigned long long)section->image.preferredBase());
#endif
        queueCodeChange(base,size);
        put<uint64_t>(r[8],base);put<uint64_t>(sizePointer,size);
        return base==section->image.preferredBase()?0:0x40000003;
    }
    return ntUnsupported;
}

uint32_t GuestNT::nlsService(const std::string &name,const uint64_t *r) {
    // Explicit initial guest configuration; language selection is future work.
    constexpr uint32_t lcid=0x409;
    auto valid=[&](uint64_t at,uint64_t size,bool writing=true){return guestAccess(at,size,writing);};
    if(name=="NtQueryDefaultLocale") {if(!valid(r[2],4))return bad;put<uint32_t>(r[2],lcid);return 0;}
    if(name=="NtQueryDefaultUILanguage"||name=="NtQueryInstallUILanguage") {
        if(!valid(r[10],2))return bad;put<uint16_t>(r[10],uint16_t(lcid));return 0;
    }
    uint64_t output=r[10],sizePointer=r[8];const char *filename="locale.nls";
    if(name=="NtInitializeNlsFiles") {
        if(!valid(r[2],4))return bad;
    } else {
        if(r[8])return ntUnsupported;
        if(r[4]>UINT64_MAX-40||!valid(r[4]+40,8,false))return bad;
        sizePointer=get<uint64_t>(r[4]+40);output=r[9];
        if(uint32_t(r[10])==9&&uint32_t(r[2])==0)filename="sortdefault.nls";
        else if(uint32_t(r[10])==11&&uint32_t(r[2])==20127)filename="c_20127.nls";
        else if(uint32_t(r[10])==12&&uint32_t(r[2])==1)filename="normnfc.nls";
        else if(uint32_t(r[10])==12&&uint32_t(r[2])==2)filename="normnfd.nls";
        else if(uint32_t(r[10])==12&&uint32_t(r[2])==5)filename="normnfkc.nls";
        else if(uint32_t(r[10])==12&&uint32_t(r[2])==6)filename="normnfkd.nls";
        else if(uint32_t(r[10])==12&&uint32_t(r[2])==13)filename="normidna.nls";
        else if(uint32_t(r[10])==10&&uint32_t(r[2])==0)filename="l_intl.nls";
        else if(uint32_t(r[10])==11&&uint32_t(r[2])==1252)filename="c_1252.nls";
        else if(uint32_t(r[10])==11&&uint32_t(r[2])==437)filename="c_437.nls";
        else return stopAt("NtGetNlsSectionPtr(type="+std::to_string(uint32_t(r[10]))+",id="+std::to_string(uint32_t(r[2]))+")");
    }
    if(!valid(output,8)||!valid(sizePointer,8))return bad;
    if(nlsRoot<0)return ntUnsupported;
    if(nlsViews.size()>=32)return 0xc000009a;
    int descriptor=openat(nlsRoot,filename,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if(descriptor<0)return error();
    struct stat stat{};
    if(fstat(descriptor,&stat)||!S_ISREG(stat.st_mode)||stat.st_size<2||stat.st_size>16*1024*1024||uint64_t(stat.st_size)>16*1024*1024-nlsBytes){close(descriptor);return invalid;}
    uint64_t base=0,size=uint64_t(stat.st_size);
    uint32_t status;
    try{status=memory.allocate(base,size,0x3000,4);}catch(...){close(descriptor);throw;}
    if(status){close(descriptor);return status;}
    size_t done=0;
    while(done<size_t(stat.st_size)) {
        ssize_t count=pread(descriptor,reinterpret_cast<uint8_t *>(base)+done,size_t(stat.st_size)-done,off_t(done));
        if(count<0&&errno==EINTR)continue;
        if(count<=0){close(descriptor);uint64_t released=0;memory.release(base,released,0x8000);return 0xc0000001;}
        done+=size_t(count);
    }
    close(descriptor);uint32_t old=0;
    status=memory.protect(base,size,2,old);
    if(status){uint64_t released=0;memory.release(base,released,0x8000);return status;}
    try{nlsViews.emplace(base,size);}catch(...){uint64_t released=0;memory.release(base,released,0x8000);throw;}
    memory.setInitialProtection(base,2);nlsBytes+=size;
    put<uint64_t>(output,base);put<uint64_t>(sizePointer,uint64_t(stat.st_size));
    if(name=="NtInitializeNlsFiles")put<uint32_t>(r[2],lcid);return 0;
}

bool GuestNT::guestAccess(uint64_t address,uint64_t size,bool writing) const {
    if(!memory.access(address,size,writing))return false;
    for(const auto &[base,view]:imageViews)if(address>=base&&address-base<view.size) {
        if(size>view.size-(address-base))return false;
        size_t first=(address-base)/4096,last=(address-base+size-1)/4096;
        for(size_t i=first;i<=last;++i) {
            uint32_t protection=view.protections[i];
            if(protection==1||!protection||(writing&&protection!=4&&protection!=8&&protection!=0x40&&protection!=0x80))return false;
        }
        break;
    }
    return true;
}

bool GuestNT::imageQuery(uint64_t address,uint64_t &base,uint64_t &size,uint32_t &protection) const {
    for(const auto &[imageBase,view]:imageViews)if(address>=imageBase&&address-imageBase<view.size) {
        size_t index=(address-imageBase)/4096,first=index,last=index+1;
        protection=view.protections[index];
        while(first&&view.protections[first-1]==protection)--first;
        while(last<view.protections.size()&&view.protections[last]==protection)++last;
        base=imageBase+first*4096;size=(last-first)*4096;return true;
    }
    return false;
}

uint32_t GuestNT::imageHostProtection(const std::vector<uint32_t> &rights,size_t hostPage) {
    bool read=false,write=false,execute=false;
    for(size_t i=hostPage*4;i<std::min(rights.size(),(hostPage+1)*4);++i) {
        uint32_t value=rights[i];read|=value!=0&&value!=1;
        write|=value==4||value==8||value==0x40||value==0x80;
        execute|=value==0x10||value==0x20||value==0x40||value==0x80;
    }
    return execute?(write?0x80:0x20):(write?8:(read?2:1));
}

uint32_t GuestNT::protectImage(uint64_t &address,uint64_t &size,uint32_t protection,uint32_t &previous) {
    if(protection!=1&&protection!=2&&protection!=4&&protection!=8&&protection!=0x10&&protection!=0x20&&protection!=0x40&&protection!=0x80)return ntUnsupported;
    if(!size||address>UINT64_MAX-size||address+size>UINT64_MAX-4095)return invalid;
    uint64_t at=address&~uint64_t(4095),end=(address+size+4095)&~uint64_t(4095);
    for(auto &[base,view]:imageViews)if(at>=base&&at-base<view.size) {
        if(end-base>view.size)return invalid;
        auto updated=view.protections;
        size_t first=(at-base)/4096,last=(end-base)/4096;
        previous=updated[first];std::fill(updated.begin()+first,updated.begin()+last,protection);
        size_t firstHost=first/4,lastHost=(last+3)/4;
        for(size_t page=firstHost;page<lastHost;++page) {
            uint64_t hostAt=base+page*GuestMemory::page,hostSize=GuestMemory::page;uint32_t old=0;
            uint32_t status=memory.protect(hostAt,hostSize,imageHostProtection(updated,page),old);
            if(status) {
                for(size_t rollback=firstHost;rollback<page;++rollback) {
                    hostAt=base+rollback*GuestMemory::page;hostSize=GuestMemory::page;
                    if(memory.protect(hostAt,hostSize,imageHostProtection(view.protections,rollback),old))throw std::runtime_error("Image protection rollback failed");
                }
                return status;
            }
        }
        view.protections=std::move(updated);address=at;size=end-at;return 0;
    }
    return invalid;
}

}
