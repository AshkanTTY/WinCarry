// Original parent/child Win32 workload. Input comes from the native host channel.
#include <stdarg.h>
#include "windef.h"
#include "winbase.h"
#include "winuser.h"
#include "wingdi.h"
__declspec(dllimport) HBRUSH WINAPI NtGdiCreateSolidBrush(COLORREF,HBRUSH);
__declspec(dllimport) HGDIOBJ WINAPI NtGdiSelectBrush(HDC,HGDIOBJ);
__declspec(dllimport) BOOL WINAPI NtGdiPatBlt(HDC,int,int,int,int,DWORD);
__declspec(dllimport) BOOL WINAPI NtGdiDeleteObjectApp(HGDIOBJ);
__declspec(dllimport) BOOL WINAPI NtGdiBitBlt(HDC,int,int,int,int,HDC,int,int,DWORD,DWORD,ULONG);
static HWND root,child;
static unsigned rootCreated,childCreated,rootDestroyed,childDestroyed,down,up,typed,focused,captureChanged,application,childPaints,keysDown,keysUp;
static void check(BOOL ok,UINT code){if(!ok)ExitProcess(code);}
static void fill(HDC dc,int x,int y,int w,int h,COLORREF color) {
    HBRUSH brush=NtGdiCreateSolidBrush(color,0);check(brush!=0,51);
    HGDIOBJ old=NtGdiSelectBrush(dc,brush);check(old!=0,52);
    check(NtGdiPatBlt(dc,x,y,w,h,PATCOPY),53);NtGdiSelectBrush(dc,old);check(NtGdiDeleteObjectApp(brush),54);
}
static LRESULT CALLBACK root_proc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_NCCREATE)return TRUE;
    if(message==WM_CREATE){++rootCreated;return 0;}
    if(message==WM_PAINT){PAINTSTRUCT p;HDC dc=BeginPaint(window,&p);check(dc!=0,55);
        fill(dc,0,0,320,180,RGB(16,32,48));fill(dc,16,16,288,24,typed?RGB(240,144,64):RGB(64,144,240));
        check(NtGdiBitBlt(dc,16,144,128,8,dc,16,16,SRCCOPY,0,0),72);
        check(EndPaint(window,&p),56);return 0;}
    if(message==WM_DESTROY){++rootDestroyed;PostQuitMessage(42);return 0;}
    return 0;
}
static LRESULT CALLBACK child_proc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_NCCREATE)return TRUE;
    if(message==WM_CREATE){++childCreated;return 0;}
    if(message==WM_APP+10){check(wp==42&&lp==77,57);++application;return 0;}
    if(message==WM_APP+11)return (LRESULT)0x123456789abcdef0ULL;
    if(message==WM_SETFOCUS){++focused;return 0;}
    if(message==WM_CAPTURECHANGED){++captureChanged;check(!GetCapture(),58);return 0;}
    if(message==WM_PAINT){PAINTSTRUCT p;HDC dc=BeginPaint(window,&p);check(dc!=0,59);
        fill(dc,0,0,128,48,up?RGB(176,240,64):RGB(64,80,96));++childPaints;check(EndPaint(window,&p),60);return 0;}
    if(message==WM_LBUTTONDOWN){check((short)LOWORD(lp)>=0&&(short)LOWORD(lp)<128&&(short)HIWORD(lp)>=0&&(short)HIWORD(lp)<48&&(wp&MK_LBUTTON),61);
        ++down;SetFocus(window);SetCapture(window);check(GetFocus()==window&&GetCapture()==window,62);return 0;}
    if(message==WM_LBUTTONUP){check(down==1&&!(wp&MK_LBUTTON)&&GetCapture()==window,63);++up;check(ReleaseCapture(),64);check(InvalidateRect(window,0,FALSE),65);return 0;}
    if(message==WM_KEYDOWN){check(wp==VK_LEFT&&(GetKeyState(VK_LEFT)&0x8000),66);++keysDown;return 0;}
    if(message==WM_KEYUP){check(wp==VK_LEFT&&!(GetKeyState(VK_LEFT)&0x8000),67);++keysUp;return 0;}
    if(message==WM_CHAR){check(GetFocus()==window&&up==1,68);
        if(wp=='A'){++typed;InvalidateRect(root,0,FALSE);return 0;}
        if(wp==13){check(typed==1&&focused==1&&captureChanged==1&&childPaints>=2,69);check(DestroyWindow(root),70);return 0;}
        ExitProcess(71);
    }
    if(message==WM_DESTROY){++childDestroyed;return 0;}
    return 0;
}
unsigned long wincarry_entry(void *unused) {
    HINSTANCE instance=GetModuleHandleW(0);WNDCLASSEXW wc={0};wc.cbSize=sizeof(wc);wc.hInstance=instance;
    wc.lpszClassName=L"WinCarry.Interactive.Root";wc.lpfnWndProc=root_proc;check(RegisterClassExW(&wc)!=0,1);
    wc.lpszClassName=L"WinCarry.Interactive.Child";wc.lpfnWndProc=child_proc;check(RegisterClassExW(&wc)!=0,2);
    root=CreateWindowExW(0,L"WinCarry.Interactive.Root",L"Interactive GPU window",WS_POPUP,0,0,320,180,0,0,instance,0);check(root!=0,3);
    ShowWindow(root,SW_SHOW);
    child=CreateWindowExW(0,wc.lpszClassName,L"Input target",WS_CHILD|WS_VISIBLE,32,64,128,48,root,(HMENU)7,instance,0);check(child!=0,4);
    RECT rect;check(GetClientRect(child,&rect)&&rect.left==0&&rect.top==0&&rect.right==128&&rect.bottom==48,5);
    check(GetWindowRect(child,&rect)&&rect.left==32&&rect.top==64&&rect.right==160&&rect.bottom==112,6);
    POINT point={0,0};check(ClientToScreen(child,&point)&&point.x==32&&point.y==64&&ScreenToClient(child,&point)&&!point.x&&!point.y,7);
    check(GetParent(child)==root,8);DWORD process=0;check(GetWindowThreadProcessId(child,&process)==GetCurrentThreadId()&&process==GetCurrentProcessId(),9);
    check(!SetFocus((HWND)0x1234)&&GetLastError()==1400&&!GetFocus(),20);
    check(!SetCapture((HWND)0x1234)&&GetLastError()==1400&&!GetCapture(),21);
    ShowWindow(root,SW_HIDE);check(!IsWindowVisible(child)&&!SetFocus(child)&&GetLastError()==1400&&!GetFocus(),22);ShowWindow(root,SW_SHOW);
    check(SendMessageW(child,WM_APP+11,0,0)==(LRESULT)0x123456789abcdef0ULL,10);
    check(PostMessageW(child,WM_APP+10,42,77),11);MSG message;
    check(GetMessageW(&message,(HWND)0x1234,0,0)==-1&&GetLastError()==1400,23);
    check(GetMessageW(&message,0,100,10)==-1&&GetLastError()==87,24);
    check(!PeekMessageW(&message,(HWND)0x1234,0,0,PM_NOREMOVE)&&GetLastError()==1400,25);
    check(PeekMessageW(&message,root,WM_APP+10,WM_APP+10,PM_NOREMOVE)&&message.hwnd==child,12);
    check(PeekMessageW(&message,root,WM_APP+10,WM_APP+10,PM_REMOVE),13);DispatchMessageW(&message);
    check(!PeekMessageW(&message,root,WM_APP+10,WM_APP+10,PM_REMOVE),14);
    check(InvalidateRect(root,0,FALSE)&&InvalidateRect(child,0,FALSE),15);
    int result;while((result=GetMessageW(&message,0,0,0))>0){TranslateMessage(&message);DispatchMessageW(&message);}
    check(result==0&&message.message==WM_QUIT&&message.wParam==42&&rootCreated==1&&childCreated==1&&rootDestroyed==1&&childDestroyed==1&&down==1&&up==1&&typed==1&&application==1,16);
#ifdef WC_EXPECT_KEYS
    check(keysDown==1&&keysUp==1,17);
#endif
    check(!IsWindow(root)&&!IsWindow(child),18);
    check(UnregisterClassW(L"WinCarry.Interactive.Child",instance)&&UnregisterClassW(L"WinCarry.Interactive.Root",instance),19);
#ifdef WC_INTERACTIVE_WRONG_EXIT
    ExitProcess(0);
#endif
    ExitProcess(42);
}
