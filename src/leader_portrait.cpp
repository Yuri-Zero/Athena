#include "leader_portrait.h"
#include <algorithm>
#include <cstring>

namespace v2 {
namespace {
// CLeader::Read/Write (0x5B6C63/0x5B6E32) persist this native string as
// "picture". Both the military list (0x6B15E6) and unit panel (0x7855AF)
// append it between "/interface/leaders/" and ".dds" themselves.
constexpr Ptr leaderVtable=0xE02694;
constexpr Ptr pictureOffset=0xB4;
using AssignString=Ptr (__thiscall*)(Ptr,const char*,size_t);
using TooltipFn=Ptr (__thiscall*)(Ptr,Ptr);
TooltipFn nativeTooltip=nullptr;

void assignString(Ptr destination,const string& text){
    reinterpret_cast<AssignString>(addr(0x409350))(destination,text.data(),text.size());
}

bool usableDDS(const fs::path& path){
    // 3.04 CN already loads d3dx9_41. Check the actual image, not just its suffix.
    struct ImageInfo {UINT width,height,depth,levels; D3DFORMAT format; D3DRESOURCETYPE type; int fileFormat;};
    using GetInfo=HRESULT(WINAPI*)(LPCWSTR,ImageInfo*);
    auto lib=GetModuleHandleW(L"d3dx9_41.dll");
    if(!lib) return false;
    auto info=reinterpret_cast<GetInfo>(GetProcAddress(lib,"D3DXGetImageInfoFromFileW"));
    ImageInfo image{};
    return info && SUCCEEDED(info(path.c_str(),&image)) && image.width && image.height &&
           image.type==D3DRTYPE_TEXTURE && image.fileFormat==4; // D3DXIFF_DDS
}

string pictureStem(string_view input){
    if(input.empty() || input.size()>512 || input.find('\0')!=input.npos) return {};
    auto name=wide(input);
    std::replace(name.begin(),name.end(),L'\\',L'/');
    if(name.empty() || name.front()==L'/' || name.find_first_of(L":*?\"<>|\r\n\t")!=name.npos) return {};
    constexpr wchar_t prefix[]=L"gfx/interface/leaders/";
    if(!_wcsnicmp(name.c_str(),prefix,std::size(prefix)-1)) name.erase(0,std::size(prefix)-1);
    else if(!_wcsnicmp(name.c_str(),L"gfx/",4)) return {};
    if(name.empty() || name.front()==L'/' || name.find(L"//")!=name.npos) return {};
    fs::path path(name);
    if(path.has_extension()){
        if(_wcsicmp(path.extension().c_str(),L".dds")) return {};
        path.replace_extension();
    }
    for(const auto& part:path){
        auto& component=part.native();
        if(component.empty() || component.back()==L'.' || component.back()==L' ') return {};
    }
    auto stem=path.generic_wstring();
    // This exact sentinel requests random art in CLeader::PostRead.
    if(stem.empty() || !_wcsicmp(stem.c_str(),L"no_leader")) return {};
    char bytes[200];
    BOOL substituted=FALSE;
    int n=WideCharToMultiByte(936,WC_NO_BEST_FIT_CHARS,stem.data(),int(stem.size()),
                              bytes,sizeof(bytes),nullptr,&substituted);
    if(n<=0 || substituted) return {};
    auto relative=fs::path(prefix)/path;
    relative+=L".dds";
    for(const auto& baseDir:scriptAssetRoots()){
        auto file=baseDir/relative;
        std::error_code ec;
        if(fs::is_regular_file(file,ec)) return usableDDS(file)?string(bytes,n):string{};
    }
    return {};
}

// Slot 9 returns a native tooltip whose first field is its text. The caller
// owns all three native strings, so use the game's own allocator for updates.
Ptr __fastcall tooltipHook(Ptr leader,Ptr,Ptr output){
    Ptr result=nativeTooltip(leader,output);
    try{
        auto extra=historicalLeaderTooltip(leader);
        if(extra.empty() || !result) return result;
        auto size=at(result+0x10),capacity=at(result+0x14);
        if(size>capacity || size>0x100000) return result;
        auto data=capacity>=16?at(result):result;
        if(!data) return result;
        string text(reinterpret_cast<const char*>(data),size);
        if(!text.empty() && text.back()!='\n' && extra.front()!='\n') text+='\n';
        text+=extra;
        assignString(result,text);
    }catch(...){log("historical_leader: could not extend tooltip");}
    return result;
}
}

bool validLeaderPortrait(string_view picture){
    try{return !pictureStem(picture).empty();}
    catch(...){return false;}
}

bool setLeaderPortrait(Ptr leader,string_view picture){
    if(!leader || at(leader)!=addr(leaderVtable)) return false;
    try{
        string stem=pictureStem(picture);
        if(stem.empty()) return false;
        assignString(leader+pictureOffset,stem);
        return true;
    }catch(...){return false;}
}

void installLeaderPortrait(){
    auto slot=addr(leaderVtable+9*sizeof(Ptr));
    if(at(slot)!=addr(0x5B7770)){
        log("historical_leader: unexpected tooltip slot, keeping native text");
        return;
    }
    nativeTooltip=reinterpret_cast<TooltipFn>(at(slot));
    Ptr hook=reinterpret_cast<Ptr>(&tooltipHook);
    if(!patch(reinterpret_cast<void*>(slot),&hook,sizeof(hook))){
        log("historical_leader: tooltip installation failed");
        return;
    }
    log("historical_leader: native portraits and leader tooltips ready");
}
} // namespace v2
