#pragma once
#include "GuestMemory.h"
#include "FEXProbe.h"
#include "PEImage.h"
#include "EmbeddedServer.h"
#include "SoftwareRaster.h"
#include "WindowABI.h"
#include "GuestProcess.h"
#include "InputChannel.h"
#include <string>
#include <vector>
#include <memory>
#include <map>
#include <set>
#include <deque>
#include <string_view>
#include <stdexcept>
#include <cstdio>
namespace wincarry {
class GuestNT {
public:
    GuestMemory &memory;
    WCWineSession *session;
    uint64_t peb=0,teb=0,pid=0,tid=0;
    std::array<uint8_t,64> mainImageInformation{};
    bool hasMainImageInformation=false;
    uint64_t unixGateway=0;
    uint64_t sharedData=0;
    uint64_t apiSetData=0,apiSetBytes=0;
    void refreshSharedData();
    uint64_t startupContext=0,startupRip=0,startupRoutine=0,startupRsp=0;
    bool contextContinued=false,processExited=false;
    uint32_t processExitCode=0;
    std::string unsupported;
    unsigned calls=0,debugBytes=0;
    uint64_t stop=0;
    ~GuestNT();
    void openRoot(const char *path);
    void openNls(const char *path);
    static constexpr unsigned gatewayLimit=4096;
    GuestNT(GuestMemory &memory, WCWineSession *session) : memory(memory),session(session),returnTargets(std::make_unique<uint64_t[]>(gatewayLimit)),resumeTargets(std::make_unique<uint64_t[]>(gatewayLimit)) {
        memory.borrow(reinterpret_cast<uint64_t>(returnTargets.get()),gatewayLimit*sizeof(uint64_t),false);
    }
    void bind(PEImage &image, uint64_t address,bool unixDispatcher=true);
    std::vector<uint8_t> graphicsFrame;
    uint32_t graphicsWidth=0,graphicsHeight=0,graphicsFlushes=0;
    uint32_t windowsCreated=0,windowsDestroyed=0,windowPresents=0,windowCallbacks=0;
    WCWindowFrameSink frameSink=nullptr;
    void *frameSinkContext=nullptr;
    WCInputChannel *inputChannel=nullptr;
    bool requireGPU=false;
    uint32_t gpuRasterCommands=0,inputMessages=0;
    static uint32_t invoke(void *opaque,uint64_t number,const uint64_t *registers) noexcept;
    static int codeChange(void *opaque,WCGuestRange *range) {
        auto &self=*static_cast<GuestNT *>(opaque);
        if(!self.codeChangeCount)return 0;*range=self.codeChanges[--self.codeChangeCount];return 1;
    }
    bool guestAccess(uint64_t address,uint64_t size,bool writing) const;
    static int executable(void *opaque,uint64_t address,WCGuestRange *range,int *writing) {
        auto &self=*static_cast<GuestNT *>(opaque);
        uint64_t allocationBase=0,allocationSize=0;
        if(!self.memory.allocation(address,allocationBase,allocationSize)) {
#ifdef WINCARRY_HOST_SMOKE
            std::fprintf(stderr,"[WinCarry-CodeRange] unowned address=%llx\n",(unsigned long long)address);
#endif
            return 0;
        }
        uint64_t at=0,size=0;uint32_t state=0,protection=0;
        if(!self.memory.query(address,at,size,state,protection))return 0;
        self.imageQuery(address,at,size,protection);
        if(state!=0x1000||
           !(protection==0x10||protection==0x20||protection==0x40||protection==0x80)) {
#ifdef WINCARRY_HOST_SMOKE
            std::fprintf(stderr,"[WinCarry-CodeRange] rejected address=%llx base=%llx size=%llx protection=%x state=%x\n",(unsigned long long)address,(unsigned long long)allocationBase,(unsigned long long)allocationSize,protection,state);
#endif
            return 0;
        }
        range->base=at;range->size=size;*writing=self.guestAccess(address,1,true);return 1;
    }
    static int access(void *opaque,uint64_t address,uint64_t size,int writing) {
        return static_cast<GuestNT *>(opaque)->guestAccess(address,size,writing!=0);
    }
private:
    std::array<WCGuestRange,8> codeChanges{};
    unsigned codeChangeCount=0;
    void queueCodeChange(uint64_t base,uint64_t size) {
        if(codeChangeCount==codeChanges.size())throw std::runtime_error("Code change queue full");
        codeChanges[codeChangeCount++]={base,size};
    }
    // DLL mapping can append gateways while a dispatch is using its name.
    // deque preserves references during push_back, unlike vector growth.
    std::deque<std::string> names;
    std::map<uint32_t,uint32_t> threadHandles;
    std::map<uint32_t,uint32_t> processHandles;
    std::set<uint32_t> duplicateHandles;
    std::unique_ptr<uint64_t[]> returnTargets;
    std::unique_ptr<uint64_t[]> resumeTargets;
    unsigned activeGateway=0;
    uint32_t stopAt(std::string_view name) noexcept;
    struct File {int descriptor;std::u16string name;std::string basename;};
    int root=-1,nlsRoot=-1;
    std::map<uint64_t,uint64_t> nlsViews;
    uint64_t nlsBytes=0;
    uint32_t nlsService(const std::string &name,const uint64_t *registers);
    uint32_t nextFile=0x10000000;
    std::map<uint32_t,File> files;
    struct ImageSection {
        PEImage image;uint32_t access;uint64_t device,inode;
        bool graphics=false,vulkan=false;
        std::shared_ptr<uint64_t> charge;
        ImageSection(PEImage value,uint32_t rights,uint64_t dev,uint64_t ino,std::shared_ptr<uint64_t> counter)
            :image(std::move(value)),access(rights),device(dev),inode(ino),charge(std::move(counter)){*charge+=image.size();}
        ~ImageSection(){*charge-=image.size();}
        ImageSection(const ImageSection &)=delete;
    };
    struct ImageIdentity {uint64_t size,device,inode;std::vector<uint32_t> protections;};
public:
    void registerImage(uint64_t base,uint64_t size,uint64_t device,uint64_t inode,std::vector<uint32_t> rights){registeredImages.emplace(base,ImageIdentity{size,device,inode,std::move(rights)});}
private:
    std::map<uint64_t,ImageIdentity> registeredImages;
    struct ImageView {std::shared_ptr<ImageSection> section;uint64_t size;std::vector<uint32_t> protections;};
    bool imageQuery(uint64_t address,uint64_t &base,uint64_t &size,uint32_t &protection) const;
    uint32_t protectImage(uint64_t &address,uint64_t &size,uint32_t protection,uint32_t &previous);
    static uint32_t imageHostProtection(const std::vector<uint32_t> &rights,size_t hostPage);
    std::map<uint32_t,std::shared_ptr<ImageSection>> sections;
    std::map<uint64_t,ImageView> imageViews;
    uint32_t nextSection=0x20000000;
    std::shared_ptr<uint64_t> sectionBytes=std::make_shared<uint64_t>(0);
    uint32_t sectionService(const std::string &name,const uint64_t *registers);
    uint32_t fileService(const std::string &name,const uint64_t *registers);
    uint32_t dispatch(const std::string &name,const uint64_t *registers);
    uint32_t synchronizationService(const std::string &name,const uint64_t *registers);
    struct Bitmap {SoftwareRaster raster;uint64_t allocationSize;};
    struct MemoryDC {uint32_t bitmap=0x31fffffe,brush=0x32fffffe,window=0;};
    std::map<uint32_t,Bitmap> bitmaps;
    std::map<uint32_t,MemoryDC> dcs;
    std::map<uint32_t,uint32_t> brushes;
    uint32_t nextGraphics=1;
    uint64_t bitmapBytes=0;
    uint32_t graphicsService(const std::string &name,const uint64_t *registers);
    bool bitmapAllocation(uint64_t address) const;
    struct UserClass {WindowClassABI abi;std::u16string name;uint16_t atom;};
    struct UserWindow {uint16_t atom;uint64_t procedure,instance,payload,payloadSize;uint32_t width,height,dc=0,bitmap=0;bool visible=false,painting=false,creating=true,destroying=false;
        uint32_t parent=0;int32_t x=0,y=0;std::u16string title;};
    struct WindowCallback {uint64_t token,stack;uint32_t window,phase,message;uint64_t wp,lp;uint32_t nextWindow=0;uint64_t result=0;uint32_t destroyRoot=0;};
    std::map<uint16_t,UserClass> userClasses;
    std::map<uint32_t,UserWindow> userWindows;
    std::deque<WindowMessage> messages;
    std::vector<WindowCallback> callbacks;
    uint16_t nextClass=0xc000;
    uint32_t nextWindow=1;
    uint64_t nextCallback=1,windowCallbackGateway=0;
    bool userInitialized=false;
    uint32_t focusedWindow=0,capturedWindow=0,inputRoot=0;
    bool pointerDown=false;
    int32_t pointerX=0,pointerY=0;
    std::array<uint8_t,256> keyStates{};
    uint32_t windowService(const std::string &,const uint64_t *);
    uint32_t beginWindowCallback(uint32_t window,uint32_t phase,uint32_t message,uint64_t wp,uint64_t lp,uint64_t stack);
    void redirectWindowCallback(const WindowCallback &,bool call,uint64_t result=0);
    bool callbackExecutable(uint64_t address) const;
    bool readWindowString(uint64_t unicode,std::u16string &result) const;
    void destroyWindowStorage(uint32_t window);
    void presentWindow(uint32_t window);
    bool windowOrigin(uint32_t window,int32_t &x,int32_t &y,uint32_t &root) const;
    uint32_t hitWindow(uint32_t root,int32_t x,int32_t y) const;
    std::vector<uint32_t> windowOrder(uint32_t root) const;
    bool receiveInput(bool waiting);
};
}
