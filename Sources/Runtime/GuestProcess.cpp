#include "GuestProcess.h"
#include "GuestNT.h"
#include "FEXProbe.h"
#include "MetalRaster.h"
#include <TargetConditionals.h>
#include <filesystem>
#include <map>
#include <memory>
#include <cstring>
#include <cstdio>
#include <algorithm>
#include <stdexcept>
#include <sys/stat.h>

namespace wincarry {
namespace {
template<class T> void store(uint64_t address,T value) {std::memcpy(reinterpret_cast<void *>(address),&value,sizeof(value));}
template<class T> T load(uint64_t address) {T value;std::memcpy(&value,reinterpret_cast<void *>(address),sizeof(value));return value;}
struct Code {
    std::vector<uint8_t> bytes;
    void emit(std::initializer_list<uint8_t> data){bytes.insert(bytes.end(),data);}
    void u64(uint64_t value){for(unsigned i=0;i<8;++i)bytes.push_back(uint8_t(value>>(i*8)));}
    void u32(uint32_t value){for(unsigned i=0;i<4;++i)bytes.push_back(uint8_t(value>>(i*8)));}
    void call(uint64_t fn,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0){
        emit({0x48,0xb9});u64(a);emit({0x48,0xba});u64(b);emit({0x49,0xb8});u64(c);emit({0x49,0xb9});u64(d);
        emit({0x48,0xb8});u64(fn);emit({0xff,0xd0});
    }
    size_t branch(){emit({0x85,0xc0,0x0f,0x84});size_t at=bytes.size();u32(0);return at;}
    size_t jump(){emit({0xe9});size_t at=bytes.size();u32(0);return at;}
    void patch(size_t at,size_t target){int64_t delta=int64_t(target)-int64_t(at+4);if(delta<INT32_MIN||delta>INT32_MAX)throw std::runtime_error("Startup branch overflow");int32_t value=int32_t(delta);std::memcpy(bytes.data()+at,&value,4);}
};
struct Module {
    PEImage image;
    uint64_t base;
    bool active=true,ready=false;
    PEImage::TLS tls;
    Module(PEImage image,uint64_t base):image(std::move(image)),base(base){}
};
class Process {
public:
    GuestMemory memory;
    std::unique_ptr<WCWineSession,decltype(&wc_wineserver_close)> session;
    GuestNT nt;
    std::filesystem::path directory;
    std::map<std::string,std::unique_ptr<Module>> modules;
    std::vector<Module *> order;
    uint64_t stack=0,teb=0,peb=0,params=0,tlsArray=0,stop=0;
    Process(const char *path,const char *nls,const char *storage,const char *executable):session(wc_wineserver_open(nls,storage),wc_wineserver_close),nt(memory,session.get()),directory(std::filesystem::canonical(path)){
        if(!session)throw std::runtime_error("Wine server session did not initialize");
        nt.openRoot(directory.c_str());nt.openNls(nls);
        stack=allocate(1024*1024);teb=allocate(65536);peb=allocate(65536);params=allocate(65536);tlsArray=allocate(65536);stop=allocate(16384);
        store<uint8_t>(stop,0xf4);
        store<uint64_t>(teb,UINT64_MAX);store<uint64_t>(teb+8,stack+1024*1024);store<uint64_t>(teb+16,stack);
        uint32_t pid=0,tid=0;wc_wineserver_identity(session.get(),&pid,&tid);
        store<uint64_t>(teb+0x30,teb);store<uint64_t>(teb+0x40,pid);store<uint64_t>(teb+0x48,tid);
        store<uint64_t>(teb+0x58,tlsArray);store<uint64_t>(teb+0x60,peb);
        store<uint64_t>(teb+0x2c8,teb+0x290);
        store<uint64_t>(teb+0x298,teb+0x298);store<uint64_t>(teb+0x2a0,teb+0x298);
        store<uint16_t>(teb+0x125a,522);store<uint64_t>(teb+0x1260,teb+0x1268);
        store<uint64_t>(teb+0x1680,teb+0x1680);store<uint64_t>(teb+0x1688,teb+0x1680);
        store<uint64_t>(peb+0x20,params);store<uint32_t>(peb+0xb8,1);store<uint32_t>(peb+0x118,10);store<uint32_t>(peb+0x124,2);
        store<uint32_t>(params,65536);store<uint32_t>(params+8,1);
        uint64_t at=params+0x1000;
        auto string=[&](uint64_t field,const std::u16string &value){
            if(value.size()>1024)throw std::runtime_error("Process parameter string too long");
            store<uint16_t>(field,uint16_t(value.size()*2));store<uint16_t>(field+2,uint16_t(value.size()*2+2));store<uint64_t>(field+8,at);
            std::memcpy(reinterpret_cast<void *>(at),value.data(),value.size()*2);at+=value.size()*2+2;
        };
        string(params+0x38,u"C:\\");string(params+0x50,u"C:\\windows\\system32");
        std::string filename=key(executable);std::u16string imagePath=u"C:\\";
        for(char c:filename)imagePath.push_back(char16_t(c));
        string(params+0x60,imagePath);string(params+0x70,imagePath);
        auto schemaPath=directory/"apisetschema.dll";
        if(std::filesystem::exists(schemaPath)) {
            schemaPath=std::filesystem::canonical(schemaPath);
            if(schemaPath.parent_path()!=directory)throw std::runtime_error("API-set schema escaped runtime directory");
            auto schema=PEImage::read(schemaPath.c_str()).apiSetSchema();
            uint64_t schemaBase=allocate(schema.size()),schemaSize=schema.size();
            std::memcpy(reinterpret_cast<void *>(schemaBase),schema.data(),schema.size());
            uint32_t previous=0;
            if(memory.protect(schemaBase,schemaSize,2,previous))throw std::runtime_error("Cannot protect API-set namespace");
            memory.setInitialProtection(schemaBase,2);store<uint64_t>(peb+0x68,schemaBase);
            nt.apiSetData=schemaBase;nt.apiSetBytes=schemaSize;
        }
        store<uint64_t>(params+0x80,at); // Empty, double-NUL environment in zeroed allocation.
        store<uint32_t>(params+4,uint32_t(at-params+4));
        nt.teb=teb;nt.peb=peb;nt.pid=pid;nt.tid=tid;nt.stop=stop;
    }
    uint64_t allocate(uint64_t size){uint64_t at=0;if(memory.allocate(at,size,0x3000,4))throw std::runtime_error("Guest allocation failed");return at;}
    static std::string key(std::string name){
        if(name.empty()||name.size()>128||name=="."||name=="..")throw std::runtime_error("Invalid module name");
        for(char &c:name){if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))throw std::runtime_error("Invalid module name");if(c>='A'&&c<='Z')c=char(c+32);}
        return name;
    }
    Module &module(const std::string &filename,bool executable=false,bool wineOwned=false){
        std::string name=key(filename);
        if(auto it=modules.find(name);it!=modules.end()){if(it->second->active)throw std::runtime_error("Cyclic DLL imports are not supported yet");return *it->second;}
        if(modules.size()>=24)throw std::runtime_error("Module limit exceeded");
        auto path=std::filesystem::canonical(directory/name);
        if(path.parent_path()!=directory)throw std::runtime_error("Module escaped runtime directory");
        auto image=PEImage::read(path.c_str());
        if(image.machine()!=0x8664||image.isDLL()==executable)throw std::runtime_error("Incorrect module machine or image type");
        if(executable&&!image.entryPoint())throw std::runtime_error("Executable has no entry point");
        uint64_t base=allocate(image.size());
        struct stat identity{};if(stat(path.c_str(),&identity))throw std::runtime_error("Cannot identify PE image");
        nt.registerImage(base,image.size(),uint64_t(identity.st_dev),uint64_t(identity.st_ino),image.pageProtections(4096));
#ifdef WINCARRY_HOST_SMOKE
        std::fprintf(stderr,"[WinCarry-Module] %s base=%llx preferred=%llx\n",name.c_str(),(unsigned long long)base,(unsigned long long)image.preferredBase());
#endif
        auto pointer=std::make_unique<Module>(std::move(image),base);auto &item=*pointer;modules.emplace(name,std::move(pointer));
        if(!wineOwned)item.image.prepare(base,[&](const std::string &library,const std::string &symbol,uint16_t ordinal){
            if(ordinal)throw std::runtime_error("Ordinal imports are not supported yet");
            auto &dependency=module(library);
            if(key(library)=="ntdll.dll"&&symbol=="__wine_unix_call_dispatcher")
                return dependency.base+dependency.image.exportedWritableData(symbol,8);
            return dependency.base+dependency.image.exportedFunction(symbol);
        });
        std::memcpy(reinterpret_cast<void *>(base),item.image.bytes().data(),item.image.size());
        if(name=="ntdll.dll") {
            nt.sharedData=allocate(GuestMemory::page);
            // Wine's non-exported shared-data pointer is the unique aligned
            // 0x7ffe0000 pointer in writable non-code data for this pinned DLL.
            // Do not map over the native application's reserved PAGEZERO range.
            store<uint64_t>(base+item.image.uniqueWritablePointer(0x7ffe0000),nt.sharedData);
            store<uint32_t>(nt.sharedData+4,1u<<24);
            store<uint16_t>(nt.sharedData+0x2c,0x8664);store<uint16_t>(nt.sharedData+0x2e,0x8664);
            std::u16string systemRoot=u"C:\\windows";std::memcpy(reinterpret_cast<void *>(nt.sharedData+0x30),systemRoot.data(),systemRoot.size()*2);
            store<uint32_t>(nt.sharedData+0x260,19045);store<uint32_t>(nt.sharedData+0x264,1);
            store<uint8_t>(nt.sharedData+0x268,1);store<uint16_t>(nt.sharedData+0x26a,9);store<uint32_t>(nt.sharedData+0x26c,10);
            for(unsigned feature:{2u,3u,6u,8u,9u,10u})store<uint8_t>(nt.sharedData+0x274+feature,1);
            store<uint32_t>(nt.sharedData+0x2e8,128*1024*1024/16384);store<uint64_t>(nt.sharedData+0x300,1000000000);
            uint64_t at=nt.sharedData,size=GuestMemory::page;uint32_t previous=0;
            if(memory.protect(at,size,2,previous))throw std::runtime_error("Cannot protect Wine shared metadata");
            memory.setInitialProtection(nt.sharedData,2);nt.refreshSharedData();nt.bind(item.image,base);
        }
        if(!wineOwned)item.tls=item.image.tls(base);
        if(item.image.hasTLS()&&!wineOwned) {
            size_t index=0;for(const auto &other:order)if(other->image.hasTLS())++index;
            uint64_t data=allocate(std::max<uint64_t>(1,item.tls.data.size()+item.tls.zeroFill));
            if(!item.tls.data.empty())std::memcpy(reinterpret_cast<void *>(data),item.tls.data.data(),item.tls.data.size());
            store<uint32_t>(base+item.tls.indexRVA,uint32_t(index));store<uint64_t>(tlsArray+index*8,data);
        }
        item.active=false;item.ready=true;order.push_back(&item);return item;
    }
    int execute(uint64_t entry,uint32_t expected,const uint64_t *args=nullptr,uint64_t initialStack=0){
        uint64_t rsp=initialStack?initialStack:((stack+1024*1024-128)&~uint64_t(15))-8;
        store<uint64_t>(rsp,stop);uint64_t escape=rsp-64;store<uint64_t>(escape,stop);
        std::vector<WCGuestRange> ranges;
        ranges.push_back({stop,16384});if(nt.unixGateway)ranges.push_back({nt.unixGateway,GuestMemory::page});for(auto *m:order)ranges.push_back({m->base,m->image.size()});
        WCGuestEntry start{entry,rsp,teb,{0,0,0,0},expected,0,GuestNT::access,GuestNT::executable,GuestNT::codeChange};
        if(args)std::copy_n(args,4,start.arguments);
        return wc_fex_execute_environment(&start,ranges.data(),ranges.size(),GuestNT::invoke,&nt);
    }
    int initializeAndRun(Module &main,bool expectFailure){
        store<uint64_t>(peb+0x10,main.base);
        uint64_t codeBase=allocate(65536),resultAddress=allocate(16384);
        Code code;code.emit({0x48,0x83,0xec,0x28});
        std::vector<Module *> attached;std::vector<size_t> failures;
        auto callbacks=[&](Module &m,unsigned reason){for(auto cb:m.tls.callbacks)code.call(m.base+cb,m.base,reason);};
        auto detach=[&](size_t count){while(count){auto &m=*attached[--count];callbacks(m,0);if(m.image.entryPoint())code.call(m.base+m.image.entryPoint(),m.base,0);}};
        for(auto *m:order){
            if(m==&main||m==modules.at("ntdll.dll").get())continue;
            callbacks(*m,1);if(m->image.entryPoint()){code.call(m->base+m->image.entryPoint(),m->base,1);failures.push_back(code.branch());}else failures.push_back(SIZE_MAX);
            attached.push_back(m);
        }
        callbacks(main,1);code.call(main.base+main.image.entryPoint());code.emit({0x41,0x89,0xc4});
        detach(attached.size());code.emit({0x44,0x89,0xe0});size_t success=code.jump();
        std::vector<size_t> exits;
        for(size_t i=0;i<attached.size();++i){if(failures[i]==SIZE_MAX)continue;code.patch(failures[i],code.bytes.size());detach(i+1);code.emit({0xb8});code.u32(0xc0000142);exits.push_back(code.jump());}
        size_t ending=code.bytes.size();code.patch(success,ending);for(auto at:exits)code.patch(at,ending);
        code.emit({0x48,0xba});code.u64(resultAddress);code.emit({0x89,0x02,0x48,0x83,0xc4,0x28,0xf4});
        if(code.bytes.size()>65536)throw std::runtime_error("DLL startup sequence too large");
        std::memcpy(reinterpret_cast<void *>(codeBase),code.bytes.data(),code.bytes.size());
        // Bootstrap belongs to the guest address registry, and is translated by FEX.
        std::vector<WCGuestRange> ranges{{codeBase,65536},{stop,16384}};if(nt.unixGateway)ranges.push_back({nt.unixGateway,GuestMemory::page});for(auto *m:order)ranges.push_back({m->base,m->image.size()});
        uint64_t rsp=((stack+1024*1024-128)&~uint64_t(15))-8,escape=rsp-64;
        store<uint64_t>(escape,stop);
        uint32_t expected=expectFailure?0xc0000142:42;
        WCGuestEntry start{codeBase,rsp,teb,{0,0,0,0},expected,0,GuestNT::access,GuestNT::executable,GuestNT::codeChange};
        int result=wc_fex_execute_environment(&start,ranges.data(),ranges.size(),GuestNT::invoke,&nt);
        if(result!=42||load<uint32_t>(resultAddress)!=expected)return result==42?-20:result;
        for(auto *m:attached){
            uint32_t check=0;for(const auto &symbol:m->image.exports())if(symbol.name=="WcDetached")check=symbol.rva;
            if(check&&execute(m->base+check,42)!=42)throw std::runtime_error("DLL detach verification failed");
        }
        return 42;
    }
};
}
}

