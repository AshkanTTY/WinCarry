#include "SoftwareRaster.h"
#include <cassert>
#include <climits>
#include <random>
using wincarry::SoftwareRaster;
static uint32_t pixel(const SoftwareRaster &s,unsigned x,unsigned y){uint32_t v;std::memcpy(&v,s.at(x,y),4);return v;}
int main() {
    std::vector<uint8_t> bytes(7*5*4+32,0xa5);
    SoftwareRaster s{7,5,true,bytes.data()+16};
    assert(s.fill(-2,-1,5,4,0xf00021,0x123456));
    assert(pixel(s,0,0)==0x123456&&pixel(s,2,2)==0x123456&&pixel(s,3,2)==0xa5a5a5a5);
    assert(!s.fill(0,0,-1,1,0x42,0)&&!s.fill(0,0,1,1,0,0));
    assert(s.fill(INT_MAX,INT_MIN,INT_MAX,INT_MAX,0xff0062,0));
    assert(s.fill(0,0,1,1,0x550009,0)&&pixel(s,0,0)==0xedcba9);
    assert(SoftwareRaster::color(0x00403020)==0x203040);
    // Compare randomized overlapping/clipped copies to an independent logical
    // coordinate model, including opposite DIB orientations and odd strides.
    std::mt19937 random(42);
    std::vector<uint8_t> otherBytes(7*5*4);
    SoftwareRaster other{7,5,false,otherBytes.data()};
    for(unsigned trial=0;trial<1000;++trial) {
        for(unsigned y=0;y<5;++y)for(unsigned x=0;x<7;++x) {
            uint32_t value=random();std::memcpy(s.at(x,y),&value,4);
            value=random();std::memcpy(other.at(x,y),&value,4);
        }
        bool overlap=trial%2;const auto &source=overlap?s:other;
        std::vector<uint32_t> expected(35),saved(35);
        for(unsigned y=0;y<5;++y)for(unsigned x=0;x<7;++x){expected[y*7+x]=pixel(s,x,y);saved[y*7+x]=pixel(source,x,y);}
        int dx=int(random()%19)-9,dy=int(random()%15)-7,sx=int(random()%19)-9,sy=int(random()%15)-7;
        int width=int(random()%20),height=int(random()%15);
        for(int y=0;y<5;++y)for(int x=0;x<7;++x) {
            int i=x-dx,j=y-dy,sourceX=sx+i,sourceY=sy+j;
            if(i>=0&&i<width&&j>=0&&j<height&&sourceX>=0&&sourceX<7&&sourceY>=0&&sourceY<5)
                expected[y*7+x]=saved[sourceY*7+sourceX];
        }
        assert(s.copy(dx,dy,width,height,source,sx,sy));
        auto capture=s.snapshot();assert(capture.size()==140);
        for(unsigned y=0;y<5;++y)for(unsigned x=0;x<7;++x) {
            assert(pixel(s,x,y)==expected[y*7+x]);uint32_t packed;std::memcpy(&packed,capture.data()+(y*7+x)*4,4);
            assert(packed==(expected[y*7+x]|0xff000000));
        }
    }
    for(unsigned i=0;i<16;++i)assert(bytes[i]==0xa5&&bytes[bytes.size()-1-i]==0xa5);
}
