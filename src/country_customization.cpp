#include "v2.h"
#include "sg_runtime.h"
#include "sg_store.h"
#include "flow_native.h"
#include "cosmetic_tags.h"
#include "ruling_party.h"
#include "leader_runtime.h"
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
uintptr_t g_cc_adjective = 0;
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
using namespace cosmetic;
struct Applied {
    Selection selection;
    Appearance display;
};
std::mutex appearanceLock;
std::map<unsigned,Applied> active;
std::atomic<bool> colorsDirty=false;
std::mutex pendingLock;
SaveTransition saveTransition; // protected by pendingLock
sg::Records pendingGui;
flow::State pendingFlow;
history::Roster pendingLeaders; // same token and file as the cosmetic records
thread_local bool refreshHistoryRows=false;
alignas(8) Ptr setVtable[16]{},dropVtable[16]{},discardVtable[16]{},triggerVtable[14]{};
CNewsDescribeFn originalCNewsDescribe=nullptr;
constexpr Ptr kRulingTriggerVtable=0xE304A0;
constexpr Ptr kAdjectiveLookup=0x55CA60;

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

// Definitions are data, not event script. Scan once after the game has
// resolved its enabled mods, in reverse search order (base game first).
const Catalog& definitions(bool fontPreview=false){
    auto load=[](const std::vector<fs::path>& roots){
        Catalog result;
        for(auto it=roots.rbegin();it!=roots.rend();++it){
            auto folder=(*it)/L"common"/L"cosmetic_tags";
            std::error_code ec;
            std::vector<fs::path> paths;
            for(fs::directory_iterator file(folder,ec),end;!ec && file!=end;file.increment(ec)){
                const auto& p=file->path();
                if(!_wcsicmp(p.extension().c_str(),L".txt") && file->is_regular_file(ec)) paths.push_back(p);
            }
            std::sort(paths.begin(),paths.end());
            for(auto& p:paths){
                auto size=fs::file_size(p,ec);
                std::ifstream in(p,std::ios::binary);
                if(ec || !in || size>16*1024*1024){
                    log("cosmetic_tag: cannot read %ls or file exceeds 16 MiB",p.c_str());
                    continue;
                }
                string text((std::istreambuf_iterator<char>(in)),{});
                parseDefinitions(text,result,[&](size_t pos,string_view id,const char* message){
                    auto line=1+std::count(text.begin(),text.begin()+pos,'\n');
                    log("cosmetic_tag: %ls(%d) '%.*s': %s",p.c_str(),int(line),int(id.size()),id.data(),message);
                });
            }
        }
        for(auto& [id,value]:result){
            value.name=displayText(value.name);
            value.adjective=displayText(value.adjective);
        }
        log("cosmetic_tag: loaded %zu preset(s)",result.size());
        return result;
    };
    // Font loading can precede the final set of mod paths. Avoid freezing
    // the gameplay catalog if more script roots become visible afterwards.
    static const auto firstRoots=scriptAssetRoots();
    static const auto initial=load(firstRoots);
    if(fontPreview) return initial;
    static const auto later=scriptAssetRoots();
    if(later==firstRoots) return initial;
    static const auto finalCatalog=load(later);
    return finalCatalog;
}

// Use the per-country invalidation byte used by the native government
// change (0x513C4F). On the next country-label pass 0x7DEF1A consumes it,
// frees the old meshes, and lays out the new name via the regular getters.
// Before the first render the table is empty and the engine starts it dirty.
void invalidateAppearance(unsigned index,const Appearance& before,const Appearance& after){
    if(before.color!=after.color) colorsDirty=true;
    if(labelChanged(before,after)){
        markCountryLabel(at<Ptr>(addr(0x1267970)),at<Ptr>(addr(0x1267974)),index);
    }
}

