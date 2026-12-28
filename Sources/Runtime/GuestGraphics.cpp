#include "GuestNT.h"
#include "MetalRaster.h"
#include <cstring>

namespace wincarry {
namespace {
template<class T>T get(uint64_t at){T value;std::memcpy(&value,reinterpret_cast<void *>(at),sizeof(value));return value;}
template<class T>void put(uint64_t at,T value){std::memcpy(reinterpret_cast<void *>(at),&value,sizeof(value));}
constexpr uint32_t stockBitmap=0x31fffffe;
constexpr uint32_t stockBrush=0x32fffffe;
}
bool GuestNT::bitmapAllocation(uint64_t address) const {
    for(const auto &[handle,bitmap]:bitmaps){uint64_t base=reinterpret_cast<uint64_t>(bitmap.raster.pixels);
        if(address>=base&&address-base<bitmap.allocationSize)return true;}
    return false;
}
uint32_t GuestNT::graphicsService(const std::string &name,const uint64_t *r) {
    auto arg=[&](unsigned index,uint64_t &value){
        if(index<4){const unsigned regs[]={10,2,8,9};value=r[regs[index]];return true;}
        if(r[4]>UINT64_MAX-40-8*(index-4))return false;
        uint64_t at=r[4]+40+8*(index-4);if(!guestAccess(at,8,false))return false;value=get<uint64_t>(at);return true;
    };
    auto selected=[&](uint32_t handle,bool bitmap){for(const auto &[id,dc]:dcs)if((bitmap?dc.bitmap:dc.brush)==handle)return true;return false;};
    auto dc=dcs.find(uint32_t(r[10]));
    if(name=="NtGdiCreateCompatibleDC") {
        if(r[10]&&(r[10]>UINT32_MAX||dc==dcs.end()))return 0;
        if(dcs.size()>=64||nextGraphics>=0xffff00)return 0;
        uint32_t handle=0x30000000|nextGraphics++;dcs.emplace(handle,MemoryDC{});return handle;
    }
    if(name=="NtGdiCreateDIBSection") {
        uint64_t usage,header,flags,colorSpace,output;
        if(!arg(4,usage)||!arg(5,header)||!arg(6,flags)||!arg(7,colorSpace)||!arg(8,output))return 0;
        if(!guestAccess(output,8,true))return 0;
        if(r[10]&&(r[10]>UINT32_MAX||dc==dcs.end()))return 0;
        if(r[2]||r[8]||usage||flags||colorSpace||header!=40)return stopAt("NtGdiCreateDIBSection unsupported section/format options");
        if(!guestAccess(r[9],40,false))return 0;
        uint32_t length=get<uint32_t>(r[9]);int32_t width=get<int32_t>(r[9]+4),height=get<int32_t>(r[9]+8);
        if(length!=40||width<=0||width>1024||!height||height>1024||height<-1024||
           get<uint16_t>(r[9]+12)!=1||get<uint16_t>(r[9]+14)!=32||get<uint32_t>(r[9]+16))return 0;
        uint64_t bytes=uint64_t(width)*(height<0?-int64_t(height):height)*4;
        if(bitmaps.size()>=64||nextGraphics>=0xffff00||bytes>16*1024*1024-bitmapBytes)return 0;
        // Publish only after all validation/allocation succeeds; never overwrite a
        // header aliased by the output pointer before reading it.
        uint64_t base=0,size=bytes;if(memory.allocate(base,size,0x3000,4))return 0;
        uint32_t handle=0x31000000|nextGraphics++;
        try {bitmaps.emplace(handle,Bitmap{SoftwareRaster{uint32_t(width),uint32_t(height<0?-height:height),height>0,reinterpret_cast<uint8_t *>(base)},size});}
        catch(...){uint64_t zero=0;memory.release(base,zero,0x8000);throw;}
        bitmapBytes+=bytes;put<uint64_t>(output,base);return handle;
    }
    if(name=="NtGdiCreateSolidBrush") {
        if(r[2])return stopAt("NtGdiCreateSolidBrush pattern unsupported");
        if(brushes.size()>=64||nextGraphics>=0xffff00)return 0;
        uint32_t handle=0x32000000|nextGraphics++;brushes.emplace(handle,SoftwareRaster::color(uint32_t(r[10])));return handle;
    }
    if(name=="NtGdiSelectBitmap"||name=="NtGdiSelectBrush") {
        if(r[10]>UINT32_MAX||r[2]>UINT32_MAX||dc==dcs.end())return 0;
        uint32_t handle=uint32_t(r[2]);
        if(name=="NtGdiSelectBitmap") {
            if(dc->second.window)return 0; // A display DC's backing surface is driver-owned.
            if(handle!=stockBitmap&&!bitmaps.contains(handle))return 0;
            if(handle!=stockBitmap&&dc->second.bitmap!=handle&&selected(handle,true))return 0;
            uint32_t previous=dc->second.bitmap;dc->second.bitmap=handle;return previous;
        }
        // A stock white brush has a reserved handle in the private DC. Only
        // owned solid brushes and restoration of that exact default are admitted.
        if(handle!=stockBrush&&!brushes.contains(handle))return 0;
        uint32_t previous=dc->second.brush;dc->second.brush=handle;return previous;
    }
    if(name=="NtGdiDeleteObjectApp") {
        if(r[10]>UINT32_MAX)return 0;
        uint32_t handle=uint32_t(r[10]);
        if(dc!=dcs.end()){if(dc->second.window)return 0;dcs.erase(dc);return 1;}
        if(auto bitmap=bitmaps.find(handle);bitmap!=bitmaps.end()) {
            if(selected(handle,true))return 0;
            uint64_t base=reinterpret_cast<uint64_t>(bitmap->second.raster.pixels),zero=0;
            if(memory.release(base,zero,0x8000))return 0;
            bitmapBytes-=bitmap->second.raster.bytes();bitmaps.erase(bitmap);return 1;
        }
        if(selected(handle,false))return 0;
        return uint32_t(brushes.erase(handle));
    }
    if(name=="NtGdiPatBlt"||name=="NtGdiBitBlt") {
        if(r[10]>UINT32_MAX||dc==dcs.end())return 0;
        auto bitmap=bitmaps.find(dc->second.bitmap);if(bitmap==bitmaps.end())return 0;
        const auto &surface=bitmap->second.raster;
        if(!guestAccess(reinterpret_cast<uint64_t>(surface.pixels),surface.bytes(),true))return 0;
        uint64_t height,last;if(!arg(4,height)||!arg(5,last))return 0;
        if(name=="NtGdiPatBlt") {
            uint32_t rop=uint32_t(last);
            if(rop!=0xf00021&&rop!=0x42&&rop!=0xff0062&&rop!=0x550009)return stopAt("NtGdiPatBlt unsupported raster operation");
            uint32_t color=dc->second.brush==stockBrush?0xffffff:brushes.at(dc->second.brush);
            if(requireGPU) {
                int result=wc_metal_fill(surface.pixels,bitmap->second.allocationSize,surface.width,surface.height,surface.bottomUp,int32_t(r[2]),int32_t(r[8]),int32_t(r[9]),int32_t(height),rop,color);
                if(result==2)return 0;if(result==5)return 1;if(result)return stopAt("Metal GDI fill failed");
                ++gpuRasterCommands;return 1;
            }
            return surface.fill(int32_t(r[2]),int32_t(r[8]),int32_t(r[9]),int32_t(height),rop,color);
        }
        uint64_t sx,sy,rop,background,flags;
        if(!arg(6,sx)||!arg(7,sy)||!arg(8,rop)||!arg(9,background)||!arg(10,flags))return 0;
        if(uint32_t(rop)!=0xcc0020||uint32_t(flags)||uint32_t(background))return stopAt("NtGdiBitBlt unsupported raster operation/options");
        auto sourceDC=dcs.find(uint32_t(last));if(last>UINT32_MAX||sourceDC==dcs.end())return 0;
        auto source=bitmaps.find(sourceDC->second.bitmap);if(source==bitmaps.end())return 0;
        if(!guestAccess(reinterpret_cast<uint64_t>(source->second.raster.pixels),source->second.raster.bytes(),false))return 0;
        if(requireGPU) {
            const auto &from=source->second.raster;
            int result=wc_metal_copy(surface.pixels,bitmap->second.allocationSize,surface.width,surface.height,surface.bottomUp,int32_t(r[2]),int32_t(r[8]),int32_t(r[9]),int32_t(height),from.pixels,source->second.allocationSize,from.width,from.height,from.bottomUp,int32_t(sx),int32_t(sy));
            if(result==2)return 0;if(result==5)return 1;if(result)return stopAt("Metal GDI copy failed");
            ++gpuRasterCommands;return 1;
        }
        return surface.copy(int32_t(r[2]),int32_t(r[8]),int32_t(r[9]),int32_t(height),source->second.raster,int32_t(sx),int32_t(sy));
    }
    if(name=="NtGdiFlush") {
        // Diagnostic capture of one memory surface; not a claim that a Windows
        // display/window was presented. Reject ambiguity instead of guessing a DC.
        const SoftwareRaster *surface=nullptr;
        for(const auto &[id,value]:dcs)if(auto bitmap=bitmaps.find(value.bitmap);bitmap!=bitmaps.end()) {
            if(surface)return stopAt("NtGdiFlush diagnostic requires one selected DIB");surface=&bitmap->second.raster;
        }
        if(!surface||!guestAccess(reinterpret_cast<uint64_t>(surface->pixels),surface->bytes(),false))return 0;
        graphicsFrame=surface->snapshot();graphicsWidth=surface->width;graphicsHeight=surface->height;++graphicsFlushes;return 1;
    }
    return stopAt(name);
}
}
