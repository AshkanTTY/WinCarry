#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
int wc_wine_startup_probe(const char *directory,const char *executable,const char *nls,const char *storage,int wine_loader,char *message,size_t capacity);
#ifdef __cplusplus
}
#endif
