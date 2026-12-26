#include "windef.h"
DWORD _tls_index;
__declspec(allocate(".tls")) char tls_start=0;
__declspec(thread) int tls_value=7;
__declspec(allocate(".tls$ZZZ")) char tls_end=0;
static int stage, detached;
static void WINAPI callback(void *module,DWORD reason,void *reserved) {
    (void)module;(void)reserved;
    if(reason==1) {if(tls_value==7)tls_value=8;else stage=-1;}
    if(reason==0) {if(tls_value==9)detached=1;}
}
static const PIMAGE_TLS_CALLBACK callbacks[]={callback,0};
const IMAGE_TLS_DIRECTORY64 _tls_used={(ULONG_PTR)&tls_start,(ULONG_PTR)&tls_end,(ULONG_PTR)&_tls_index,(ULONG_PTR)callbacks,16,0};
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
    (void)module;(void)reserved;
    if(reason==1) {if(tls_value!=8||stage==-1)return FALSE;tls_value=9;stage=1;}
    if(reason==0)stage=2;
    return TRUE;
}
__declspec(dllexport) int WcBaseValue(void){return stage==1?tls_value:-1;}
__declspec(dllexport) int WcDetached(void){return stage==2&&detached?42:0;}
