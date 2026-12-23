#include "v2.h"
#include "government_flags.h"
#include "ruling_party.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <map>

// Globals referenced from the small naked assembly hooks below.
extern "C" {
uintptr_t g_cc_name_resume = 0;
void* g_cc_name_dispatch = nullptr;
void* g_country_effect_creator = nullptr;
}

namespace v2 {
namespace {
using Ptr = uintptr_t;
using StringAssignFn = void* (__thiscall*)(void*, const char*, size_t);
using CNewsDescribeFn = void* (__thiscall*)(void*,void*,void*,void*,void*,void*,void*,void*,void*,void*,void*);

constexpr Ptr kCNewsVtable = 0xE2C79C;
constexpr Ptr kEffectFactoryKeyword = 0x9DF; // clear_news_flag carrier
constexpr Ptr kStringAssignAddress = 0x409350;
constexpr Ptr kWorldAddress = 0x12587E4;
constexpr Ptr kCountryNameLookup = 0x55C910;
constexpr Ptr kCountryNameLookupResume = 0x55C915;
constexpr Ptr kBlockReaderAddress = 0x9A2A90;
constexpr Ptr kCNewsDescribeAddress = 0x88FC70;
constexpr Ptr kGameFreeAddress = 0xAAE91B;

std::mutex nameLock;
std::map<unsigned,std::string> countryNames;
std::map<Ptr,std::string> previousNames;
alignas(8) Ptr nameVtable[16]{};
alignas(8) Ptr flagVtable[16]{};
alignas(8) Ptr discardVtable[16]{};
CNewsDescribeFn originalCNewsDescribe=nullptr;

std::string currentCountryName(Ptr country);

struct TempGameString {
    alignas(8) unsigned char data[0x20]{};
    TempGameString(){
        *reinterpret_cast<uint32_t*>(data+0x10)=0;
        *reinterpret_cast<uint32_t*>(data+0x14)=0x0F;
        data[0]=0;
    }
    ~TempGameString(){
        uint32_t capacity=*reinterpret_cast<uint32_t*>(data+0x14);
        if(capacity>=16){
            Ptr p=*reinterpret_cast<Ptr*>(data);
            if(p){
                using FreeFn=void(__cdecl*)(void*);
                if(auto release=reinterpret_cast<FreeFn>(addr(kGameFreeAddress))) release(reinterpret_cast<void*>(p));
            }
        }
    }
    Ptr ptr(){return reinterpret_cast<Ptr>(data);}
};

std::string readTempString(const TempGameString& value){
    uint32_t size=*reinterpret_cast<const uint32_t*>(value.data+0x10);
    uint32_t capacity=*reinterpret_cast<const uint32_t*>(value.data+0x14);
    if(!size || size>0x1000 || capacity<size) return {};
    Ptr p=capacity>=16?*reinterpret_cast<const Ptr*>(value.data):reinterpret_cast<Ptr>(value.data);
    if(!p) return {};
    return std::string(reinterpret_cast<const char*>(p),size);
}

bool nodeNameIs(void* node, const char* target){
    if(!node) return false;
    const char* name=reinterpret_cast<const char*>(reinterpret_cast<Ptr>(node)+0x24);
    size_t i=0;
    for(;target[i];++i){
        char c=name[i];
        if(c>='A'&&c<='Z') c=static_cast<char>(c+('a'-'A'));
        if(c!=target[i]) return false;
    }
    return name[i]=='\0';
}

Ptr contextCountry(void* context){
    if(!context) return 0;
    Ptr world=at<Ptr>(addr(kWorldAddress));
    if(!world) return 0;
    Ptr countries=at<Ptr>(world+4);
    unsigned index=at<uint32_t>(reinterpret_cast<Ptr>(context)+0xC);
    unsigned count=at<uint32_t>(world);
    if(!countries || !index || index>=count) return 0;
    return at<Ptr>(countries+index*4);
}

std::string readGameString(Ptr object,uint32_t offset){
    if(!object) return {};
    Ptr s=object+offset;
    uint32_t size=at<uint32_t>(s+0x10);
    uint32_t capacity=at<uint32_t>(s+0x14);
    if(!size || size>0x1000 || capacity<size) return {};
    Ptr data=capacity>=16?at<Ptr>(s):s;
    if(!data) return {};
    return std::string(reinterpret_cast<const char*>(data),size);
}

std::string trim(string_view s){
    size_t a=0,b=s.size();
    while(a<b && (s[a]==' '||s[a]=='\t'||s[a]=='\r'||s[a]=='\n')) ++a;
    while(b>a && (s[b-1]==' '||s[b-1]=='\t'||s[b-1]=='\r'||s[b-1]=='\n')) --b;
    return std::string(s.substr(a,b-a));
}

// Script text is UTF-8 on disk, while the game's UI and name tables use the
// system code page (CP936 for this 3.04 CN build). Invalid UTF-8 is kept as
// already-CP936 input; a few CP936 byte pairs are also valid UTF-8 and are
// inherently ambiguous without file-level encoding information.
std::string displayText(string_view raw){
    if(raw.empty()) return {};
    int wideCount=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,raw.data(),static_cast<int>(raw.size()),nullptr,0);
    // Not valid UTF-8: script values that are already CP936 need no conversion.
    if(wideCount<=0) return std::string(raw);
    wstring w(static_cast<size_t>(wideCount),L'\0');
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,raw.data(),static_cast<int>(raw.size()),w.data(),wideCount);
    int n=WideCharToMultiByte(936,0,w.data(),static_cast<int>(w.size()),nullptr,0,nullptr,nullptr);
    if(n<=0) return std::string(raw);
    std::string result(static_cast<size_t>(n),'\0');
    WideCharToMultiByte(936,0,w.data(),static_cast<int>(w.size()),result.data(),n,nullptr,nullptr);
    return result;
}

