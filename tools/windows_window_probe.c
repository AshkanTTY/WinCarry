// Original Unicode Win32 GUI workload, initialized by Wine's own PE loader.
#include <stdarg.h>
#include <stddef.h>
#include "windef.h"
#include "winbase.h"
#include "winuser.h"
#include "wingdi.h"
_Static_assert(sizeof(WNDCLASSEXW)==80&&sizeof(MSG)==48&&sizeof(PAINTSTRUCT)==72&&sizeof(CREATESTRUCTW)==80,"AMD64 window ABI changed");
_Static_assert(offsetof(MSG,wParam)==16&&offsetof(PAINTSTRUCT,rcPaint)==12&&offsetof(CREATESTRUCTW,lpszName)==56,"AMD64 field offsets changed");
__declspec(dllimport) HBRUSH WINAPI NtGdiCreateSolidBrush(COLORREF,HBRUSH);
__declspec(dllimport) HGDIOBJ WINAPI NtGdiSelectBrush(HDC,HGDIOBJ);
__declspec(dllimport) BOOL WINAPI NtGdiPatBlt(HDC,int,int,int,int,DWORD);
__declspec(dllimport) BOOL WINAPI NtGdiDeleteObjectApp(HGDIOBJ);
__declspec(dllimport) BOOL WINAPI NtUserGetMessage(MSG *,HWND,UINT,UINT);
__declspec(dllimport) ATOM WINAPI NtUserRegisterClassExWOW(const WNDCLASSEXW *,void *,void *,void *,DWORD,DWORD,DWORD *);
static unsigned created,painted,posted,destroyed,nonclient;
static unsigned abortMode,abortDestroy,abortNonclient;
static LRESULT CALLBACK window_proc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(abortMode) {
        if(message==WM_NCCREATE)return abortMode==1?FALSE:TRUE;
        if(message==WM_CREATE)return -1;
        if(message==WM_DESTROY)++abortDestroy;
        if(message==WM_NCDESTROY)++abortNonclient;
        return 0;
    }
    if(message==WM_NCCREATE){++nonclient;return TRUE;}
    if(message==WM_CREATE){++created;return 0;}
    if(message==WM_APP+1){if(wp!=42||lp!=77)ExitProcess(11);++posted;InvalidateRect(window,0,FALSE);return 0;}
    if(message==WM_PAINT) {
        PAINTSTRUCT paint;HDC dc=BeginPaint(window,&paint);if(!dc)ExitProcess(12);
        HBRUSH dark=NtGdiCreateSolidBrush(RGB(16,32,48),0),lime=NtGdiCreateSolidBrush(RGB(176,240,64),0);
        if(!dark||!lime)ExitProcess(13);
        HGDIOBJ old=NtGdiSelectBrush(dc,dark);
        if(!old||!NtGdiPatBlt(dc,0,0,320,180,PATCOPY))ExitProcess(14);
        NtGdiSelectBrush(dc,lime);
        if(!NtGdiPatBlt(dc,16,16,288,16,PATCOPY)||!NtGdiPatBlt(dc,16,56,192,16,PATCOPY)||!NtGdiPatBlt(dc,16,136,288,24,PATCOPY))ExitProcess(15);
        NtGdiSelectBrush(dc,old);NtGdiDeleteObjectApp(dark);NtGdiDeleteObjectApp(lime);
        if(!EndPaint(window,&paint))ExitProcess(16);++painted;
        Sleep(200); // Give the native frame sink time to display the live window.
        if(!DestroyWindow(window))ExitProcess(17);
        return 0;
    }
    if(message==WM_DESTROY){++destroyed;PostQuitMessage(42);return 0;}
    if(message==WM_NCDESTROY){if(nonclient!=1)ExitProcess(18);return 0;}
    return 0;
}
unsigned long wincarry_entry(void *unused) {
    HINSTANCE instance=GetModuleHandleW(0);
    WNDCLASSEXW wc={0};wc.cbSize=sizeof(wc);wc.lpfnWndProc=window_proc;wc.hInstance=instance;wc.lpszClassName=L"WinCarry.Window.Probe";
    ATOM atom=RegisterClassExW(&wc);if(!atom)ExitProcess(1);
    if(RegisterClassExW(&wc)||GetLastError()!=1410)ExitProcess(22);
    if(NtUserRegisterClassExWOW((const WNDCLASSEXW *)1,0,0,0,0,0,0))ExitProcess(23);
    WNDCLASSEXW badClass=wc;badClass.lpszClassName=L"Bad.Callback";badClass.lpfnWndProc=(WNDPROC)(ULONG_PTR)1;
    if(RegisterClassExW(&badClass)||GetLastError()!=87)ExitProcess(24);
    for(abortMode=1;abortMode<=2;++abortMode)
        if(CreateWindowExW(0,wc.lpszClassName,L"Failed creation",WS_POPUP,0,0,320,180,0,0,instance,0))ExitProcess(25);
    abortMode=0;if(abortDestroy!=1||abortNonclient!=2)ExitProcess(26);
    if(CreateWindowExW(0,wc.lpszClassName,L"Bad size",WS_POPUP,0,0,1025,180,0,0,instance,0))ExitProcess(27);
    HWND window=CreateWindowExW(0,wc.lpszClassName,L"WinCarry — Windows GUI",WS_POPUP,0,0,320,180,0,0,instance,0);
    if(!window||created!=1||nonclient!=1)ExitProcess(2);
    if(UnregisterClassW(wc.lpszClassName,instance)||GetLastError()!=1412)ExitProcess(28);
#ifdef WC_WINDOW_BAD_POINTER
    NtUserGetMessage((MSG *)1,0,0,0);
#endif
#ifdef WC_WINDOW_EMPTY_QUEUE
    MSG empty;GetMessageW(&empty,0,0,0);
#endif
#ifndef WC_WINDOW_HIDDEN
    ShowWindow(window,SW_SHOW);
#endif
#ifdef WC_WINDOW_QUEUE_LIMIT
    for(unsigned i=0;i<256;++i)if(!PostMessageW(window,WM_APP+1,42,77))ExitProcess(29);
    if(PostMessageW(window,WM_APP+1,42,77)||GetLastError()!=8)ExitProcess(30);
#else
    if(!PostMessageW(window,WM_APP+1,42,77))ExitProcess(3);
#endif
    MSG message;int result;
    while((result=GetMessageW(&message,0,0,0))>0){TranslateMessage(&message);DispatchMessageW(&message);}
    if(result<0||message.message!=WM_QUIT||message.wParam!=42||painted!=1||destroyed!=1)ExitProcess(4);
#ifdef WC_WINDOW_QUEUE_LIMIT
    if(posted!=256)ExitProcess(31);
#else
    if(posted!=1)ExitProcess(32);
#endif
    if(DestroyWindow(window)||GetLastError()!=1400)ExitProcess(33);
    if(IsWindow(window)||!UnregisterClassW(wc.lpszClassName,instance))ExitProcess(5);
#ifdef WC_WINDOW_WRONG_EXIT
    ExitProcess(0);
#endif
    ExitProcess(42);
}
