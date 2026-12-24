#include "v2.h"
#include "leader_runtime.h"
#include "markup.h"
#include "dynamic_names.h"

namespace v2 {
// Addresses in this translation unit refer exclusively to the verified 3.04 CN image.
struct Registers {
    Ptr di,si,bp,sp,bx,dx,cx,ax,flags,pc;
    Ptr stack() const {return sp+8;} // before CALL and PUSHFD
    Ptr& local(unsigned offset) const {return at(stack()+offset);}
    void jump(Ptr va){pc=addr(va);}
};
static_assert(sizeof(Registers)==40);
static string_view engineText(Ptr s){
    auto n=at(s+16);
    auto cap=at(s+20);
    if(!n || cap<n || n>0x100000) return {};
    return {(const char*)(cap>=16?at(s):s),n};
}
static Color readTag(string_view text,size_t i){
    return i<text.size()?color(text.substr(i)):Color{};
}
static void traceColor(Ptr site,Color c){
    static std::atomic<unsigned> count=0;
    if(c.length && count.load()<20 && count.fetch_add(1)<20)
        log("native RGB %06X at %06X",c.rgb,site);
}
static void font(Registers& r,Ptr site){
    // At every entry the stock renderer has already recognized a section sign.
    // Let the original palette and reset handling run on any unrecognized code.
    switch(site){
    case 0xa24e76:
    case 0xa27cb1:
    case 0xa28067:{
        auto& i=site==0xa27cb1?r.si:r.bx;
        auto text=site==0xa24e76?string_view((char*)r.dx,at(r.bp-12)):
                  engineText(site==0xa27cb1?r.bx:r.si);
        auto c=readTag(text,i);
        i+=c.length?c.length-1:1;
        r.jump(site==0xa24e76?0xa24f49:site==0xa27cb1?0xa27e4d:0xa2837e);
        break;
    }
    case 0xa22b03:{
        auto text=engineText(r.stack()+0x50);
        auto c=readTag(text,r.bx);
        if(c.length){
            r.bx+=c.length-1;
            r.cx=r.local(0x1c)=0xff000000|c.rgb;
            traceColor(site,c);
            r.jump(0xa22b5f);
        }else{
            ++r.bx;
            if(r.dx<16) r.ax=r.stack()+0x50;
            r.jump(0xa22b0d);
        }
        break;
    }
    case 0xa23b53:{
        // Word staging buffer already contains the first byte.
        string_view s((char*)addr(0x1253e50),std::min(2048u,r.local(0x2c)));
        auto c=readTag(s,r.ax);
        if(c.length){
            unsigned tail=c.length-1;
            if(r.si+tail<255){
                memcpy((void*)(addr(0x1253d50)+r.si),s.data()+r.ax+1,tail);
                r.si+=tail;
            }else if(r.si) --r.si;
            r.local(0x1c)=r.ax+tail;
            r.jump(0xa23e9c);
        }else r.local(0x1c)=++r.ax;
        break;
    }
    case 0xa2437f:{
        auto c=readTag({(char*)addr(0x1254650),std::min(r.local(0x48),0x83cu)},r.ax);
        if(c.length){
            r.local(0x1c)=r.ax+c.length-1;
            r.local(0x3c)=0xff000000|c.rgb;
            traceColor(site,c);
            r.jump(0xa24c96);
        }else r.local(0x1c)=++r.ax;
        break;
    }
    case 0xa25ee8:{
        auto src=r.stack()+0x40;
        auto c=readTag(engineText(src),r.dx);
        if(c.length){
            using Append=void*(__thiscall*)(void*,void*,unsigned,unsigned);
            ((Append)addr(0x448aa0))((void*)(r.stack()+0xdc),(void*)src,r.dx+1,c.length-1);
            r.local(0x10)+=c.length-1;
            r.local(0x14)+=c.length-1;
            r.jump(0xa260f5);
        }else{++r.local(0x10);++r.dx;}
        break;
    }
    case 0xa262a1:{
        auto c=readTag(engineText(r.stack()+0x78),r.ax);
        if(c.length){
            r.local(0x18)+=c.length-1;
            r.local(0x14)+=c.length-1;
            r.cx=r.local(0x124)|c.rgb;
            traceColor(site,c);
            r.jump(0xa26ba7);
        }else{++r.local(0x18);++r.ax;}
        break;
    }
    }
}
static thread_local Dialog pending;
static thread_local int selected=-1;
static thread_local int submitted=-1;
static int idOf(Ptr owner){return (int)at(at(owner+12)+12);}
static void events(Registers& r,Ptr site){
    // Shortest displaced event instruction groups are six bytes.
    r.jump(site+6);
    auto capture=[&](Ptr s){
        auto p=at(r.bp+8);
        if(pending.owner!=p){
            pending={};
            pending.owner=p;
            pending.id=idOf(p);
            pending.cfg=config(pending.id);
        }
        return pending.cfg.super?dialogText(engineText(s),wide):wstring{};
    };
    switch(site){
    case 0x8aa775:
        r.si=r.ax;
        at<BYTE>(r.bp-4)=0x4d;
        {auto value=capture(r.ax); pending.title=std::move(value);}
        break;
    case 0x8aa9d1:
        r.ax=r.bp-0xec;
        {auto value=capture(r.ax); pending.desc=std::move(value);}
        r.jump(0x8aa9d7);
        break;
    case 0x8aaac0:
        at<BYTE>(r.bp-4)=0x58;
        r.dx=at(r.di);
        {auto value=capture(r.ax); pending.options.push_back(std::move(value));}
        break;
    case 0x8ab4c6:{
        r.cx=at(r.di+4);
        r.dx=at(r.cx+0x18);
        auto id=idOf(r.di);
        log("window id=%d count=%u captured=%zu super=%d",id,at(r.di+0xbc),pending.options.size(),pending.cfg.super);
        // Native Show() must run. The card only replaces it after the first successful draw.
        if(pending.owner==r.di && pending.cfg.super && !pending.options.empty() &&
            pending.options.size()==at(r.di+0xbc)) show(std::move(pending));
        pending={};
        break;
    }
    case 0x8ae134:{
        // Run on the game's own event update, never submit a command from a media worker.
        int choice=takeChoice(r.di);
        if(choice>=0 && unsigned(choice)<at(r.di+0xbc) && at<BYTE>(r.di+0x58)){
            selected=choice;
            ((void(__thiscall*)(void*))addr(0x8ae150))((void*)r.di);
            selected=-1;
        }
        r.ax=(r.ax&~255u)|at<BYTE>(r.di+0x58);
        r.cx=at(r.bp-12);
        break;
    }
    case 0x8ae17a:
        r.ax=at(r.si+0xb4);
        if(selected>=0){
            r.di=selected;
            r.jump(0x8ae1b1);
        }
        break;
    case 0x8ae1c0:
        at(r.bp-16)=r.bx;
        at(r.bp-4)=0;
        submitted=(int)r.di;
        r.jump(0x8ae1ca);
        break;
    case 0x8ae20b:{
        at<BYTE>(r.si+0x58)=0;
        at<BYTE>(r.si+0xcc)=1;
        r.jump(0x8ae216);
        int id=idOf(r.si);
        log("selected id=%d option=%d",id,submitted+1);
        close(r.si);
        if(submitted>=0) playOption(config(id),submitted);
        submitted=-1;
        break;
    }
    case 0x8ab653:
        at(r.bp-4)=3;
        close(r.si);
        r.jump(0x8ab65a);
        break;
    }
}
static void __cdecl dispatch(Registers* r){
    Ptr site=r->pc-5-base+0x400000;
    if(site==0x63ef44 || site==0x67f642 || site==0x777580){
        // Reset before history is read, restore after deserializing a save,
        // and refresh the lobby after changing bookmarks. All three sites
        // load the game state with MOV EAX,[0x12588E8].
        if(site==0x63ef44) beginHistoricalScenario();
        else if(site==0x67f642) finishCountrySaveLoad();
        else refreshHistoricalLobby(r->di);
        r->ax=at<Ptr>(addr(0x12588e8));
    }else if(site==0x682fac){
        // The simulation has just incremented CGameState::date by 24 hours.
        r->di=r->si+0xB0C;
        historicalLeaderDay((at<int>(r->di)-history::epoch)/24);
        r->jump(0x682fb2);
    }else if(site==0x50a056){
        // Only skip the successful random mortality roll, not scripted kills.
        if(protectHistoricalLeader(at(r->bp+8))) r->jump(0x50a62c);
        else {
            r->dx=at(addr(0x12588e8));
            r->jump(0x50a05c);
        }
    }else if(site==0x4fb626){
        // Both the normal and government-specific colour paths converge here.
        at<Ptr>(r->ax)=addr(0xDFBA7C);
        applyCosmeticColor(r->si,r->ax);
        r->jump(0x4fb62c);
    }else if(site==0x7e1029){
        // Resume the stock atlas loop until all native governments are registered.
        const unsigned count=r->local(0x1c);
        if(r->ax<count){r->jump(0x7e0c91);return;}
        Ptr emptyGov=nextFlagLayer(at(r->bp+8),r->ax,count);
        if(emptyGov){
            // One extra flagmap_N using the engine's neutral layout. Its invalid
            // government sentinel skips insertion into the native name table.
            r->di=emptyGov;
            r->bx=0;
            r->jump(0x7e0d0f);
        }else r->jump(0x7e1033);
    }else if(site==0x52fc13){
        r->cx=at(r->si+0xbd0);
        if(auto index=flagLayer(r->si,r->cx)){
            r->cx=index;
            r->jump(0x52fcbd);
        }else r->jump(0x52fc19);
    }else if(site==0x660ef3 || site==0x7560bf){
        // Each game render path ends its final scene immediately before Present().
        r->ax=at(r->ax+0x64);
        (site==0x660ef3?r->dx:r->cx)=at(r->ax);
        finishFrame((IDirect3DDevice9*)r->ax);
        dynamicNamesFrame();
        refreshCosmeticColors();
    }else if(site>=0xa00000) font(*r,site);
    else events(*r,site);
}
// Preserve live x87 stack and SSE registers used by the font loops.
__declspec(naked) static void bridge(){
    __asm {
        pushfd
        pushad
        mov ebx,esp
        sub esp,528
        and esp,-16
        fxsave [esp]
        fninit
        cld
        push ebx
        call dispatch
        add esp,4
        fxrstor [esp]
        mov esp,ebx
        popad
        popfd
        ret
    }
}
struct Site{Ptr va; const char* bytes;};
bool install(){
    if(memcmp((void*)addr(0x7e1029),"\x3b\x44\x24\x1c\x0f\x8c\x5e\xfc\xff\xff",10) ||
       memcmp((void*)addr(0x52fc10),"\x56\x8b\xf0\x8b\x8e\xd0\x0b\x00\x00",9)) return false;
    if(at<BYTE>(addr(0x682fb1))!=0 || at<BYTE>(addr(0x50a05b))!=1) return false;
    static const Site sites[]={
        {0x682fac,"\x8d\xbe\x0c\x0b\x00"},
        {0x50a056,"\x8b\x15\xe8\x88\x25"},
        {0x63ef44,"\xa1\xe8\x88\x25\x01"},
        {0x67f642,"\xa1\xe8\x88\x25\x01"},
        {0x777580,"\xa1\xe8\x88\x25\x01"},
        {0x4fb626,"\xc7\x00\x7c\xba\xdf"},
        {0x7e1029,"\x3b\x44\x24\x1c\x0f"},
        {0x52fc13,"\x8b\x8e\xd0\x0b\x00"},
        {0x660ef3,"\x8b\x40\x64\x8b\x10"},
        {0x7560bf,"\x8b\x40\x64\x8b\x08"},
        {0xa24e76,"\x43\xe9\xcd\x00\x00"},
        {0xa27cb1,"\x46\xe9\x96\x01\x00"},
        {0xa28067,"\x43\xe9\x11\x03\x00"},
        {0xa22b03,"\x43\x83\xfa\x10\x73"},
        {0xa23b53,"\x40\x89\x44\x24\x1c"},
        {0xa2437f,"\x40\x89\x44\x24\x1c"},
        {0xa25ee8,"\xff\x44\x24\x10\x42"},
        {0xa262a1,"\xff\x44\x24\x18\x40"},
        {0x8aa775,"\x8b\xf0\xc6\x45\xfc"},
        {0x8aa9d1,"\x8d\x85\x14\xff\xff"},
        {0x8aaac0,"\xc6\x45\xfc\x58\x8b"},
        {0x8ab4c6,"\x8b\x4f\x04\x8b\x51"},
        {0x8ae134,"\x8a\x47\x58\x8b\x4d"},
        {0x8ae17a,"\x8b\x86\xb4\x00\x00"},
        {0x8ae1c0,"\x89\x5d\xf0\xc7\x45"},
        {0x8ae20b,"\xc6\x46\x58\x00\xc6"},
        {0x8ab653,"\xc7\x45\xfc\x03\x00"}
    };
    for(auto& site:sites) if(memcmp((void*)addr(site.va),site.bytes,5)){
        log("incompatible game instruction %06X - skipped",site.va);
        return false;
    }
    const Site* restored[std::size(sites)]{};
    size_t done=0;
    for(auto& site:sites){
        BYTE op[5]={0xe8};
        Ptr rel=(Ptr)bridge-addr(site.va)-5;
        memcpy(op+1,&rel,4);
        if(!patch((void*)addr(site.va),op,5)){
            while(done){
                auto& prev=*restored[--done];
                patch((void*)addr(prev.va),prev.bytes,5);
            }
            return false;
        }
        restored[done++]=&site;
    }
    return true;
}
}
