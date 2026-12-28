#include "PEImage.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <functional>
using Bytes=std::vector<uint8_t>;
static uint32_t get(const Bytes &b,size_t at,unsigned count=4) {
    uint32_t result=0;for(unsigned i=0;i<count;++i)result|=uint32_t(b.at(at+i))<<(8*i);return result;
}
static void put(Bytes &b,size_t at,uint32_t value,unsigned count=4) {
    for(unsigned i=0;i<count;++i)b.at(at+i)=uint8_t(value>>(8*i));
}
static void rejects(const Bytes &b) {
    bool rejected=false;
    try{wincarry::PEImage::parse(b).apiSetSchema();}catch(const std::runtime_error &){rejected=true;}
    assert(rejected);
}
int main(int argc,char **argv) {
    assert(argc==2);std::ifstream stream(argv[1],std::ios::binary);assert(stream);
    Bytes original((std::istreambuf_iterator<char>(stream)),{});
    auto schema=wincarry::PEImage::parse(original).apiSetSchema();
    assert(get(schema,0)==6&&get(schema,4)==schema.size()&&get(schema,12)>100);
    size_t nt=get(original,60),table=nt+24+get(original,nt+20,2),row=0;
    for(unsigned i=0;i<get(original,nt+6,2);++i)if(!std::memcmp(original.data()+table+i*40,".apiset",8))row=table+i*40;
    assert(row);size_t raw=get(original,row+20),entry=raw+get(schema,16),hash=raw+get(schema,20);
    size_t value=raw+get(original,entry+16);unsigned count=get(schema,12),cases=0;
    auto mutation=[&](size_t at,uint32_t number,unsigned bytes=4){auto b=original;put(b,at,number,bytes);rejects(b);++cases;};
    mutation(raw,5);mutation(raw+4,27);mutation(raw+4,UINT32_MAX);
    mutation(raw+12,0);mutation(raw+12,4097);mutation(raw+16,20);mutation(raw+16,UINT32_MAX);
    mutation(raw+20,UINT32_MAX);mutation(raw+24,0);
    mutation(entry+4,get(schema,4)-1);mutation(entry+8,1);mutation(entry+8,0);mutation(entry+8,2048);
    mutation(entry+12,0);mutation(entry+12,1);mutation(entry+12,UINT32_MAX);
    mutation(entry+16,get(schema,4)-1);mutation(entry+20,33);
    mutation(value+8,1);mutation(value+12,get(schema,4)-1);mutation(value+16,1);
    mutation(hash+4,count);mutation(hash+8+4,get(original,hash+4));
    mutation(raw+get(original,entry+4),'/',2);
    mutation(row+36,0xc0000040);mutation(row+36,0x60000040);
    for(size_t length=0;length<raw+get(original,row+16);length+=251) {
        rejects(Bytes(original.begin(),original.begin()+length));++cases;
    }
    std::printf("Pinned Wine API-set namespace: %u entries; %u malformed/range/RO/truncation cases rejected under sanitizers\n",count,cases);
}