bool applySelection(unsigned index,const Selection& selection,string& error){
    Applied next{selection,{}};
    if(!selection.id.empty()){
        const auto& catalog=definitions();
        auto item=catalog.find(selection.id);
        if(item==catalog.end()){
            error="unknown preset '"+selection.id+"'";
            return false;
        }
        next.display=item->second;
    }else{
        // 0.15 saved display bytes (CP936), not UTF-8 script literals.
        next.display.name=selection.legacyName;
        next.display.flag=selection.legacyFlag;
    }
    // Validate and upload first. A bad preset must leave the previous
    // appearance and the result of has_cosmetic_tag untouched.
    auto roots=next.display.flag.empty()?std::vector<fs::path>{}:scriptAssetRoots();
    std::lock_guard lock(appearanceLock);
    if(!next.display.flag.empty()){
        if(!flags::setCountryFlagOverride(index,next.display.flag,roots,error)){
            if(!selection.id.empty() || next.display.name.empty()) return false;
            log("cosmetic_tag: legacy flag skipped: %s",error.c_str());
            next.display.flag.clear();
        }
    }
    if(next.display.flag.empty()) flags::clearCountryFlagOverride(index);
    auto old=active.find(index);
    const Appearance defaults{};
    invalidateAppearance(index,old==active.end()?defaults:old->second.display,next.display);
    active.insert_or_assign(index,std::move(next));
    return true;
}

void dropSelection(unsigned index){
    std::lock_guard lock(appearanceLock);
    auto it=active.find(index);
    if(it==active.end()) return;
    invalidateAppearance(index,it->second.display,{});
    flags::clearCountryFlagOverride(index);
    active.erase(it);
}

string effectValue(void* self){
    return trim(readGameString(reinterpret_cast<Ptr>(self),0x20));
}

bool dropping(void* self){
    return at<Ptr>(reinterpret_cast<Ptr>(self))==reinterpret_cast<Ptr>(&dropVtable[1]);
}

void __fastcall cosmeticExecute(void* self,void*,void* context,void*){
    try{
        auto country=contextCountry(context);
        if(!self || !country) return;
        unsigned index=at<unsigned>(country+0x20);
        if(!index) return;
        auto value=effectValue(self);
        auto tag=reinterpret_cast<const char*>(country+0x1C);
        if(dropping(self)){
            if(lower(value)!="yes"){
                log("drop_cosmetic_tag: expected yes for %.3s",tag);
                return;
            }
            dropSelection(index);
            log("drop_cosmetic_tag: %.3s restored",tag);
            return;
        }
        string error;
        if(!validId(value)){
            log("set_cosmetic_tag: %.3s invalid preset ID",tag);
            return;
        }
        if(applySelection(index,{value,{},{}},error))
            log("set_cosmetic_tag: %.3s -> %s",tag,value.c_str());
        else log("set_cosmetic_tag: %.3s skipped: %s",tag,error.c_str());
    }catch(...){log("cosmetic_tag: failed to apply effect");}
}

bool __fastcall cosmeticCheck(void* self,void*,void* context){
    try{
        auto country=contextCountry(context);
        if(!self || !country) return false;
        auto id=trim(readGameString(reinterpret_cast<Ptr>(self),0x1C));
        if(!validId(id)) return false;
        std::lock_guard lock(appearanceLock);
        auto it=active.find(at<unsigned>(country+0x20));
        return it!=active.end() && it->second.selection.id==id;
    }catch(...){return false;}
}

void assignFresh(void* out,string_view text){
    auto dst=reinterpret_cast<Ptr>(out);
    at<uint32_t>(dst+0x10)=0;
    at<uint32_t>(dst+0x14)=15;
    at<char>(dst)=0;
    if(!text.empty()) reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress))(out,text.data(),text.size());
}

string presetTitle(const string& id){
    const auto& catalog=definitions();
    auto it=catalog.find(id);
    if(it==catalog.end()) return displayText("未定义的外观 ")+id;
    return it->second.name.empty()?id:it->second.name;
}

