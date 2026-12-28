#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace wincarry {
// Original bounded 32-bit BI_RGB raster operations. Storage belongs to GuestMemory.
// Coordinates are logical top-left coordinates for both DIB orientations.
struct SoftwareRaster {
    uint32_t width=0,height=0;
    bool bottomUp=false;
    uint8_t *pixels=nullptr;
    uint64_t bytes() const {return uint64_t(width)*height*4;}
    uint8_t *at(uint32_t x,uint32_t y) const {
        return pixels+(uint64_t(bottomUp?height-1-y:y)*width+x)*4;
    }
    static uint32_t color(uint32_t colorref) {
        return ((colorref&255)<<16)|(colorref&0xff00)|((colorref>>16)&255);
    }
    bool fill(int32_t x,int32_t y,int32_t w,int32_t h,uint32_t rop,uint32_t rgb) const {
        if(w<0||h<0)return false;
        if(rop!=0xf00021&&rop!=0x00000042&&rop!=0x00ff0062&&rop!=0x00550009)return false;
        int64_t left=std::max<int64_t>(0,x),top=std::max<int64_t>(0,y);
        int64_t right=std::min<int64_t>(width,int64_t(x)+w),bottom=std::min<int64_t>(height,int64_t(y)+h);
        for(int64_t row=top;row<bottom;++row)for(int64_t col=left;col<right;++col) {
            uint32_t value=rgb;
            if(rop==0x42)value=0;
            else if(rop==0xff0062)value=0xffffff;
            else if(rop==0x550009){std::memcpy(&value,at(uint32_t(col),uint32_t(row)),4);value=(~value)&0xffffff;}
            std::memcpy(at(uint32_t(col),uint32_t(row)),&value,4);
        }
        return true;
    }
    bool copy(int32_t x,int32_t y,int32_t w,int32_t h,const SoftwareRaster &source,int32_t sx,int32_t sy) const {
        if(w<0||h<0)return false;
        int64_t firstX=std::max({int64_t(0),-int64_t(x),-int64_t(sx)});
        int64_t firstY=std::max({int64_t(0),-int64_t(y),-int64_t(sy)});
        int64_t lastX=std::min({int64_t(w),int64_t(width)-x,int64_t(source.width)-sx});
        int64_t lastY=std::min({int64_t(h),int64_t(height)-y,int64_t(source.height)-sy});
        if(lastX<=firstX||lastY<=firstY)return true;
        // Snapshot the clipped source so overlapping copies work in every direction.
        std::vector<uint32_t> saved(size_t((lastX-firstX)*(lastY-firstY)));
        size_t index=0;
        for(int64_t row=firstY;row<lastY;++row)for(int64_t col=firstX;col<lastX;++col)
            std::memcpy(&saved[index++],source.at(uint32_t(sx+col),uint32_t(sy+row)),4);
        index=0;
        for(int64_t row=firstY;row<lastY;++row)for(int64_t col=firstX;col<lastX;++col)
            std::memcpy(at(uint32_t(x+col),uint32_t(y+row)),&saved[index++],4);
        return true;
    }
    std::vector<uint8_t> snapshot() const {
        std::vector<uint8_t> result(static_cast<size_t>(bytes()));
        for(uint32_t y=0;y<height;++y) {
            std::memcpy(result.data()+uint64_t(y)*width*4,at(0,y),size_t(width)*4);
            for(uint32_t x=0;x<width;++x)result[(uint64_t(y)*width+x)*4+3]=255;
        }
        return result;
    }
};
}
