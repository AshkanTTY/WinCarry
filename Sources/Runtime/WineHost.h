#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
// Restricted original test executable only. Not a general Windows launcher.
int wc_wine_loader_probe(const char *dll_path, const char *exe_path, char *message, size_t capacity);
int wc_wine_x64_probe(const char *dll_path, const char *exe_path, char *message, size_t capacity);
int wc_wine_process_probe(const char *dll_path, const char *exe_path, const char *nls_directory, const char *storage_directory, char *message, size_t capacity);
#ifdef __cplusplus
}
#endif
