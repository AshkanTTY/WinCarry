#include <stdarg.h>
#include "windef.h"
#ifndef WC_IMAGE_VALUE
#define WC_IMAGE_VALUE 42
#endif
__declspec(dllexport) unsigned long WcImageValue(void){return WC_IMAGE_VALUE;}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved){return TRUE;}
