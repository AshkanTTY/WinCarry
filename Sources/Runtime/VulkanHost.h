#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// Native GPU diagnostic, independent of Wine/FEX. Output is 64x64 RGBA8.
// 42 requires a completed Vulkan fence and every pixel matching the clear.
// Does not establish Direct3D, Windows Vulkan dispatch or presentation.
int wc_vulkan_probe(uint8_t *pixels,size_t pixel_capacity,char *report,size_t report_capacity,
                    char *message,size_t message_capacity);
#ifdef __cplusplus
}
#endif
