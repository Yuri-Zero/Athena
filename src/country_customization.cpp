#include "v2.h"
#include "government_flags.h"
#include "ruling_party.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <map>
#include <vector>
#include <fstream>
#include <algorithm>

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
constexpr string_view kSaveBlockMarker = "athena_v2extend_country_customization";

std::mutex nameLock;
std::map<unsigned,std::string> countryNames;
std::map<Ptr,std::string> previousNames;
struct PendingCountryOverride {
    std::string tag;
    std::string name;
    std::string flag;
};
std::mutex pendingLock;
std::vector<PendingCountryOverride> pendingOverrides;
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

std::string hexEncode(string_view bytes){
    static constexpr char digits[]="0123456789ABCDEF";
    std::string result;
    result.reserve(bytes.size()*2);
    for(unsigned char c:bytes){
        result.push_back(digits[c>>4]);
        result.push_back(digits[c&0x0F]);
    }
    return result;
}

bool hexDecode(string_view text,std::string& result){
    if(text.empty() || text.size()%2 || text.size()>0x2000) return false;
    auto value=[](char c)->int{
        if(c>='0'&&c<='9') return c-'0';
        if(c>='A'&&c<='F') return c-'A'+10;
        if(c>='a'&&c<='f') return c-'a'+10;
        return -1;
    };
    result.clear();
    result.reserve(text.size()/2);
    for(size_t i=0;i<text.size();i+=2){
        int hi=value(text[i]),lo=value(text[i+1]);
        if(hi<0||lo<0) return false;
        result.push_back(static_cast<char>((hi<<4)|lo));
    }
    return true;
}

std::string buildSaveBlock(const std::vector<PendingCountryOverride>& entries){
    std::string names,flags;
    for(const auto& entry:entries){
        if(!entry.name.empty()){
            names+="\t\t"+entry.tag+"="+hexEncode(entry.name)+"\r\n";
        }
        if(!entry.flag.empty()){
            flags+="\t\t"+entry.tag+"="+hexEncode(entry.flag)+"\r\n";
        }
    }
    std::string block(kSaveBlockMarker);
    block+="=\r\n{\r\n\tnames=\r\n\t{\r\n";
    block+=names;
    block+="\t}\r\n\tflags=\r\n\t{\r\n";
    block+=flags;
    block+="\t}\r\n}\r\n";
    return block;
}

std::vector<PendingCountryOverride> parseSaveBlock(string_view data){
    std::vector<PendingCountryOverride> result;
    size_t pos=data.rfind(kSaveBlockMarker);
    if(pos==string_view::npos) return result;
    size_t lineEnd=data.find('\n',pos);
    if(lineEnd==string_view::npos) return result;
    std::string markerLine=trim(data.substr(pos,lineEnd-pos));
    if(markerLine!=std::string(kSaveBlockMarker)+"=") return result;
    std::map<std::string,PendingCountryOverride> entries;
    int section=0;
    size_t at=lineEnd+1;
    while(at<data.size()){
        size_t next=data.find('\n',at);
        if(next==string_view::npos) next=data.size();
        std::string line=trim(data.substr(at,next-at));
        at=next+1;
        if(line=="names="){ section=1; continue; }
        if(line=="flags="){ section=2; continue; }
        if(line.empty()||line=="{"||line=="}") continue;
        if(!section) continue;
        auto eq=line.find('=');
        if(eq==std::string::npos) continue;
        std::string key=trim(line.substr(0,eq));
        std::string value=trim(line.substr(eq+1));
        if(key.size()!=3 || value.empty() || key.find_first_of(" \t\r\n={}")!=std::string::npos) continue;
        std::string decoded;
        if(!hexDecode(value,decoded) || decoded.empty() || decoded.size()>0x1000) continue;
        auto& entry=entries[key];
        entry.tag=key;
        if(section==1) entry.name=std::move(decoded);
        else entry.flag=std::move(decoded);
    }
    result.reserve(entries.size());
    for(auto& [tag,entry]:entries)
        if(!entry.name.empty()||!entry.flag.empty()) result.push_back(std::move(entry));
    return result;
}

