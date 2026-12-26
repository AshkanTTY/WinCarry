#pragma once
#include "GuestMemory.h"
#include "PEImage.h"
#include "EmbeddedServer.h"
#include <string>
#include <vector>
#include <memory>
#include <map>
#include <string_view>
namespace wincarry {
class GuestNT {
public:
    GuestMemory &memory;
    WCWineSession *session;
    uint64_t peb=0,teb=0,pid=0,tid=0;
    std::array<uint8_t,64> mainImageInformation{};
    bool hasMainImageInformation=false;
    uint64_t unixGateway=0;
    std::string unsupported;
    unsigned calls=0,debugBytes=0;
    uint64_t stop=0;
    ~GuestNT();
    void openRoot(const char *path);
    void openNls(const char *path);
    GuestNT(GuestMemory &memory, WCWineSession *session) : memory(memory),session(session),returnTargets(std::make_unique<uint64_t[]>(1024)) {
        memory.borrow(reinterpret_cast<uint64_t>(returnTargets.get()),1024*sizeof(uint64_t),false);
    }
    void bind(PEImage &image, uint64_t address);
    static uint32_t invoke(void *opaque,uint64_t number,const uint64_t *registers) noexcept;
    static int access(void *opaque,uint64_t address,uint64_t size,int writing) {
        return static_cast<GuestNT *>(opaque)->memory.access(address,size,writing!=0);
    }
private:
    std::vector<std::string> names;
    std::map<uint32_t,uint32_t> threadHandles;
    std::unique_ptr<uint64_t[]> returnTargets;
    uint32_t stopAt(std::string_view name) noexcept;
    struct File {int descriptor;std::u16string name;};
    int root=-1,nlsRoot=-1;
    std::map<uint64_t,uint64_t> nlsViews;
    uint64_t nlsBytes=0;
    uint32_t nlsService(const std::string &name,const uint64_t *registers);
    uint32_t nextFile=0x10000000;
    std::map<uint32_t,File> files;
    struct ImageSection {
        PEImage image;uint32_t access;uint64_t device,inode;
        std::shared_ptr<uint64_t> charge;
        ImageSection(PEImage value,uint32_t rights,uint64_t dev,uint64_t ino,std::shared_ptr<uint64_t> counter)
            :image(std::move(value)),access(rights),device(dev),inode(ino),charge(std::move(counter)){*charge+=image.size();}
        ~ImageSection(){*charge-=image.size();}
        ImageSection(const ImageSection &)=delete;
    };
    struct ImageIdentity {uint64_t size,device,inode;};
public:
    void registerImage(uint64_t base,uint64_t size,uint64_t device,uint64_t inode){registeredImages.emplace(base,ImageIdentity{size,device,inode});}
private:
    std::map<uint64_t,ImageIdentity> registeredImages;
    struct ImageView {std::shared_ptr<ImageSection> section;uint64_t size;};
    std::map<uint32_t,std::shared_ptr<ImageSection>> sections;
    std::map<uint64_t,ImageView> imageViews;
    uint32_t nextSection=0x20000000;
    std::shared_ptr<uint64_t> sectionBytes=std::make_shared<uint64_t>(0);
    uint32_t sectionService(const std::string &name,const uint64_t *registers);
    uint32_t fileService(const std::string &name,const uint64_t *registers);
    uint32_t dispatch(const std::string &name,const uint64_t *registers);
};
}
