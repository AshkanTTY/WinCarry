#include "MetalRaster.h"
#include "SoftwareRaster.h"
#include <cassert>
#include <random>
#include <cstdio>
#include <climits>
int main() {
    assert(wc_metal_available());std::printf("Metal device: %s\n",wc_metal_device_name());
    std::mt19937 random(73);unsigned completed=0;
    for(unsigned trial=0;trial<300;++trial) {
        constexpr unsigned width=17,height=11,bytes=width*height*4;
        std::vector<uint8_t> cpu(bytes+32,0xab),gpu=cpu,source(bytes);
        for(unsigned i=0;i<bytes;++i)cpu[i+16]=gpu[i+16]=uint8_t(random());
        for(auto &v:source)v=uint8_t(random());
        bool bottom=trial%2;
        wincarry::SoftwareRaster expected{width,height,bottom,cpu.data()+16};
        int x=int(random()%35)-12,y=int(random()%25)-8,w=int(random()%35),h=int(random()%25);
        if(trial%3) {
            uint32_t rops[]={0xf00021,0x42,0xff0062,0x550009};auto rop=rops[trial%4],color=random()&0xffffff;
            assert(expected.fill(x,y,w,h,rop,color));
            int status=wc_metal_fill(gpu.data()+16,bytes,width,height,bottom,x,y,w,h,rop,color);assert(status==0||status==5);completed+=status==0;
        } else {
            bool overlap=trial%2;int sx=int(random()%31)-10,sy=int(random()%23)-8;
            wincarry::SoftwareRaster from=overlap?expected:wincarry::SoftwareRaster{width,height,!bottom,source.data()};
            assert(expected.copy(x,y,w,h,from,sx,sy));
            int status=wc_metal_copy(gpu.data()+16,bytes,width,height,bottom,x,y,w,h,overlap?gpu.data()+16:source.data(),bytes,width,height,overlap?bottom:!bottom,sx,sy);
            assert(status==0||status==5);completed+=status==0;
        }
        assert(cpu==gpu);
    }
    uint8_t pixels[4]={1,2,3,4},before[4];std::memcpy(before,pixels,4);
    assert(wc_metal_fill(pixels,4,1,1,0,0,0,1,1,0,0)==3);
    assert(wc_metal_fill(pixels,3,1,1,0,0,0,1,1,0x42,0)==2);
    assert(wc_metal_fill(pixels,4,1,1,0,0,0,-1,1,0x42,0)==2);
    assert(wc_metal_fill(pixels,4,1,1,0,INT_MAX,INT_MIN,INT_MAX,INT_MAX,0x42,0)==5);
    assert(!std::memcmp(pixels,before,4));assert(completed>30);
    std::printf("300 GPU/CPU differential cases passed; %u actual GPU commands; invalid inputs/no-op guards passed\n",completed);
}