void* __fastcall cosmeticCheckDescription(void* self,void*,void* out,void*,uint32_t negated,int){
    try{
        auto id=trim(readGameString(reinterpret_cast<Ptr>(self),0x1C));
        auto label=displayText((negated&0xff)?"国家外观不是 ":"国家外观为 ")+presetTitle(id)+"\n";
        assignFresh(out,label);
    }catch(...){assignFresh(out,{});}
    return out;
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

bool lookupText(void* out,unsigned index,bool adjective){
    try{
        string text;
        {
            std::lock_guard lock(appearanceLock);
            auto it=active.find(index);
            if(it==active.end()) return false;
            text=adjective?it->second.display.adjective:it->second.display.name;
        }
        if(text.empty()) return false;
        assignFresh(out,text);
        return true;
    }catch(...){return false;}
}

void* __cdecl countryNameDispatch(void* out,uint32_t flagType,uint32_t tag,uint32_t index){
    if(lookupText(out,index,false)) return out;
    return callCountryNameByFlagType(out,flagType,tag,index);
}

bool __stdcall adjectiveDispatch(void* out,uint32_t index){
    return lookupText(out,index,true);
}

// The shared $COUNTRY_ADJ$ caller supplies ESI=output, stack=(tag,index).
// Redirect only its call, leaving the original getter as the fallback.
__declspec(naked) void adjectiveLookupHook(){
    __asm{
        push dword ptr [esp+8]
        push esi
        call adjectiveDispatch
        test al,al
        je nativeLookup
        mov eax,esi
        ret
    nativeLookup:
        jmp dword ptr [g_cc_adjective]
    }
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

void* __fastcall cosmeticDescribe(void* self,void*,void* out,void* context,
                                  void* a2,void* a3,void* a4,void* a5,
                                  void* a6,void* a7,void* a8,void* a9){
    auto result=originalCNewsDescribe(self,out,context,a2,a3,a4,a5,a6,a7,a8,a9);
    try{
        Ptr country=contextCountry(context);
        if(!self || !out || !country) return result;
        auto value=effectValue(self);
        if(dropping(self)?lower(value)!="yes":!validId(value)) return result;
        auto text=currentCountryName(country);
        if(dropping(self)) text+=displayText("恢复默认国家外观");
        else text+=displayText("采用国家外观 ")+presetTitle(value);
        text.push_back('\n');
        reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress))(out,text.data(),text.size());
    }catch(...){log("cosmetic_tag: failed to describe effect");}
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
        bool drop=nodeNameIs(node,"drop_cosmetic_tag");
        if(!drop && !nodeNameIs(node,"set_cosmetic_tag")) return nullptr;
        const char* key=drop?"drop_cosmetic_tag":"set_cosmetic_tag";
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
        at<Ptr>(obj)=reinterpret_cast<Ptr>(&(drop?dropVtable:setVtable)[1]);
        return object;
    }catch(...){
        log("cosmetic_tag: exception while creating effect");
        return nullptr;
    }
}
}

string cosmeticMapText(){
    string text;
    for(const auto& [id,entry]:definitions(true)){
        text+=entry.name;
        text+=' ';
        text+=entry.adjective;
        text+=' ';
    }
    return text;
}

// The native trigger factory returns void and appends a child to its
// parent's vector. Reuse its string storage/ownership, but never its test.
bool createCosmeticTrigger(void* parent,void* node){
    if(!parent || !nodeNameIs(node,"has_cosmetic_tag")) return false;
    Ptr owner=reinterpret_cast<Ptr>(parent);
    const auto oldSize=at<Ptr>(owner+12)-at<Ptr>(owner+8);
    callOriginalTriggerFactory(parent,node,0x636);
    auto end=at<Ptr>(owner+12);
    if(!end || end-at<Ptr>(owner+8)!=oldSize+4){
        log("has_cosmetic_tag: trigger creation failed");
        return true;
    }
    auto obj=at<Ptr>(end-4);
    if(!obj || at<Ptr>(obj)!=addr(kRulingTriggerVtable)){
        log("has_cosmetic_tag: unexpected trigger type");
        return true;
    }
    at<Ptr>(obj)=reinterpret_cast<Ptr>(&triggerVtable[1]);
    if(at<uint32_t>(reinterpret_cast<Ptr>(node)+0x228)==3){
        discardReadHook(reinterpret_cast<void*>(obj),nullptr,node,0);
        at<uint32_t>(obj+0x1C+0x10)=0;
        log("has_cosmetic_tag: expected a scalar value; ignored block");
    }
    return true;
}

void installCountryCustomization(){
    for(auto table:{setVtable,dropVtable,discardVtable}){
        std::copy_n(reinterpret_cast<Ptr*>(addr(kCNewsVtable)-4),15,table);
        table[1+11]=reinterpret_cast<Ptr>(&cosmeticExecute);
        table[1+9]=reinterpret_cast<Ptr>(&cosmeticDescribe);
    }
    discardVtable[1+4]=reinterpret_cast<Ptr>(&discardReadHook);
    discardVtable[1+11]=reinterpret_cast<Ptr>(&discardExecuteHook);
    discardVtable[1+9]=addr(kCNewsDescribeAddress);
    std::copy_n(reinterpret_cast<Ptr*>(addr(kRulingTriggerVtable)-4),14,triggerVtable);
    triggerVtable[1+4]=reinterpret_cast<Ptr>(&discardReadHook);
    triggerVtable[1+6]=reinterpret_cast<Ptr>(&cosmeticCheck);
    triggerVtable[1+10]=reinterpret_cast<Ptr>(&cosmeticCheckDescription);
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
    const Ptr call=addr(0x55DD89);
    g_cc_adjective=addr(kAdjectiveLookup);
    bool adjHook=false;
    if(at<BYTE>(call)==0xE8 && call+5+at<Ptr>(call+1)==g_cc_adjective){
        Ptr rel=reinterpret_cast<Ptr>(&adjectiveLookupHook)-call-5;
        adjHook=patch(reinterpret_cast<void*>(call+1),&rel,sizeof(rel));
    }
    log("cosmetic_tag: set/drop/has ready (name=%d adjective=%d)",nameHook?1:0,adjHook?1:0);
}

