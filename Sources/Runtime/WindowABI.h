#pragma once
#include <cstdint>
namespace wincarry {
// Pinned Wine AMD64 ABI. The Windows fixture checks these sizes independently.
struct WindowClassABI {uint32_t size,style;uint64_t procedure;int32_t classExtra,windowExtra;uint64_t instance,icon,cursor,background,menu,name,smallIcon;};
struct WindowMessage {uint64_t window;uint32_t message,padding=0;uint64_t wp,lp;uint32_t time=0;int32_t x=0,y=0;uint32_t privateData=0;};
struct WindowPaint {uint64_t dc=0;uint32_t erase=0;int32_t left=0,top=0,right=0,bottom=0;uint32_t restore=0,incremental=0;uint8_t reserved[32]{};};
struct WindowCreate {uint64_t parameter,instance,menu,parent;int32_t height,width,y,x;uint32_t style,padding=0;uint64_t name,className;uint32_t extended,padding2=0;};
struct WindowDispatch {uint64_t function,window;uint32_t message,padding=0;uint64_t wp,lp;uint32_t ansi=0,destinationAnsi=0,mapping=2,dpi=0x10;uint64_t procA=0,procW=0;};
static_assert(sizeof(WindowClassABI)==80&&sizeof(WindowMessage)==48&&sizeof(WindowPaint)==72&&sizeof(WindowCreate)==80&&sizeof(WindowDispatch)==72);
}