void countryTag(Ptr country,char tag[4]){
    tag[0]=tag[1]=tag[2]=tag[3]=0;
    if(!country) return;
    for(int i=0;i<3;++i) tag[i]=static_cast<char>(at<uint8_t>(country+0x1C+i));
}

void __fastcall nameExecuteHook(void* self,void* /*unused*/,void* context,void* /*param*/){
    try{
        Ptr country=contextCountry(context);
        if(!self || !country){
            log("change_country_name: no country in execution context");
            return;
        }
        const unsigned index=at<uint32_t>(country+0x20);
        if(!index){
            log("change_country_name: country index is invalid");
            return;
        }
        std::string raw=readGameString(reinterpret_cast<Ptr>(self)+0x20,0);
        std::string name=displayText(raw);
        std::string before=currentCountryName(country);
        char tag[4]{};
        countryTag(country,tag);
        {
            std::lock_guard lock(nameLock);
            previousNames[reinterpret_cast<Ptr>(self)]=before;
            if(name.empty()) countryNames.erase(index);
            else countryNames[index]=name;
        }
        if(name.empty()) log("change_country_name: %s restored the default name",tag);
        else log("change_country_name: %s -> '%s' (%zu bytes)",tag,name.c_str(),name.size());
    }catch(...){
        log("change_country_name: exception while changing name");
    }
}

void __fastcall flagExecuteHook(void* self,void* /*unused*/,void* context,void* /*param*/){
    try{
        Ptr country=contextCountry(context);
        if(!self || !country){
            log("change_tag_flag: no country in execution context");
            return;
        }
        const unsigned index=at<uint32_t>(country+0x20);
        if(!index){
            log("change_tag_flag: country index is invalid");
            return;
        }
        char tag[4]{};
        countryTag(country,tag);
        std::string file=trim(readGameString(reinterpret_cast<Ptr>(self)+0x20,0));
        if(file.empty()){
            flags::clearCountryFlagOverride(index);
            log("change_tag_flag: %s restored the default flag",tag);
            return;
        }
        std::string error;
        if(flags::setCountryFlagOverride(index,file,scriptAssetRoots(),error))
            log("change_tag_flag: %s -> '%s'",tag,file.c_str());
        else
            log("change_tag_flag: %s skipped: %s",tag,error.c_str());
    }catch(...){
        log("change_tag_flag: exception while changing flag");
    }
}

void* __fastcall discardReadHook(void* self,void* /*unused*/,void* node,uint32_t /*key*/){
    // The generic block reader calls slot 4 for every child node. Scalar
    // children are already consumed by the reader; nested blocks need their
    // own recursive pass.
    try{
        if(self && node && at<uint32_t>(reinterpret_cast<Ptr>(node)+0x228)==3){
            using BlockReadFn = void (__thiscall*)(void*,void*);
            auto reader=reinterpret_cast<BlockReadFn>(addr(kBlockReaderAddress));
            if(reader) reader(self,node);
        }
    }catch(...){}
    return self;
}

