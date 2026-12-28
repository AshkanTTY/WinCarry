#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
int wc_metal_available(void);
const char *wc_metal_device_name(void);
// 0=completed GPU command, 5=clipped empty operation (no GPU command). Storage is
// borrowed synchronously; dimensions/allocations are independently bounded.
int wc_metal_fill(uint8_t *pixels,size_t allocation,uint32_t width,uint32_t height,int bottom_up,
                  int32_t x,int32_t y,int32_t w,int32_t h,uint32_t rop,uint32_t color);
int wc_metal_copy(uint8_t *destination,size_t destination_allocation,uint32_t dw,uint32_t dh,int destination_bottom_up,
                  int32_t x,int32_t y,int32_t w,int32_t h,const uint8_t *source,size_t source_allocation,
                  uint32_t sw,uint32_t sh,int source_bottom_up,int32_t sx,int32_t sy);
#ifdef __cplusplus
}
#endif
