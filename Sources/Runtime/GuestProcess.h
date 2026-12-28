#pragma once
#include <stddef.h>
#include <stdint.h>
#include "InputChannel.h"
#ifdef __cplusplus
extern "C" {
#endif
int wc_wine_startup_probe(const char *directory,const char *executable,const char *nls,const char *storage,int wine_loader,char *message,size_t capacity);
// Fixed diagnostic surface capture. Not an arbitrary Windows launch backend.
int wc_wine_graphics_probe(const char *directory,const char *executable,const char *nls,const char *storage,
                          uint8_t *bgra,size_t pixel_capacity,uint32_t *width,uint32_t *height,char *message,size_t capacity);
typedef void (*WCWindowFrameSink)(const uint8_t *bgra,uint32_t width,uint32_t height,void *context);
int wc_wine_window_probe(const char *directory,const char *executable,const char *nls,const char *storage,
                        WCWindowFrameSink sink,void *context,uint8_t *bgra,size_t pixel_capacity,uint32_t *width,uint32_t *height,char *message,size_t capacity);
typedef struct WCInteractiveStats {uint32_t input_messages,gpu_commands,windows_created,windows_destroyed,presented_frames;} WCInteractiveStats;
int wc_wine_interactive_probe(const char *directory,const char *executable,const char *nls,const char *storage,
                        WCInputChannel *input,WCWindowFrameSink sink,void *context,WCInteractiveStats *stats,
                        uint8_t *bgra,size_t pixel_capacity,uint32_t *width,uint32_t *height,char *message,size_t capacity);
#ifdef __cplusplus
}
#endif