static bool resetCountryAppearances(){
    std::lock_guard lock(appearanceLock);
    if(active.empty()) return false;
    for(auto& [index,entry]:active){
        invalidateAppearance(index,entry.display,{});
        flags::clearCountryFlagOverride(index);
    }
    active.clear();
    return true;
}

// Bookmark selection reconstructs history without reading a .v2 and may
// reuse both the world and the flag atlas. Cancel a queued or in-flight
// restore before any native country names are cached for the fresh scenario.
void beginHistoricalScenario(){
    std::lock_guard lock(pendingLock);
    saveTransition.reset();
    pendingGui.clear();sg::restore({});
    pendingFlow={};flow::restore({});
    pendingLeaders.clear();
    restoreHistoricalLeaders({});
    refreshHistoryRows=resetCountryAppearances();
    log("cosmetic_tag: reset for historical scenario");
}

// The bookmark callback receives the lobby's listener subobject (+0xC).
// Its two lists hold copies of the strings and shield layers. Rebuild the
// playable list after history has been loaded, then notify the local row
// of its *unchanged* selection via the same UI callback as country selection.
void refreshHistoricalLobby(Ptr lobby){
    if(!refreshHistoryRows) return;
    refreshHistoryRows=false;
    if(!lobby || at(lobby)!=addr(0xE14F1C) || !at(lobby+0x26C)) return;
    using RefreshCountries=void(__stdcall*)(Ptr);
    reinterpret_cast<RefreshCountries>(addr(0x76D340))(lobby-0xC);

    Ptr world=at(addr(kWorldAddress));
    unsigned index=at(lobby+0x5EC);
    if(!world || !index || index>=at(world) || !at(world+4)) return;
    Ptr country=at(at(world+4)+index*4);
    if(!country || at(country+0x1C)!=at(lobby+0x5E8)) return;
    // The listener reads the player's native string at +0 and id at
    // +0x1C synchronously. Borrow them, preserving the actual player name.
    struct PlayerSelection {
        uint32_t identity[8],tag,index;
    } selection{};
    std::memcpy(selection.identity,reinterpret_cast<void*>(lobby+0x2C4),sizeof(selection.identity));
    selection.tag=at(lobby+0x5E8);
    selection.index=index;
    using RefreshPlayer=void(__thiscall*)(Ptr,const PlayerSelection*);
    reinterpret_cast<RefreshPlayer>(addr(0x776EB0))(lobby,&selection);
    log("cosmetic_tag: refreshed historical lobby country %u",index);
}

// Override only the temporary result of the native country colour getter.
// This also respects a government-specific colour when the preset is dropped.
void applyCosmeticColor(Ptr country,Ptr output){
    std::lock_guard lock(appearanceLock);
    if(active.empty()) return;
    auto it=active.find(at<unsigned>(country+0x20));
    if(it==active.end() || !it->second.display.color) return;
    auto rgb=*it->second.display.color;
    at<float>(output+8)=float(rgb>>16)/255.f;
    at<float>(output+12)=float((rgb>>8)&255)/255.f;
    at<float>(output+16)=float(rgb&255)/255.f;
    at<float>(output+20)=1.f;
    at<uint8_t>(output+24)=rgb==0xffffff;
}

// Rebuild the map's cached province colours once, on the render thread,
// using the same two refresh operations as the game's colour command.
void refreshCosmeticColors(){
    if(!colorsDirty.exchange(false)) return;
    auto view=currentMapBase();
    if(!view || !at<Ptr>(view+0x3648) || !at<Ptr>(view+0x20D8)){
        colorsDirty=true;
        return;
    }
    reinterpret_cast<void(__stdcall*)(Ptr)>(addr(0x7FCA30))(view+0x20BC);
    reinterpret_cast<void(__thiscall*)(void*)>(addr(0x645D70))(reinterpret_cast<void*>(view));
}

