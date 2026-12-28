#import <Metal/Metal.h>
#include "MetalRaster.h"
#include <algorithm>
#include <mutex>
#include <string>
#include <cstring>
#include <cstdlib>

namespace {
struct Params {uint32_t dw,dh,db,sw,sh,sb,left,top,width,height,sourceX,sourceY,rop,color;};
id<MTLDevice> device;
id<MTLCommandQueue> queue;
id<MTLComputePipelineState> fillPipeline,copyPipeline;
std::once_flag initialized;
std::string deviceName;
const char *shader=R"(
#include <metal_stdlib>
using namespace metal;
struct Params {uint dw,dh,db,sw,sh,sb,left,top,width,height,sourceX,sourceY,rop,color;};
kernel void fillRect(device uint *dst [[buffer(0)]],constant Params &p [[buffer(1)]],uint2 i [[thread_position_in_grid]]) {
    if(i.x>=p.width||i.y>=p.height)return;
    uint x=p.left+i.x,y=p.top+i.y;
    uint index=(p.db?p.dh-1-y:y)*p.dw+x;
    uint value=p.color;
    if(p.rop==0x42)value=0;
    else if(p.rop==0xff0062)value=0xffffff;
    else if(p.rop==0x550009)value=(~dst[index])&0xffffff;
    dst[index]=value;
}
kernel void copyRect(device uint *dst [[buffer(0)]],device const uint *src [[buffer(1)]],constant Params &p [[buffer(2)]],uint2 i [[thread_position_in_grid]]) {
    if(i.x>=p.width||i.y>=p.height)return;
    uint x=p.left+i.x,y=p.top+i.y,sx=p.sourceX+i.x,sy=p.sourceY+i.y;
    dst[(p.db?p.dh-1-y:y)*p.dw+x]=src[(p.sb?p.sh-1-sy:sy)*p.sw+sx];
}
)";
void initialize() {
    std::call_once(initialized,[]{@autoreleasepool {
        device=MTLCreateSystemDefaultDevice();if(!device)return;
        deviceName=device.name.UTF8String;queue=[device newCommandQueue];
        NSError *error=nil;
        id<MTLLibrary> library=[device newLibraryWithSource:[NSString stringWithUTF8String:shader] options:nil error:&error];
        if(!library)return;
        fillPipeline=[device newComputePipelineStateWithFunction:[library newFunctionWithName:@"fillRect"] error:&error];
        copyPipeline=[device newComputePipelineStateWithFunction:[library newFunctionWithName:@"copyRect"] error:&error];
    }});
}
bool storage(const void *pixels,size_t allocation,uint32_t width,uint32_t height) {
    return pixels&&width&&height&&width<=1024&&height<=1024&&allocation>=uint64_t(width)*height*4&&allocation<=8*1024*1024;
}
id<MTLBuffer> buffer(const void *pixels,size_t length) {
    // Copy-in/readback keeps Metal residency independent of the guest mmap's
    // protection/lifetime. Guest execution remains paused during this command.
    return [device newBufferWithBytes:pixels length:length options:MTLResourceStorageModeShared];
}
int complete(id<MTLCommandBuffer> command,id<MTLBuffer> result,void *destination,size_t bytes) {
    [command commit];[command waitUntilCompleted];
    if(command.status!=MTLCommandBufferStatusCompleted)return 4;
    std::memcpy(destination,result.contents,bytes);return 0;
}
}
int wc_metal_available(void){
#ifdef WINCARRY_HOST_SMOKE
    if(std::getenv("WINCARRY_TEST_NO_METAL"))return 0;
#endif
    initialize();return device&&queue&&fillPipeline&&copyPipeline;
}
const char *wc_metal_device_name(void){initialize();return deviceName.c_str();}
int wc_metal_fill(uint8_t *pixels,size_t allocation,uint32_t width,uint32_t height,int bottom,
                  int32_t x,int32_t y,int32_t w,int32_t h,uint32_t rop,uint32_t color) {
    if(!storage(pixels,allocation,width,height)||w<0||h<0)return 2;
    if(rop!=0xf00021&&rop!=0x42&&rop!=0xff0062&&rop!=0x550009)return 3;
    if(!wc_metal_available())return 1;
    int64_t left=std::max<int64_t>(0,x),top=std::max<int64_t>(0,y);
    int64_t right=std::min<int64_t>(width,int64_t(x)+w),bottomY=std::min<int64_t>(height,int64_t(y)+h);
    if(right<=left||bottomY<=top)return 5;
    @autoreleasepool {
        auto bytes=size_t(width)*height*4;id<MTLBuffer> target=buffer(pixels,bytes);id<MTLCommandBuffer> command=[queue commandBuffer];
        if(!target||!command)return 4;
        id<MTLComputeCommandEncoder> encoder=[command computeCommandEncoder];if(!encoder)return 4;
        Params p{width,height,uint32_t(bottom!=0),0,0,0,uint32_t(left),uint32_t(top),uint32_t(right-left),uint32_t(bottomY-top),0,0,rop,color&0xffffff};
        [encoder setComputePipelineState:fillPipeline];[encoder setBuffer:target offset:0 atIndex:0];[encoder setBytes:&p length:sizeof(p) atIndex:1];
        [encoder dispatchThreads:MTLSizeMake(p.width,p.height,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)];[encoder endEncoding];
        return complete(command,target,pixels,bytes);
    }
}
int wc_metal_copy(uint8_t *dst,size_t da,uint32_t dw,uint32_t dh,int db,int32_t x,int32_t y,int32_t w,int32_t h,
                  const uint8_t *src,size_t sa,uint32_t sw,uint32_t sh,int sb,int32_t sx,int32_t sy) {
    if(!storage(dst,da,dw,dh)||!storage(src,sa,sw,sh)||w<0||h<0)return 2;
    if(!wc_metal_available())return 1;
    int64_t fx=std::max({int64_t(0),-int64_t(x),-int64_t(sx)}),fy=std::max({int64_t(0),-int64_t(y),-int64_t(sy)});
    int64_t lx=std::min({int64_t(w),int64_t(dw)-x,int64_t(sw)-sx}),ly=std::min({int64_t(h),int64_t(dh)-y,int64_t(sh)-sy});
    if(lx<=fx||ly<=fy)return 5;
    @autoreleasepool {
        size_t bytes=size_t(dw)*dh*4;id<MTLBuffer> target=buffer(dst,bytes),source=buffer(src,size_t(sw)*sh*4);
        id<MTLCommandBuffer> command=[queue commandBuffer];if(!target||!source||!command)return 4;
        id<MTLComputeCommandEncoder> encoder=[command computeCommandEncoder];if(!encoder)return 4;
        Params p{dw,dh,uint32_t(db!=0),sw,sh,uint32_t(sb!=0),uint32_t(int64_t(x)+fx),uint32_t(int64_t(y)+fy),uint32_t(lx-fx),uint32_t(ly-fy),uint32_t(int64_t(sx)+fx),uint32_t(int64_t(sy)+fy),0,0};
        [encoder setComputePipelineState:copyPipeline];[encoder setBuffer:target offset:0 atIndex:0];[encoder setBuffer:source offset:0 atIndex:1];[encoder setBytes:&p length:sizeof(p) atIndex:2];
        [encoder dispatchThreads:MTLSizeMake(p.width,p.height,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)];[encoder endEncoding];
        return complete(command,target,dst,bytes);
    }
}