static int startupProbe(const char *directory,const char *executable,const char *nls,const char *storage,int wineLoader,char *message,size_t capacity,
                        uint8_t *frame=nullptr,size_t frameCapacity=0,uint32_t *width=nullptr,uint32_t *height=nullptr,bool graphics=false,
                        bool windowTest=false,WCWindowFrameSink sink=nullptr,void *sinkContext=nullptr,WCInputChannel *input=nullptr,WCInteractiveStats *stats=nullptr){
    if(width)*width=0;if(height)*height=0;
    if(stats)*stats={};
#if (TARGET_OS_IOS && !TARGET_OS_SIMULATOR) || defined(WINCARRY_HOST_SMOKE)
    try {
        bool normalStartup=wineLoader==1;
#ifdef WINCARRY_HOST_SMOKE
        normalStartup=normalStartup||(wineLoader>=3&&wineLoader<=5);
        if(wineLoader<0||wineLoader>5)throw std::runtime_error("Invalid startup probe mode");
#else
        if(wineLoader<0||wineLoader>2)throw std::runtime_error("Invalid startup probe mode");
#endif
        if(stats&&(!input||!wc_metal_available()))throw std::runtime_error("Interactive Metal/input backend unavailable");
        if(input)wc_input_retain(input);
        std::unique_ptr<WCInputChannel,decltype(&wc_input_release)> inputGuard(input,wc_input_release);
        wincarry::Process process(directory,nls,storage,executable);
        process.nt.frameSink=sink;process.nt.frameSinkContext=sinkContext;
        process.nt.inputChannel=input;process.nt.requireGPU=stats!=nullptr;
        process.module("ntdll.dll");
        auto &main=process.module(executable,true,normalStartup);
        wincarry::store<uint64_t>(process.peb+0x10,main.base);
        process.nt.mainImageInformation=main.image.imageInformation(main.base);
        process.nt.hasMainImageInformation=true;
        int result;
        if(normalStartup){
            // Wine allocates its own thread TLS block during normal loader init.
            wincarry::store<uint64_t>(process.teb+0x58,0);
            auto &dll=process.module("ntdll.dll");
            uint64_t context=process.stack+1024*1024-4096;
            wincarry::store<uint32_t>(context+0x30,0x100003);
            wincarry::store<uint16_t>(context+0x38,0x33);wincarry::store<uint16_t>(context+0x42,0x2b);
            wincarry::store<uint32_t>(context+0x44,0x202);
            uint64_t rsp=((process.stack+1024*1024-128)&~uint64_t(15))-8;
            wincarry::store<uint64_t>(rsp,process.stop);
            wincarry::store<uint64_t>(context+0x80,main.base+main.image.entryPoint());
            wincarry::store<uint64_t>(context+0x88,process.peb);
            wincarry::store<uint64_t>(context+0x98,rsp);
            wincarry::store<uint64_t>(context+0xf8,dll.base+dll.image.exportedFunction("RtlUserThreadStart"));
            process.nt.startupContext=context;process.nt.startupRip=dll.base+dll.image.exportedFunction("RtlUserThreadStart");
            process.nt.startupRoutine=main.base+main.image.entryPoint();process.nt.startupRsp=rsp;
#ifdef WINCARRY_HOST_SMOKE
            if(wineLoader==4)wincarry::store<uint32_t>(context+0x30,0x10000b);
            if(wineLoader==5)wincarry::store<uint64_t>(context+0xf8,main.base+main.image.entryPoint());
#endif
            uint64_t args[]={context,0,0,0};
#ifdef WINCARRY_HOST_SMOKE
            if(wineLoader==3)result=process.execute(process.stop,0);
            else
#endif
            result=process.execute(dll.base+dll.image.exportedFunction("LdrInitializeThunk"),0,args,((context-256)&~uint64_t(15))-8);
            if(!process.nt.unsupported.empty())throw std::runtime_error("Wine startup stopped at unsupported service: "+process.nt.unsupported);
            if(!process.nt.processExited)throw std::runtime_error("Wine console did not reach verified process exit");
            if(process.nt.processExitCode!=42)throw std::runtime_error("Wine process exited with code "+std::to_string(process.nt.processExitCode));
            if(result!=42||!process.nt.contextContinued)throw std::runtime_error("Wine console exit did not complete its startup handoff");
            result=42;
        } else result=process.initializeAndRun(main,wineLoader==2);
        if(result!=42)throw std::runtime_error(process.nt.unsupported.empty()?"Guest startup failed with code "+std::to_string(result):"Wine startup stopped at unsupported service: "+process.nt.unsupported);
        if(graphics) {
            const auto &pixels=process.nt.graphicsFrame;
            if(windowTest) {
                if(!normalStartup||!process.nt.windowsCreated||process.nt.windowsCreated!=process.nt.windowsDestroyed||!process.nt.windowPresents||process.nt.windowCallbacks<4||pixels.empty())
                    throw std::runtime_error("Wine window lifecycle/display proof incomplete");
                if(stats&&(process.nt.windowsCreated<2||process.nt.inputMessages<3||process.nt.gpuRasterCommands<4))throw std::runtime_error("Interactive GUI/input/GPU proof incomplete");
            } else if(!normalStartup||!process.nt.graphicsFlushes||pixels.empty())throw std::runtime_error("Wine graphics test did not capture a flushed DIB");
            if(!frame||!width||!height||pixels.size()>frameCapacity)throw std::runtime_error("Wine graphics output buffer too small");
            std::memcpy(frame,pixels.data(),pixels.size());*width=process.nt.graphicsWidth;*height=process.nt.graphicsHeight;
            if(stats)*stats={process.nt.inputMessages,process.nt.gpuRasterCommands,process.nt.windowsCreated,process.nt.windowsDestroyed,process.nt.windowPresents};
            if(message&&capacity)std::snprintf(message,capacity,stats?"Windows child GUI, input and Metal GDI passed; Direct3D and Steam remain unavailable":windowTest?"Wine window, messages and software display passed; Steam remains unavailable":"Wine software bitmap rendered; windows and Steam remain unavailable");
            return 42;
        }
        if(message&&capacity)std::snprintf(message,capacity,normalStartup?"Wine loader initialized, Win32 console exited 42; general Windows runtime unavailable":(wineLoader==2?"DLL attach-failure rollback passed":"PE startup, TLS, DLL lifecycle, Wine heap and file tests passed; full Wine initialization unavailable"));
        return 42;
    } catch(const std::exception &error){if(message&&capacity)std::snprintf(message,capacity,"%s",error.what());return -1;}
#else
    if(message&&capacity)std::snprintf(message,capacity,"Startup execution requires a physical device");return -2;
#endif
}