void loadCountryOverridesFromFile(const fs::path& path){
    try{
        uint64_t generation;
        {
            std::lock_guard lock(pendingLock);
            generation=saveTransition.reset();
            pendingGui.clear();
            pendingFlow={};
            pendingLeaders.clear();
        }
        std::ifstream in(path,std::ios::binary);
        if(!in){
            log("save_persistence: cannot open %ls for reading",path.filename().c_str());
            return;
        }
        std::string data((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
        if(in.bad() || data.size()!=fs::file_size(path)){
            log("save_persistence: incomplete read of %ls, skipped",path.filename().c_str());
            return;
        }
        in.close();
        auto entries=parseSaveBlock(data);
        auto leaders=history::parseRoster(data);
        auto gui=sg::readRecords(data);
        auto scriptState=flow::load(data);
        size_t count=entries.size();
        {
            std::lock_guard lock(pendingLock);
            if(!saveTransition.stage(generation,std::move(entries))) return;
            pendingLeaders=std::move(leaders);
            pendingGui=std::move(gui);
            pendingFlow=std::move(scriptState);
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
        Records records;
        {
            std::lock_guard lock(appearanceLock);
            for(auto& [index,entry]:active){
                if(!index || index>=count) continue;
                auto country=at<Ptr>(countries+index*4);
                if(!country) continue;
                string tag(reinterpret_cast<const char*>(country+0x1C),3);
                records[tag]=entry.selection;
            }
        }
        std::ifstream in(path,std::ios::binary);
        if(!in){
            log("save_persistence: cannot open %ls for writing",path.filename().c_str());
            return;
        }
        std::string data((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
        if(in.bad() || data.size()!=fs::file_size(path)){
            log("save_persistence: incomplete read of %ls, skipped",path.filename().c_str());
            return;
        }
        in.close();
        auto length=data.size();
        if(!stripSaveBlock(data)){
            log("save_persistence: existing block in %ls is malformed; skipped",path.filename().c_str());
            return;
        }
        sg::stripRecords(data);
        auto variables=sg::save();
        flow::strip(data);
        variables+=flow::save();
        history::stripRoster(data);
        auto leaders=saveHistoricalLeaders();
        if(records.empty() && leaders.empty() && variables.empty() && length==data.size()) return;
        if(!data.empty() && data.back()!='\n') data+="\r\n";
        data+=buildSaveBlock(records);
        data+=leaders;
        data+=variables;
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
        log("save_persistence: wrote %zu override(s) into %ls",records.size(),path.filename().c_str());
    }catch(...){
        log("save_persistence: exception while writing %ls",path.filename().c_str());
    }
}

static void applyPendingCountryOverrides(Ptr world){
    // Keep the restore and a subsequent scenario reset mutually exclusive.
    std::lock_guard lock(pendingLock);
    auto entries=saveTransition.take();
    sg::restore(std::move(pendingGui));pendingGui.clear();
    flow::restore(std::move(pendingFlow));pendingFlow={};
    restoreHistoricalLeaders(std::move(pendingLeaders));
    pendingLeaders.clear();
    // Loading an unmodified save in the same process must clear old state too.
    resetCountryAppearances();
    if(!world || at<unsigned>(world)<2 || !at<Ptr>(world+4)) return;
    unsigned count=at<unsigned>(world);
    Ptr countries=at<Ptr>(world+4);
    unsigned restored=0;
    for(unsigned i=1;i<count && !entries.empty();++i){
        Ptr country=at<Ptr>(countries+i*4);
        if(!country) continue;
        string tag(reinterpret_cast<const char*>(country+0x1C),3);
        auto it=entries.find(tag);
        if(it==entries.end()) continue;
        string error;
        if(applySelection(i,it->second,error)) ++restored;
        else log("save_persistence: %s skipped: %s",tag.c_str(),error.c_str());
        entries.erase(it);
    }
    log("save_persistence: restored %u appearance(s)",restored);
}

void finishCountrySaveLoad(){
    try{
        applyPendingCountryOverrides(at<Ptr>(addr(kWorldAddress)));
    }catch(...){log("save_persistence: failed to restore appearances");}
}
} // namespace v2
