#include "VulkanHost.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
int main(int argc,char **argv) {
    assert(argc==3);
    std::array<uint8_t,64*64*4+32> pixels;pixels.fill(0x5a);
    std::array<char,8192> report{};std::array<char,512> message{};
    assert(wc_vulkan_probe(pixels.data(),8,report.data(),report.size(),message.data(),message.size())==-1);
    for(auto byte:pixels)assert(byte==0x5a);
    assert(wc_vulkan_probe(pixels.data(),64*64*4,report.data(),32,message.data(),message.size())==-1);
    for(auto byte:pixels)assert(byte==0x5a);
    for(unsigned run=0;run<2;++run) {
        int result=wc_vulkan_probe(pixels.data(),64*64*4,report.data(),report.size(),message.data(),message.size());
        std::printf("Vulkan run %u: %d (%s)\n%s\n",run+1,result,message.data(),report.data());
        assert(result==42);
        for(size_t i=0;i<64*64*4;i+=4)assert(pixels[i]==255&&pixels[i+1]==0&&pixels[i+2]==255&&pixels[i+3]==255);
        for(size_t i=64*64*4;i<pixels.size();++i)assert(pixels[i]==0x5a);
        assert(std::strstr(report.data(),"\"gpuClearVerified\":true")&&std::strstr(report.data(),"\"direct3DAvailable\":false"));
    }
    std::ofstream(argv[1])<<report.data()<<'\n';
    std::ofstream(argv[2],std::ios::binary).write(reinterpret_cast<const char *>(pixels.data()),64*64*4);
    std::puts("Two native Vulkan GPU submissions/readbacks, all pixels, output guards and repeated resource cleanup passed");
}
