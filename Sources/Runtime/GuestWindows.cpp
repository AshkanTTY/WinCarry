#include "GuestNT.h"
#include <cstring>
#include <algorithm>

namespace wincarry {
namespace {
template<class T>T read(uint64_t at){T value;std::memcpy(&value,reinterpret_cast<void *>(at),sizeof(value));return value;}
template<class T>void write(uint64_t at,const T &value){std::memcpy(reinterpret_cast<void *>(at),&value,sizeof(value));}
bool executeProtection(uint32_t value){return value==0x10||value==0x20||value==0x40||value==0x80;}
constexpr uint32_t bad=0xc0000005;
}
bool GuestNT::callbackExecutable(uint64_t address) const {
    if(!guestAccess(address,1,false))return false;
    for(const auto &[base,image]:registeredImages)if(address>=base&&address-base<image.size) {
        auto index=(address-base)/4096;return index<image.protections.size()&&executeProtection(image.protections[index]);
    }
    uint64_t base=0,size=0;uint32_t state=0,protection=0;
    if(!memory.query(address,base,size,state,protection)||state!=0x1000)return false;
    imageQuery(address,base,size,protection);return executeProtection(protection);
}
bool GuestNT::readWindowString(uint64_t unicode,std::u16string &result) const {
    if(!guestAccess(unicode,16,false))return false;
    uint16_t length=read<uint16_t>(unicode),maximum=read<uint16_t>(unicode+2);
    uint64_t data=read<uint64_t>(unicode+8);
    if(!length||length>256||length%2||length>maximum||!guestAccess(data,length,false))return false;
    result.resize(length/2);std::memcpy(result.data(),reinterpret_cast<void *>(data),length);
    return std::none_of(result.begin(),result.end(),[](auto c){return !c;});
}
void GuestNT::destroyWindowStorage(uint32_t id) {
    auto found=userWindows.find(id);if(found==userWindows.end())return;
    auto &window=found->second;
    if(focusedWindow==id)focusedWindow=0;if(capturedWindow==id)capturedWindow=0;if(inputRoot==id)inputRoot=0;
    if(window.dc)dcs.erase(window.dc);
    if(auto bitmap=bitmaps.find(window.bitmap);bitmap!=bitmaps.end()) {
        uint64_t base=reinterpret_cast<uint64_t>(bitmap->second.raster.pixels),zero=0;
        bitmapBytes-=bitmap->second.raster.bytes();memory.release(base,zero,0x8000);bitmaps.erase(bitmap);
    }
    uint64_t zero=0;memory.release(window.payload,zero,0x8000);
    std::erase_if(messages,[&](const auto &message){return message.window==id;});userWindows.erase(found);
}
void GuestNT::redirectWindowCallback(const WindowCallback &callback,bool call,uint64_t result) {
    if(!guestAccess(callback.stack,8,false)||callback.stack<256||!guestAccess(callback.stack-256,256,true))throw std::runtime_error("Invalid window callback stack");
    auto window=userWindows.find(callback.window);
    if(call&&(window==userWindows.end()||!callbackExecutable(window->second.procedure)))throw std::runtime_error("Invalid window callback procedure");
    if(call){if(windowCallbacks>=512)throw std::runtime_error("Window callback budget exceeded");++windowCallbacks;}
    if(call&&!windowCallbackGateway) {
        uint64_t size=GuestMemory::page;
        if(memory.allocate(windowCallbackGateway,size,0x3000,0x40)||names.size()>=gatewayLimit)throw std::runtime_error("Window callback gateway unavailable");
        names.push_back("WinCarryWindowCallback");uint32_t number=uint32_t(names.size());
        uint8_t gate[]={0x4c,0x8b,0xd1,0xb8,0,0,0,0,0x0f,0x05,0x49,0xbb,0,0,0,0,0,0,0,0,0x41,0xff,0x23,0xc3};
        returnTargets[number-1]=resumeTargets[number-1]=windowCallbackGateway+23;
        uint64_t cell=reinterpret_cast<uint64_t>(&returnTargets[number-1]);
        std::memcpy(gate+4,&number,4);std::memcpy(gate+12,&cell,8);std::memcpy(reinterpret_cast<void *>(windowCallbackGateway),gate,sizeof(gate));
        queueCodeChange(windowCallbackGateway,size);
    }
    std::vector<uint8_t> code;
    auto emit=[&](std::initializer_list<uint8_t> bytes){code.insert(code.end(),bytes);};
    auto immediate=[&](uint64_t value){for(unsigned i=0;i<8;++i)code.push_back(uint8_t(value>>(8*i)));};
    emit({0x48,0xbc});immediate(callback.stack); // Restore only this guest call's stack.
    if(call) {
        emit({0x48,0x83,0xec,0x28,0x48,0xb9});immediate(callback.window);
        emit({0x48,0xba});immediate(callback.message);emit({0x49,0xb8});immediate(callback.wp);emit({0x49,0xb9});immediate(callback.lp);
        emit({0x48,0xb8});immediate(window->second.procedure);emit({0xff,0xd0,0x48,0x83,0xc4,0x28});
        emit({0x48,0x89,0xc2,0x48,0xb9});immediate(callback.token); // Callback LRESULT -> RDX.
        emit({0x48,0xb8});immediate(windowCallbackGateway);emit({0x48,0x83,0xec,0x28,0xff,0xd0,0xf4});
    } else {emit({0x48,0xb8});immediate(result);emit({0xc3});}
    uint64_t base=0,size=GuestMemory::page;if(memory.allocate(base,size,0x3000,0x40))throw std::runtime_error("Window continuation allocation failed");
    std::memcpy(reinterpret_cast<void *>(base),code.data(),code.size());queueCodeChange(base,size);returnTargets[activeGateway]=base;
}
uint32_t GuestNT::beginWindowCallback(uint32_t window,uint32_t phase,uint32_t message,uint64_t wp,uint64_t lp,uint64_t stack) {
    if(callbacks.size()>=16||windowCallbacks>=512)return stopAt("Window callback budget exceeded");
    callbacks.push_back({nextCallback++,stack,window,phase,message,wp,lp});
    redirectWindowCallback(callbacks.back(),true);return 0;
}
uint32_t GuestNT::windowService(const std::string &name,const uint64_t *r) {
    auto arg=[&](unsigned index,uint64_t &value){
        if(index<4){const unsigned regs[]={10,2,8,9};value=r[regs[index]];return true;}
        if(r[4]>UINT64_MAX-40-8*(index-4))return false;
        uint64_t at=r[4]+40+8*(index-4);if(!guestAccess(at,8,false))return false;value=read<uint64_t>(at);return true;
    };
    auto lastError=[&](uint32_t error){if(guestAccess(teb+0x68,4,true))write(teb+0x68,error);return 0u;};
    auto window=userWindows.find(uint32_t(r[10]));
    if(r[10]>UINT32_MAX)window=userWindows.end();
    if(name=="WinCarryWindowCallback") {
        if(callbacks.empty()||r[10]!=callbacks.back().token||r[4]!=callbacks.back().stack-48)return stopAt("Invalid window callback return");
        auto callback=callbacks.back();auto found=userWindows.find(callback.window);
        if(callback.phase==7||callback.phase==8||callback.phase==9) {
            if(callback.phase==7&&callback.nextWindow&&userWindows.contains(callback.nextWindow)) {
                callbacks.back().window=callback.nextWindow;callbacks.back().phase=8;callbacks.back().message=7;
                callbacks.back().wp=callback.result;callbacks.back().lp=0;redirectWindowCallback(callbacks.back(),true);return 0;
            }
            callbacks.pop_back();redirectWindowCallback(callback,false,callback.result);return 0;
        }
        // A window procedure may synchronously destroy its own window. Its
        // outer dispatch still has to return to Wine after the nested destroy.
        if(callback.phase==4){callbacks.pop_back();redirectWindowCallback(callback,false,r[2]);return 0;}
        if(found==userWindows.end())return stopAt("Window disappeared during callback");
        if(callback.phase==0&&r[2]) {callbacks.back().phase=1;callbacks.back().message=1;redirectWindowCallback(callbacks.back(),true);return 0;}
        if(callback.phase==0||(callback.phase==1&&int64_t(r[2])==-1)) {
            found->second.destroying=true;callbacks.back().phase=callback.phase==0?5:6;
            callbacks.back().message=callback.phase==0?0x82:2;callbacks.back().wp=callbacks.back().lp=0;
            redirectWindowCallback(callbacks.back(),true);return 0;
        }
        if(callback.phase==6){callbacks.back().phase=5;callbacks.back().message=0x82;redirectWindowCallback(callbacks.back(),true);return 0;}
        if(callback.phase==5){destroyWindowStorage(callback.window);callbacks.pop_back();redirectWindowCallback(callback,false,0);return 0;}
        if(callback.phase==1){found->second.creating=false;++windowsCreated;callbacks.pop_back();redirectWindowCallback(callback,false,callback.window);return 0;}
        if(callback.phase==2){callbacks.back().phase=3;callbacks.back().message=0x82;redirectWindowCallback(callbacks.back(),true);return 0;}
        if(callback.phase==3){destroyWindowStorage(callback.window);++windowsDestroyed;
            if(callback.destroyRoot&&callback.window!=callback.destroyRoot&&userWindows.contains(callback.destroyRoot)) {
                uint32_t next=callback.destroyRoot;
                for(unsigned depth=0;depth<16;++depth){uint32_t child=0;for(const auto &[id,w]:userWindows)if(w.parent==next){child=id;break;}if(!child)break;next=child;}
                userWindows.at(next).destroying=true;callbacks.back().window=next;callbacks.back().phase=2;callbacks.back().message=2;
                redirectWindowCallback(callbacks.back(),true);return 0;
            }
            callbacks.pop_back();redirectWindowCallback(callback,false,1);return 0;}
        callbacks.pop_back();redirectWindowCallback(callback,false,r[2]);return 0;
    }
    if(name=="NtUserInitializeClientPfnArrays") {
        if(!guestAccess(r[10],17*8,false)||!guestAccess(r[2],17*8,false)||!guestAccess(r[8],11*8,false)||!guestAccess(r[9],64,false))return bad;
        for(uint64_t table:{r[10],r[2]})for(unsigned i=0;i<17;++i){uint64_t fn=read<uint64_t>(table+8*i);if(fn&&!callbackExecutable(fn))return bad;}
        userInitialized=true;return 0;
    }
    if(name=="NtUserGetSystemDpiForProcess")return (!r[10]||r[10]==UINT64_MAX)?96:0;
    if(name=="NtUserGetProcessDpiAwarenessContext")return (!r[10]||r[10]==UINT64_MAX)?0x6010:0;
    if(name=="NtUserGetThreadState") {
        switch(uint32_t(r[10])){case 0:return focusedWindow;case 1:return inputRoot;case 2:return capturedWindow;
        case 5:return std::any_of(messages.begin(),messages.end(),[](const auto &m){return m.message>=0x100&&m.message<=0x20e;});
        default:return stopAt("NtUserGetThreadState(class="+std::to_string(uint32_t(r[10]))+")");}
    }
    if(name=="NtUserGetKeyState"||name=="NtUserGetAsyncKeyState")return r[10]<256?(keyStates[r[10]]&0x80?0x8000:0):0;
    if(name=="NtUserSetFocus") {
        uint32_t next=uint32_t(r[10]),old=focusedWindow;if(r[10]>UINT32_MAX||(next&&(window==userWindows.end()||!window->second.visible)))return lastError(1400);
        for(uint32_t ancestor=next;ancestor;) {const auto &value=userWindows.at(ancestor);if(!value.visible||value.destroying)return lastError(1400);ancestor=value.parent;}
        if(next==old)return old;focusedWindow=next;
        uint32_t first=old?old:next;if(!first)return 0;
        uint32_t status=beginWindowCallback(first,old?7:8,old?8:7,old?next:old,0,r[4]);
        if(status)return status;
        callbacks.back().nextWindow=next;callbacks.back().result=old;return status;
    }
    if(name=="NtUserSetCapture"||name=="NtUserReleaseCapture") {
        uint32_t next=name=="NtUserReleaseCapture"?0:uint32_t(r[10]),old=capturedWindow;
        if(next&&(r[10]>UINT32_MAX||window==userWindows.end()))return lastError(1400);
        capturedWindow=next;uint32_t result=name=="NtUserReleaseCapture"?1:old;
        if(old&&old!=next&&userWindows.contains(old)){auto status=beginWindowCallback(old,9,0x215,0,next,r[4]);if(status)return status;callbacks.back().result=result;return status;}
        return result;
    }
    if(name=="NtUserRegisterClassExWOW") {
        uint64_t fifth,ansi,seventh;
        if(!arg(4,fifth)||!arg(5,ansi)||!arg(6,seventh)||!guestAccess(r[10],80,false))return 0;
        auto wc=read<WindowClassABI>(r[10]);std::u16string className;
        if(!userInitialized||wc.size!=80||!callbackExecutable(wc.procedure)||!readWindowString(r[2],className))return lastError(87);
        if(uint32_t(ansi)||uint32_t(fifth)||seventh||wc.style||wc.classExtra||wc.windowExtra||wc.menu||wc.icon||wc.smallIcon||wc.cursor||wc.background)return stopAt("NtUserRegisterClassExWOW unsupported class options");
        for(auto &c:className){if(c>127)return stopAt("NtUserRegisterClassExWOW non-ASCII class name unsupported");if(c>=u'A'&&c<=u'Z')c+=32;}
        for(const auto &[atom,item]:userClasses)if(item.name==className&&item.abi.instance==wc.instance)return lastError(1410);
        if(userClasses.size()>=32||nextClass==0xffff)return lastError(8);
        auto atom=nextClass++;userClasses.emplace(atom,UserClass{wc,std::move(className),atom});return atom;
    }
    auto findClass=[&](uint64_t namePointer,uint64_t instance)->UserClass * {
        if(!guestAccess(namePointer,16,false))return nullptr;
        uint64_t buffer=read<uint64_t>(namePointer+8);
        if(buffer<65536){auto it=userClasses.find(uint16_t(buffer));return it!=userClasses.end()&&(!instance||it->second.abi.instance==instance)?&it->second:nullptr;}
        std::u16string text;if(!readWindowString(namePointer,text))return nullptr;
        for(auto &c:text)if(c>=u'A'&&c<=u'Z')c+=32;
        for(auto &[atom,item]:userClasses)if(item.name==text&&(!instance||item.abi.instance==instance))return &item;
        return nullptr;
    };
    if(name=="NtUserGetClassInfoEx") {
        uint64_t ansi;if(!arg(4,ansi))return 0;
        if(uint32_t(ansi))return stopAt("NtUserGetClassInfoEx ANSI unsupported");
        if(!guestAccess(r[8],80,true))return 0;
        auto item=findClass(r[2],r[10]);if(!item)return lastError(1411);
        write(r[8],item->abi);if(r[9]){if(!guestAccess(r[9],8,true))return 0;write<uint64_t>(r[9],0);}
        return item->atom;
    }
    if(name=="NtUserUnregisterClass") {
        auto item=findClass(r[10],r[2]);if(!item)return lastError(1411);
        for(const auto &[id,value]:userWindows)if(value.atom==item->atom)return lastError(1412);
        if(!guestAccess(r[8],24,true))return 0;std::memset(reinterpret_cast<void *>(r[8]),0,24);
        userClasses.erase(item->atom);return 1;
    }
    if(name=="NtUserCreateWindowEx") {
        uint64_t a[17];for(unsigned i=0;i<17;++i)if(!arg(i,a[i]))return 0;
        auto item=findClass(a[1],a[11]);if(!item)return lastError(1407);
        int32_t width=int32_t(a[7]),height=int32_t(a[8]);
        uint32_t style=uint32_t(a[4]);bool child=(style&0x40000000u)!=0;
        uint32_t parent=uint32_t(a[9]);
        if(child&&(a[9]>UINT32_MAX||!userWindows.contains(parent)||userWindows.at(parent).destroying))return lastError(1400);
        if(uint32_t(a[0])||a[2]||(style&~0x14000000u)!=(child?0x40000000u:0x80000000u)||(!child&&(a[9]||a[10]))||(child&&a[10]>65535)||uint32_t(a[13])||uint32_t(a[16])) {
#ifdef WINCARRY_HOST_SMOKE
            for(unsigned i=0;i<17;++i)std::fprintf(stderr,"window arg %u = %llx\n",i,(unsigned long long)a[i]);
#endif
            return stopAt("NtUserCreateWindowEx unsupported window options");
        }
        if(width<1||height<1||width>1024||height>1024||userWindows.size()>=16||int32_t(a[5])<-4096||int32_t(a[5])>4096||int32_t(a[6])<-4096||int32_t(a[6])>4096)return lastError(87);
        std::u16string title;if(!readWindowString(a[3],title))return lastError(87);
        uint64_t payload=0,payloadSize=GuestMemory::page;if(memory.allocate(payload,payloadSize,0x3000,4))return lastError(8);
        std::memcpy(reinterpret_cast<void *>(payload+256),title.data(),title.size()*2);
        std::memcpy(reinterpret_cast<void *>(payload+1024),item->name.data(),item->name.size()*2);
        WindowCreate create{a[12],a[14],a[10],a[9],height,width,int32_t(a[6]),int32_t(a[5]),style,0,payload+256,payload+1024,uint32_t(a[0])};write(payload,create);
        uint32_t id=0x40000000|nextWindow++;
        userWindows.emplace(id,UserWindow{item->atom,item->abi.procedure,item->abi.instance,payload,payloadSize,uint32_t(width),uint32_t(height)});
        auto &value=userWindows.at(id);value.parent=child?parent:0;value.x=int32_t(a[5]);value.y=int32_t(a[6]);value.visible=(style&0x10000000u)!=0;value.title=title;
        if(!child)inputRoot=id;
        return beginWindowCallback(id,0,0x81,0,payload,r[4]);
    }
    if(name=="NtUserIsWindow")return window!=userWindows.end();
    if(name=="NtUserCallHwnd") {
        switch(uint32_t(r[2])) {
        case 10:case 11:case 12:return window!=userWindows.end();
        case 13:{uint32_t id=uint32_t(r[10]);for(unsigned depth=0;id&&depth<16;++depth){auto it=userWindows.find(id);if(it==userWindows.end()||!it->second.visible)return 0;id=it->second.parent;}return window!=userWindows.end();}
        case 2:return window!=userWindows.end()?96:0;
        case 5:return window!=userWindows.end()?window->second.parent:0;
        case 6:return window!=userWindows.end()?0x6010:0;
        default:return stopAt("NtUserCallHwnd(code="+std::to_string(uint32_t(r[2]))+")");
        }
    }
    if(name=="NtUserCallHwndParam") {
        if(window==userWindows.end())return lastError(1400);
        uint32_t code=uint32_t(r[8]);int32_t x=0,y=0;uint32_t root=0;windowOrigin(uint32_t(r[10]),x,y,root);
        if(code==13||code==14) {
            if(!guestAccess(r[2],16,false))return 0;uint64_t output=read<uint64_t>(r[2]);if(!guestAccess(output,16,true))return 0;
            uint32_t dpi=read<uint32_t>(r[2]+8);if(dpi&&dpi!=96)return stopAt("Window rectangle DPI scaling unsupported");
            int32_t rect[]={code==14?0:x,code==14?0:y,code==14?int32_t(window->second.width):x+int32_t(window->second.width),code==14?int32_t(window->second.height):y+int32_t(window->second.height)};
            std::memcpy(reinterpret_cast<void *>(output),rect,16);return 1;
        }
        if(code==0||code==23){if(!guestAccess(r[2],8,true))return 0;int32_t sign=code==0?1:-1;
            int64_t px=int64_t(read<int32_t>(r[2]))+sign*int64_t(x),py=int64_t(read<int32_t>(r[2]+4))+sign*int64_t(y);
            if(px<INT32_MIN||px>INT32_MAX||py<INT32_MIN||py>INT32_MAX)return lastError(87);
            write<int32_t>(r[2],int32_t(px));write<int32_t>(r[2]+4,int32_t(py));return 1;}
        if(code==17){if(r[2]){if(!guestAccess(r[2],4,true))return 0;write<uint32_t>(r[2],uint32_t(pid));}return uint32_t(tid);}
        return stopAt("NtUserCallHwndParam(code="+std::to_string(code)+")");
    }
    if(name=="NtUserShowWindow") {
        if(window==userWindows.end())return lastError(1400);
        if(r[2]!=0&&r[2]!=5)return stopAt("NtUserShowWindow command unsupported");
        bool previous=window->second.visible;window->second.visible=r[2]!=0;return previous;
    }
    if(name=="NtUserPostMessage") {
        if(window==userWindows.end()||window->second.creating||window->second.destroying)return lastError(1400);
        if(uint32_t(r[2])<0x8000)return stopAt("NtUserPostMessage marshalled system message unsupported");
        if(messages.size()>=256)return lastError(8);
        messages.push_back({r[10],uint32_t(r[2]),0,r[8],r[9]});return 1;
    }
    if(name=="NtUserPostQuitMessage") {if(messages.size()>=256)return lastError(8);messages.push_back({0,0x12,0,r[10],0});return 0;}
    if(name=="NtUserInvalidateRect") {
        if(window==userWindows.end())return lastError(1400);
        if(r[2]||r[8])return stopAt("NtUserInvalidateRect partial/erase unsupported");
        if(std::none_of(messages.begin(),messages.end(),[&](const auto &m){return m.window==r[10]&&m.message==15;})) {
            if(messages.size()>=256)return lastError(8);messages.push_back({r[10],15,0,0,0});
        }
        return 1;
    }
    if(name=="NtUserGetMessage"||name=="NtUserPeekMessage") {
        if(!guestAccess(r[10],48,true))return stopAt("NtUserGetMessage invalid output");
        bool peek=name=="NtUserPeekMessage";uint64_t flags=1;if(peek&&!arg(4,flags))return 0;
        if(uint32_t(flags)&~1u)return stopAt("NtUserPeekMessage flags unsupported");
        if(r[2]>UINT32_MAX||(r[2]&&!userWindows.contains(uint32_t(r[2])))){lastError(1400);return peek?0:0xffffffffu;}
        uint32_t first=uint32_t(r[8]),last=uint32_t(r[9]);if(first>65535||last>65535||((first||last)&&first>last)){lastError(87);return peek?0:0xffffffffu;}
        for(unsigned attempt=0;attempt<256;++attempt) {
            auto found=std::find_if(messages.begin(),messages.end(),[&](const auto &m){
                if(m.message==0x12)return true;
                if((first||last)&&(m.message<first||m.message>last))return false;
                if(!r[2])return true;uint32_t id=uint32_t(m.window);
                for(unsigned depth=0;id&&depth<16;++depth){if(id==r[2])return true;auto it=userWindows.find(id);if(it==userWindows.end())break;id=it->second.parent;}return false;
            });
            if(found!=messages.end()){auto message=*found;if(!peek||(uint32_t(flags)&1))messages.erase(found);
#ifdef WINCARRY_HOST_SMOKE
                std::fprintf(stderr,"[WinCarry-Message] hwnd=%llx msg=%x wp=%llx\n",(unsigned long long)message.window,message.message,(unsigned long long)message.wp);
#endif
                write(r[10],message);return peek||message.message!=0x12;}
            // A filtered nonblocking query must not drain unrelated native
            // input ahead of the guest's mouse/focus dispatch. An unfiltered
            // poll admits at most one event before returning to the caller.
            if(peek&&(r[2]||first||last||attempt))return 0;
            if(!inputChannel){if(peek)return 0;return stopAt("NtUserGetMessage external-input wait unsupported");}
            if(!receiveInput(!peek))return 0;
        }
        return stopAt("Input filter message budget exceeded");
    }
    if(name=="NtUserTranslateMessage") {
        if(!guestAccess(r[10],48,false))return 0;
        uint32_t message=read<uint32_t>(r[10]+8);if(message>=0x100&&message<=0x109&&read<uint32_t>(r[10]+44)!=0x5743494e)return stopAt("NtUserTranslateMessage keyboard translation unsupported");
        return 0;
    }
    if(name=="NtUserMessageCall") {
        uint64_t output,type,ansi;if(!arg(4,output)||!arg(5,type)||!arg(6,ansi))return 0;
        if(uint32_t(type)==0x3002) {
            if(!r[8]||r[8]>4096||!guestAccess(output,r[8],true))return 0;
            char text[24];std::snprintf(text,sizeof(text),"WM_%08x",uint32_t(r[2]));
            auto length=std::min<size_t>(std::strlen(text),size_t(r[8]-1));
            std::memcpy(reinterpret_cast<void *>(output),text,length);write<uint8_t>(output+length,0);return 0;
        }
        if(uint32_t(type)==0x303||uint32_t(type)==0x304) {
            std::fprintf(stderr,"[WinCarry-Window] %s hwnd=%llx msg=%x\n",uint32_t(type)==0x303?"enter":"exit",(unsigned long long)r[10],uint32_t(r[2]));return 0;
        }
        if(uint32_t(type)!=0x3001&&uint32_t(type)!=0x2b1)return stopAt("NtUserMessageCall(type="+std::to_string(uint32_t(type))+")");
        if(uint32_t(ansi))return stopAt("NtUserMessageCall ANSI unsupported");
        if(window==userWindows.end()||!guestAccess(output,72,true))return 0;
        WindowDispatch params{window->second.procedure,r[10],uint32_t(r[2]),0,r[8],r[9]};params.dpi=0x6010;params.procW=params.function;
        write(output,params);return uint32_t(type)==0x3001;
    }
    if(name=="NtUserDispatchMessage") {
        if(!guestAccess(r[10],48,false))return 0;auto message=read<WindowMessage>(r[10]);
        if(!userWindows.contains(uint32_t(message.window))||message.window>UINT32_MAX)return 0;
        return beginWindowCallback(uint32_t(message.window),4,message.message,message.wp,message.lp,r[4]);
    }
    if(name=="NtUserBeginPaint") {
        if(window==userWindows.end()||!guestAccess(r[2],72,true)||window->second.painting)return 0;
        auto &value=window->second;
        if(!value.bitmap) {
            uint64_t bytes=uint64_t(value.width)*value.height*4,base=0,size=bytes;
            if(bytes>16*1024*1024-bitmapBytes||bitmaps.size()>=64||dcs.size()>=64||nextGraphics>=0xffff00||memory.allocate(base,size,0x3000,4))return 0;
            value.bitmap=0x31000000|nextGraphics++;value.dc=0x30000000|nextGraphics++;
            bitmaps.emplace(value.bitmap,Bitmap{SoftwareRaster{value.width,value.height,false,reinterpret_cast<uint8_t *>(base)},size});bitmapBytes+=bytes;
            dcs.emplace(value.dc,MemoryDC{value.bitmap,0x32fffffe,uint32_t(r[10])});
        }
        WindowPaint paint;paint.dc=value.dc;paint.right=int32_t(value.width);paint.bottom=int32_t(value.height);
        write(r[2],paint);value.painting=true;return value.dc;
    }
    if(name=="NtUserEndPaint") {
        if(window==userWindows.end()||!guestAccess(r[2],72,false))return 0;auto &value=window->second;
        if(!value.painting||read<uint64_t>(r[2])!=value.dc)return 0;
        auto &surface=bitmaps.at(value.bitmap).raster;
        if(!guestAccess(reinterpret_cast<uint64_t>(surface.pixels),surface.bytes(),false))return 0;
        if(value.visible)presentWindow(uint32_t(r[10]));
        value.painting=false;return 1;
    }
    if(name=="NtUserDestroyWindow") {
        if(window==userWindows.end()||window->second.creating||window->second.destroying)return lastError(1400);
        uint32_t root=uint32_t(r[10]),leaf=root;window->second.destroying=true;
        for(unsigned depth=0;depth<16;++depth){uint32_t child=0;for(const auto &[id,w]:userWindows)if(w.parent==leaf){child=id;break;}if(!child)break;leaf=child;}
        userWindows.at(leaf).destroying=true;auto status=beginWindowCallback(leaf,2,2,0,0,r[4]);if(status)return status;callbacks.back().destroyRoot=root;return status;
    }
    return stopAt(name);
}
}