void __fastcall discardExecuteHook(void*,void*,void*,void*){}

// The stock lookup has ECX = output std::string and pushes country index,
// tag dword, and the government flag-type index. It ends with plain RET.
extern "C" __declspec(naked) void* countryNameByFlagTypeTrampoline(){
    __asm{
        push ebp
        mov ebp,esp
        push -1
        jmp dword ptr [g_cc_name_resume]
    }
}

extern "C" __declspec(naked) void* __cdecl callCountryNameByFlagType(
        void*,uint32_t,uint32_t,uint32_t){
    __asm{
        mov ecx,dword ptr [esp+4]
        push dword ptr [esp+0x10]
        push dword ptr [esp+0x10]
        push dword ptr [esp+0x10]
        call countryNameByFlagTypeTrampoline
        add esp,0xC
        ret
    }
}

void* __cdecl countryNameDispatch(void* out,uint32_t flagType,uint32_t tag,uint32_t index){
    try{
        std::string name;
        {
            std::lock_guard lock(nameLock);
            auto it=countryNames.find(index);
            if(it!=countryNames.end()) name=it->second;
        }
        if(!name.empty()){
            // The stock getter expects a fresh old-layout std::string slot.
            // Our override skips its native initialisation, so produce the
            // same SSO state before assigning.
            *reinterpret_cast<uint32_t*>(reinterpret_cast<Ptr>(out)+0x10)=0;
            *reinterpret_cast<uint32_t*>(reinterpret_cast<Ptr>(out)+0x14)=0x0F;
            *reinterpret_cast<unsigned char*>(out)=0;
            if(auto assign=reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress)))
                assign(out,name.data(),name.size());
            return out;
        }
    }catch(...){
        log("change_country_name: exception in name lookup hook");
    }
    return callCountryNameByFlagType(out,flagType,tag,index);
}

std::string currentCountryName(Ptr country){
    if(!country) return {};
    Ptr government=at<Ptr>(country+0xBD0);
    if(!government) return {};
    TempGameString value;
    countryNameDispatch(reinterpret_cast<void*>(value.ptr()),at<uint32_t>(government+0x40),
                        at<uint32_t>(country+0x1C),at<uint32_t>(country+0x20));
    return readTempString(value);
}

void appendCountryEffectText(void* self,void* out,void* context,bool nameEffect){
    Ptr country=contextCountry(context);
    if(!self || !out || !country) return;
    std::string current=currentCountryName(country);
    if(current.empty()) return;
    std::string text;
    if(nameEffect){
        std::string newName=displayText(readGameString(reinterpret_cast<Ptr>(self)+0x20,0));
        std::string prefix=current;
        std::lock_guard lock(nameLock);
        auto it=previousNames.find(reinterpret_cast<Ptr>(self));
        if(it!=previousNames.end() && !it->second.empty() &&
           (newName.empty() || current==newName))
            prefix=it->second;
        if(newName.empty()) text=prefix+displayText("恢复默认国名");
        else text=prefix+displayText("变更国名为: ")+newName;
    }else{
        if(trim(readGameString(reinterpret_cast<Ptr>(self)+0x20,0)).empty())
            text=current+displayText("恢复默认国旗");
        else
            text=current+displayText("变更国旗");
    }
    text.push_back('\n');
    if(auto assign=reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress)))
        assign(out,text.data(),text.size());
}

void* __fastcall nameDescribeHook(void* self,void* /*unused*/,void* out,void* context,
                                  void* a2,void* a3,void* a4,void* a5,
                                  void* a6,void* a7,void* a8,void* a9){
    auto result=originalCNewsDescribe?originalCNewsDescribe(self,out,context,a2,a3,a4,a5,a6,a7,a8,a9):out;
    try{ appendCountryEffectText(self,out,context,true); }
    catch(...){ log("change_country_name: exception while describing effect"); }
    return result;
}

void* __fastcall flagDescribeHook(void* self,void* /*unused*/,void* out,void* context,
                                  void* a2,void* a3,void* a4,void* a5,
                                  void* a6,void* a7,void* a8,void* a9){
    auto result=originalCNewsDescribe?originalCNewsDescribe(self,out,context,a2,a3,a4,a5,a6,a7,a8,a9):out;
    try{ appendCountryEffectText(self,out,context,false); }
    catch(...){ log("change_tag_flag: exception while describing effect"); }
    return result;
}

