// Original Win64 GDI-system-call workload. No other launcher's code or assets.
#include <stdarg.h>
#include "windef.h"
#include "winbase.h"
#include "wingdi.h"
__declspec(dllimport) HDC WINAPI NtGdiCreateCompatibleDC(HDC);
__declspec(dllimport) HBITMAP WINAPI NtGdiCreateDIBSection(HDC,HANDLE,DWORD,const BITMAPINFO *,UINT,UINT,ULONG,ULONG_PTR,void **);
__declspec(dllimport) HBRUSH WINAPI NtGdiCreateSolidBrush(COLORREF,HBRUSH);
__declspec(dllimport) HGDIOBJ WINAPI NtGdiSelectBitmap(HDC,HGDIOBJ);
__declspec(dllimport) HGDIOBJ WINAPI NtGdiSelectBrush(HDC,HGDIOBJ);
__declspec(dllimport) BOOL WINAPI NtGdiDeleteObjectApp(HGDIOBJ);
__declspec(dllimport) BOOL WINAPI NtGdiPatBlt(HDC,int,int,int,int,DWORD);
__declspec(dllimport) BOOL WINAPI NtGdiBitBlt(HDC,int,int,int,int,HDC,int,int,DWORD,DWORD,ULONG);
__declspec(dllimport) BOOL WINAPI NtGdiFlush(void);
__declspec(dllimport) int WINAPI NtGdiGetDeviceCaps(HDC,int);
static void check(BOOL value,UINT code){if(!value)ExitProcess(code);}
static HBITMAP dib(HDC dc,int width,int height,void **bits) {
    BITMAPINFO info={0};info.bmiHeader.biSize=40;info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=height;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
    return NtGdiCreateDIBSection(dc,0,0,&info,DIB_RGB_COLORS,40,0,0,bits);
}
unsigned long wincarry_entry(void *parameter) {
    HDC dc=NtGdiCreateCompatibleDC(0),other=NtGdiCreateCompatibleDC(0);check(dc&&other,1);
    check(!NtGdiCreateCompatibleDC((HDC)(ULONG_PTR)0xdeadbeef),2);
    void *pixels=0;HBITMAP bitmap=dib(dc,320,-180,&pixels);check(bitmap&&pixels,3);
    HGDIOBJ old=NtGdiSelectBitmap(dc,bitmap);check(old!=0,4);
    check(!NtGdiSelectBitmap(other,bitmap)&&!NtGdiDeleteObjectApp(bitmap),5);
    check(!dib(dc,1025,180,&pixels)&&!dib(dc,320,(int)0x80000000,&pixels),6);
    check(!dib(dc,320,180,(void **)1),7);
    HBRUSH dark=NtGdiCreateSolidBrush(RGB(16,32,48),0),lime=NtGdiCreateSolidBrush(RGB(176,240,64),0);
    check(dark&&lime,8);HGDIOBJ oldBrush=NtGdiSelectBrush(dc,dark);check(oldBrush!=0,9);
    check(NtGdiPatBlt(dc,0,0,320,180,PATCOPY),10);
    check(!NtGdiDeleteObjectApp(dark),11);
    check(NtGdiSelectBrush(dc,lime)==dark,12);
    check(NtGdiPatBlt(dc,-8,16,40,40,PATCOPY),13);
    check(NtGdiPatBlt(dc,64,32,192,8,PATCOPY),14);
    check(NtGdiPatBlt(dc,64,56,128,8,PATCOPY),15);
    check(NtGdiPatBlt(dc,64,80,160,8,PATCOPY),16);
    check(NtGdiPatBlt(dc,16,136,288,24,PATCOPY),17);
    check(NtGdiPatBlt(dc,0x7fffffff,0,0x7fffffff,4,WHITENESS),18);
    check(!NtGdiPatBlt(dc,0,0,-1,1,PATCOPY),19);
    // Non-square, bottom-up source verifies stride, orientation and clipped copies.
    void *sourceBits=0;HBITMAP source=dib(other,3,2,&sourceBits);check(source&&sourceBits,20);
    HGDIOBJ oldSource=NtGdiSelectBitmap(other,source);check(oldSource!=0,21);
    DWORD *src=sourceBits;src[0]=0x000000ff;src[1]=0x000000ff;src[2]=0x000000ff;
    src[3]=0x00ff0000;src[4]=0x0000ff00;src[5]=0x00ffffff;
    check(NtGdiBitBlt(dc,300,4,3,2,other,0,0,SRCCOPY,0,0),22);
    check(NtGdiBitBlt(dc,301,8,2,2,dc,300,4,SRCCOPY,0,0),23);
    DWORD *dst=pixels;
    check(dst[4*320+300]==0xff0000&&dst[5*320+300]==0xff,24);
    check(dst[8*320+301]==0xff0000&&dst[9*320+301]==0xff,25);
    check(dst[16*320]==0xb0f040&&dst[0]==0x102030,26);
    check(NtGdiSelectBitmap(other,oldSource)==source,27);
    check(NtGdiDeleteObjectApp(source)&&!NtGdiDeleteObjectApp(source),28);
    check(NtGdiDeleteObjectApp(other),29);
#ifdef WC_GRAPHICS_UNKNOWN
    NtGdiGetDeviceCaps(dc,8);
#endif
#ifndef WC_GRAPHICS_NO_FLUSH
    check(NtGdiFlush(),30);
#endif
    check(NtGdiSelectBitmap(dc,old)==bitmap,31);check(NtGdiSelectBrush(dc,oldBrush)==lime,32);
    check(NtGdiDeleteObjectApp(bitmap)&&NtGdiDeleteObjectApp(dark)&&NtGdiDeleteObjectApp(lime),33);
    check(NtGdiDeleteObjectApp(dc)&&!NtGdiDeleteObjectApp(dc),34);
#ifdef WC_GRAPHICS_WRONG_EXIT
    ExitProcess(0);
#endif
    ExitProcess(42);
}