bool stripSaveBlock(std::string& data){
    size_t pos=data.rfind(kSaveBlockMarker);
    if(pos==std::string::npos) return true;
    if(pos>0 && data[pos-1]!='\n') return false;
    size_t lineEnd=data.find('\n',pos);
    if(lineEnd==std::string::npos) return false;
    if(trim(string_view(data).substr(pos,lineEnd-pos))!=std::string(kSaveBlockMarker)+"=") return false;
    size_t start=lineEnd+1;
    while(start<data.size() && (data[start]==' '||data[start]=='\t'||data[start]=='\r'||data[start]=='\n')) ++start;
    if(start>=data.size() || data[start]!='{') return false;
    int depth=0;
    bool quoted=false;
    for(size_t i=start;i<data.size();++i){
        char c=data[i];
        if(quoted){ if(c=='"') quoted=false; continue; }
        if(c=='"'){ quoted=true; continue; }
        if(c=='{') ++depth;
        else if(c=='}'){
            if(--depth==0){
                size_t end=i+1;
                while(end<data.size() && (data[end]=='\r'||data[end]=='\n'||data[end]==' '||data[end]=='\t')) ++end;
                data.erase(pos,end-pos);
                return true;
            }
        }
    }
    return false;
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

void loadCountryOverridesFromFile(const fs::path& path){
    try{
        std::ifstream in(path,std::ios::binary);
        if(!in){
            log("save_persistence: cannot open %ls for reading",path.filename().c_str());
            return;
        }
        std::string data((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
        in.close();
        auto entries=parseSaveBlock(data);
        size_t count=entries.size();
        {
            std::lock_guard lock(pendingLock);
            pendingOverrides=std::move(entries);
        }
        log("save_persistence: loaded %zu country override(s) from %ls",count,path.filename().c_str());
    }catch(...){
        log("save_persistence: exception while reading %ls",path.filename().c_str());
    }
}

void saveCountryOverridesToFile(const fs::path& path){
    if(path.empty()) return;
    try{
        Ptr world=at<Ptr>(addr(kWorldAddress));
        if(!world) return;
        unsigned count=at<unsigned>(world);
        Ptr countries=at<Ptr>(world+4);
        if(!countries || !count) return;
        std::map<std::string,PendingCountryOverride> records;
        auto tagFor=[&](unsigned index)->std::string{
            if(!index || index>=count) return {};
            Ptr country=at<Ptr>(countries+index*4);
            if(!country) return {};
            return std::string(reinterpret_cast<const char*>(country+0x1C),3);
        };
        {
            std::lock_guard lock(nameLock);
            for(auto& [index,name]:countryNames){
                auto tag=tagFor(index);
                if(tag.size()!=3) continue;
                auto& entry=records[tag];
                entry.tag=tag;
                entry.name=name;
            }
        }
        for(auto& [index,file]:flags::flagOverrideInputSnapshot()){
            auto tag=tagFor(index);
            if(tag.size()!=3) continue;
            auto& entry=records[tag];
            entry.tag=tag;
            entry.flag=file;
        }
        if(records.empty()) return;
        std::ifstream in(path,std::ios::binary);
        if(!in){
            log("save_persistence: cannot open %ls for writing",path.filename().c_str());
            return;
        }
        std::string data((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
        in.close();
        if(!stripSaveBlock(data)){
            log("save_persistence: existing block in %ls is malformed; skipped",path.filename().c_str());
            return;
        }
        std::vector<PendingCountryOverride> entries;
        entries.reserve(records.size());
        for(auto& [tag,entry]:records) entries.push_back(entry);
        if(!data.empty() && data.back()!='\n') data+="\r\n";
        data+="\r\n";
        data+=buildSaveBlock(entries);
        fs::path temp=path;
        temp+=L".athena.tmp";
        {
            std::ofstream out(temp,std::ios::binary|std::ios::trunc);
            if(!out){
                log("save_persistence: cannot create temporary save for %ls",path.filename().c_str());
                return;
            }
            out.write(data.data(),static_cast<std::streamsize>(data.size()));
            out.flush();
            if(!out.good()){
                out.close();
                std::error_code ec;
                fs::remove(temp,ec);
                log("save_persistence: temporary save write failed for %ls",path.filename().c_str());
                return;
            }
        }
        if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
            std::error_code ec;
            fs::remove(temp,ec);
            log("save_persistence: replace failed for %ls (win32=%lu)",path.filename().c_str(),GetLastError());
            return;
        }
        log("save_persistence: wrote %zu override(s) into %ls",entries.size(),path.filename().c_str());
    }catch(...){
        log("save_persistence: exception while writing %ls",path.filename().c_str());
    }
}

void applyPendingCountryOverrides(Ptr world){
    std::vector<PendingCountryOverride> entries;
    {
        std::lock_guard lock(pendingLock);
        entries.swap(pendingOverrides);
    }
    if(entries.empty() || !world) return;
    std::map<std::string,PendingCountryOverride> byTag;
    for(auto& entry:entries) byTag[entry.tag]=std::move(entry);
    unsigned count=at<unsigned>(world);
    Ptr countries=at<Ptr>(world+4);
    if(!countries) return;
    unsigned names=0,flagsCount=0;
    for(unsigned i=1;i<count;i++){
        Ptr country=at<Ptr>(countries+i*4);
        if(!country) continue;
        std::string tag(reinterpret_cast<const char*>(country+0x1C),3);
        auto it=byTag.find(tag);
        if(it==byTag.end()) continue;
        if(!it->second.name.empty()){
            std::lock_guard lock(nameLock);
            countryNames[i]=it->second.name;
            ++names;
        }
        if(!it->second.flag.empty()){
            std::string error;
            if(flags::setCountryFlagOverride(i,it->second.flag,scriptAssetRoots(),error)) ++flagsCount;
            else log("save_persistence: %s flag '%s': %s",tag.c_str(),it->second.flag.c_str(),error.c_str());
        }
    }
    log("save_persistence: restored %u name(s), %u flag(s)",names,flagsCount);
}

void applyPendingCountryOverridesIfReady(){
    {
        std::lock_guard lock(pendingLock);
        if(pendingOverrides.empty()) return;
    }
    Ptr world=at<Ptr>(addr(kWorldAddress));
    if(!world) return;
    Ptr countries=at<Ptr>(world+4);
    if(!countries || at<unsigned>(world)<2) return;
    applyPendingCountryOverrides(world);
}
} // namespace v2