extern "C" __declspec(naked) void* countryNameLookupHook(){
    __asm{
        push dword ptr [esp+0x0C]
        push dword ptr [esp+0x0C]
        push dword ptr [esp+0x0C]
        push ecx
        call dword ptr [g_cc_name_dispatch]
        add esp,0x10
        ret
    }
}

void* __cdecl createCountryEffect(void* parent,void* node){
    try{
        bool name=nodeNameIs(node,"change_country_name");
        bool flag=name?false:nodeNameIs(node,"change_tag_flag");
        if(!name && !flag) return nullptr;
        const char* key=name?"change_country_name":"change_tag_flag";
        const bool isBlock=at<uint32_t>(reinterpret_cast<Ptr>(node)+0x228)==3;
        void* object=callOriginalEffectFactory(parent,node,static_cast<uint32_t>(kEffectFactoryKeyword));
        if(!object){
            log("%s: carrier effect creation failed",key);
            return nullptr;
        }
        Ptr obj=reinterpret_cast<Ptr>(object);
        if(at<Ptr>(obj)!=addr(kCNewsVtable)){
            log("%s: unexpected carrier vtable %08X",key,static_cast<unsigned>(at<Ptr>(obj)));
            return object;
        }
        if(isBlock){
            // The stock unknown-effect path does not consume a { ... } value.
            // Keep the attached carrier as a no-op and consume the complete
            // block so following sibling effects stay aligned.
            at<Ptr>(obj)=reinterpret_cast<Ptr>(&discardVtable[1]);
            using BlockReadFn = void (__thiscall*)(void*,void*);
            auto reader=reinterpret_cast<BlockReadFn>(addr(kBlockReaderAddress));
            if(reader) reader(object,node);
            log("%s: expected a scalar value; ignored { ... } block",key);
            return object;
        }
        at<Ptr>(obj)=reinterpret_cast<Ptr>(&(name?nameVtable:flagVtable)[1]);
        return object;
    }catch(...){
        log("country_customization: exception while creating effect");
        return nullptr;
    }
}
}

void installCountryCustomization(){
    auto* source=reinterpret_cast<Ptr*>(addr(kCNewsVtable));
    nameVtable[0]=at<Ptr>(addr(kCNewsVtable)-4);
    flagVtable[0]=at<Ptr>(addr(kCNewsVtable)-4);
    discardVtable[0]=at<Ptr>(addr(kCNewsVtable)-4);
    for(int i=0;i<14;++i){
        nameVtable[i+1]=source[i];
        flagVtable[i+1]=source[i];
        discardVtable[i+1]=source[i];
    }
    nameVtable[1+11]=reinterpret_cast<Ptr>(&nameExecuteHook);
    flagVtable[1+11]=reinterpret_cast<Ptr>(&flagExecuteHook);
    discardVtable[1+4]=reinterpret_cast<Ptr>(&discardReadHook);
    discardVtable[1+11]=reinterpret_cast<Ptr>(&discardExecuteHook);
    nameVtable[1+9]=reinterpret_cast<Ptr>(&nameDescribeHook);
    flagVtable[1+9]=reinterpret_cast<Ptr>(&flagDescribeHook);
    discardVtable[1+9]=addr(kCNewsDescribeAddress);
    originalCNewsDescribe=reinterpret_cast<CNewsDescribeFn>(addr(kCNewsDescribeAddress));
    g_country_effect_creator=reinterpret_cast<void*>(&createCountryEffect);

    static const unsigned char expected[5]={0x55,0x8B,0xEC,0x6A,0xFF};
    const Ptr lookup=addr(kCountryNameLookup);
    bool nameHook=false;
    if(std::memcmp(reinterpret_cast<const void*>(lookup),expected,sizeof(expected))==0){
        g_cc_name_resume=addr(kCountryNameLookupResume);
        g_cc_name_dispatch=reinterpret_cast<void*>(&countryNameDispatch);
        unsigned char code[5]={0xE9};
        Ptr relative=reinterpret_cast<Ptr>(&countryNameLookupHook)-lookup-5;
        std::memcpy(code+1,&relative,4);
        nameHook=patch(reinterpret_cast<void*>(lookup),code,sizeof(code));
    }
    log("change_country_name / change_tag_flag: effects ready (name=%d flag=1)",
        nameHook?1:0);
}

void resetCountryNameOverrides(){
    std::lock_guard lock(nameLock);
    countryNames.clear();
    previousNames.clear();
}
} // namespace v2
