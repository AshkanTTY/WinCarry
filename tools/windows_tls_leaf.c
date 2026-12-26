#include "windef.h"
__declspec(dllimport) int WcBaseValue(void);
static int stage;
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved);
static void * volatile anchor=(void *)&DllMain;
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved) {
    (void)module;(void)reserved;
    if(anchor!=(void *)&DllMain)return FALSE;
    if(reason==1) {
        if(WcBaseValue()!=9)return FALSE;
        stage=1;
#ifdef WC_FAIL_ATTACH
        return FALSE;
#endif
    }
    if(reason==0)stage=2;
    return TRUE;
}
__declspec(dllexport) int WcValue(void){return stage==1&&WcBaseValue()==9?42:0;}
__declspec(dllexport) int WcDetached(void){return stage==2?42:0;}