int wc_wine_startup_probe(const char *directory,const char *executable,const char *nls,const char *storage,int mode,char *message,size_t capacity) {
    return startupProbe(directory,executable,nls,storage,mode,message,capacity);
}
int wc_wine_graphics_probe(const char *directory,const char *executable,const char *nls,const char *storage,
                          uint8_t *bgra,size_t pixelCapacity,uint32_t *width,uint32_t *height,char *message,size_t capacity) {
    return startupProbe(directory,executable,nls,storage,1,message,capacity,bgra,pixelCapacity,width,height,true);
}
int wc_wine_window_probe(const char *directory,const char *executable,const char *nls,const char *storage,
                        WCWindowFrameSink sink,void *context,uint8_t *bgra,size_t pixelCapacity,uint32_t *width,uint32_t *height,char *message,size_t capacity) {
    return startupProbe(directory,executable,nls,storage,1,message,capacity,bgra,pixelCapacity,width,height,true,true,sink,context);
}
int wc_wine_interactive_probe(const char *directory,const char *executable,const char *nls,const char *storage,
                        WCInputChannel *input,WCWindowFrameSink sink,void *context,WCInteractiveStats *stats,uint8_t *bgra,size_t pixelCapacity,uint32_t *width,uint32_t *height,char *message,size_t capacity) {
    if(!stats){if(message&&capacity)std::snprintf(message,capacity,"Interactive statistics output required");return -1;}
    return startupProbe(directory,executable,nls,storage,1,message,capacity,bgra,pixelCapacity,width,height,true,true,sink,context,input,stats);
}
