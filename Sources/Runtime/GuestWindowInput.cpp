#include "GuestNT.h"
#include <algorithm>
#include <cstring>
namespace wincarry {
bool GuestNT::windowOrigin(uint32_t id,int32_t &x,int32_t &y,uint32_t &root) const {
    int64_t ox=0,oy=0;
    for(unsigned depth=0;depth<16;++depth) {
        auto it=userWindows.find(id);if(it==userWindows.end())return false;
        ox+=it->second.x;oy+=it->second.y;
        if(!it->second.parent){if(ox<INT32_MIN||ox>INT32_MAX||oy<INT32_MIN||oy>INT32_MAX)return false;x=int32_t(ox);y=int32_t(oy);root=id;return true;}
        id=it->second.parent;
    }
    return false;
}
std::vector<uint32_t> GuestNT::windowOrder(uint32_t root) const {
    std::vector<uint32_t> result;
    auto visit=[&](auto &&self,uint32_t id,unsigned depth)->void {
        if(depth>=16||!userWindows.contains(id))return;result.push_back(id);
        for(const auto &[child,value]:userWindows)if(value.parent==id)self(self,child,depth+1);
    };
    visit(visit,root,0);return result;
}
uint32_t GuestNT::hitWindow(uint32_t root,int32_t x,int32_t y) const {
    auto order=windowOrder(root);
    for(auto it=order.rbegin();it!=order.rend();++it) {
        uint32_t id=*it,ancestor=id;bool hit=true;
        for(unsigned depth=0;depth<16;++depth) {
            auto value=userWindows.find(ancestor);int32_t ox=0,oy=0;uint32_t top=0;
            if(value==userWindows.end()||!value->second.visible||!windowOrigin(ancestor,ox,oy,top)||top!=root||
               x<ox||y<oy||int64_t(x)>=int64_t(ox)+value->second.width||int64_t(y)>=int64_t(oy)+value->second.height){hit=false;break;}
            if(!value->second.parent)break;ancestor=value->second.parent;
            if(depth==15)hit=false;
        }
        if(hit)return id;
    }
    return 0;
}
void GuestNT::presentWindow(uint32_t id) {
    int32_t originX=0,originY=0;uint32_t root=0;
    if(!windowOrigin(id,originX,originY,root))return;
    auto top=userWindows.find(root);if(top==userWindows.end()||!top->second.visible||!top->second.bitmap)return;
    auto &base=bitmaps.at(top->second.bitmap).raster;
    if(!guestAccess(reinterpret_cast<uint64_t>(base.pixels),base.bytes(),false))throw std::runtime_error("Invalid root surface");
    graphicsFrame=base.snapshot();int32_t rootX=0,rootY=0;uint32_t unused=0;windowOrigin(root,rootX,rootY,unused);
    for(auto child:windowOrder(root)) {
        const auto &window=userWindows.at(child);
        if(child==root||!window.visible||!window.bitmap)continue;
        int32_t x=0,y=0;uint32_t owner=0;if(!windowOrigin(child,x,y,owner)||owner!=root)continue;
        int64_t left=std::max<int64_t>(rootX,x),topY=std::max<int64_t>(rootY,y);
        int64_t right=std::min<int64_t>(int64_t(rootX)+base.width,int64_t(x)+window.width);
        int64_t bottom=std::min<int64_t>(int64_t(rootY)+base.height,int64_t(y)+window.height);
        bool visible=true;uint32_t ancestor=window.parent;
        for(unsigned depth=0;ancestor&&depth<16;++depth) {
            const auto &parent=userWindows.at(ancestor);int32_t px=0,py=0;uint32_t pr=0;windowOrigin(ancestor,px,py,pr);
            if(!parent.visible){visible=false;break;}
            left=std::max<int64_t>(left,px);topY=std::max<int64_t>(topY,py);
            right=std::min<int64_t>(right,int64_t(px)+parent.width);bottom=std::min<int64_t>(bottom,int64_t(py)+parent.height);ancestor=parent.parent;
        }
        if(!visible||right<=left||bottom<=topY)continue;
        const auto &surface=bitmaps.at(window.bitmap).raster;
        if(!guestAccess(reinterpret_cast<uint64_t>(surface.pixels),surface.bytes(),false))throw std::runtime_error("Invalid child surface");
        for(int64_t row=topY;row<bottom;++row)for(int64_t col=left;col<right;++col) {
            auto target=graphicsFrame.data()+((row-rootY)*base.width+col-rootX)*4;
            std::memcpy(target,surface.at(uint32_t(col-x),uint32_t(row-y)),4);target[3]=255;
        }
    }
    graphicsWidth=base.width;graphicsHeight=base.height;++windowPresents;
    if(frameSink)frameSink(graphicsFrame.data(),graphicsWidth,graphicsHeight,frameSinkContext);
}
bool GuestNT::receiveInput(bool waiting) {
    if(!inputChannel)return false;
    WCInputEvent event{};int status=wc_input_wait(inputChannel,&event,waiting?30000:0);
    if(status<0){stopAt("Window input cancelled");return false;}
    if(!status){if(waiting)stopAt("Window input timed out");return false;}
    if(messages.size()>=256){stopAt("Window input message queue full");return false;}
    auto root=userWindows.find(inputRoot);if(root==userWindows.end())return false;
    uint32_t target=focusedWindow?focusedWindow:inputRoot,message=0;uint64_t wp=0,lp=0;
    if(event.kind<=3){pointerX=event.x;pointerY=event.y;}
    int64_t sx=int64_t(pointerX)+root->second.x,sy=int64_t(pointerY)+root->second.y;
    if(sx<INT32_MIN||sx>INT32_MAX||sy<INT32_MIN||sy>INT32_MAX){stopAt("Window input coordinate range unsupported");return false;}
    int32_t screenX=int32_t(sx),screenY=int32_t(sy);
    if(event.kind<=3) {
        target=capturedWindow?capturedWindow:hitWindow(inputRoot,screenX,screenY);if(!target)return true;
        int32_t x=0,y=0;uint32_t owner=0;if(!windowOrigin(target,x,y,owner))return false;
        if(event.kind==2)pointerDown=true;else if(event.kind==3)pointerDown=false;
        message=event.kind==1?0x200:event.kind==2?0x201:0x202;wp=pointerDown?1:0;
        int64_t localX=int64_t(screenX)-x,localY=int64_t(screenY)-y;
        if(localX<INT16_MIN||localX>INT16_MAX||localY<INT16_MIN||localY>INT16_MAX){stopAt("Window input local coordinate range unsupported");return false;}
        lp=uint16_t(localX)|(uint64_t(uint16_t(localY))<<16);
    } else if(event.kind==4){message=0x102;wp=event.value;lp=1;}
    else {message=event.kind==5?0x100:0x101;wp=event.value;keyStates[event.value]=event.kind==5?0x80:0;lp=event.kind==5?1:0xc0000001u;}
    if(!userWindows.contains(target))return true;
#ifdef WINCARRY_HOST_SMOKE
    std::fprintf(stderr,"[WinCarry-Input] kind=%u target=%x focus=%x message=%x\n",event.kind,target,focusedWindow,message);
#endif
    messages.push_back({target,message,0,wp,lp,0,screenX,screenY,0x5743494e});++inputMessages;return true;
}
}
