#include "leader_native.h"
#include "leader_pool.h"
#include <array>
#include <cstring>

namespace v2::nativeLeader {
namespace {
// These entry points belong to the supported 3.04 CN image checked at startup.
constexpr Ptr kGeneralTable=0xE2B3CC,kAdmiralTable=0xE2B394;
constexpr Ptr kGeneral=0x88CBE0,kAdmiral=0x88C820;
constexpr Ptr kGeneralDescription=0x88CCD0,kAdmiralDescription=0x88C920;
constexpr Ptr kDestroy=0x87A330,kReadBlock=0x9A2A90,kReadField=0x88C3F0;
constexpr Ptr kRefresh=0x5B5EF0, kPrestige=0x5B66B0;
constexpr Ptr kRemove=0x50E840, kAdd=0x50E760;
constexpr Ptr kNullLeader=0x5B6140, kAssign=0x5CBCC0;
constexpr unsigned kLeaders=0xBD4;

bool ready(){
    static const bool supported=at(addr(0xE02694+8))==addr(0x5B6C90);
    return supported;
}

bool validCountry(Ptr country){
    if(!country) return false;
    auto world=at(addr(0x12587E4)),index=at(country+0x20);
    return world && index && index<at(world) && at(world+4) &&
           at(at(world+4)+index*4)==country;
}
bool validLeader(Ptr leader){
    return leader && at(leader)==addr(0xE02694); // excludes the null leader sentinel
}
string_view leaderName(Ptr leader){
    auto name=leader+0x94;
    auto size=at(name+16),capacity=at(name+20);
    if(!size || capacity<size || size>4096) return {};
    auto bytes=capacity>=16?at(name):name;
    return bytes?string_view(reinterpret_cast<const char*>(bytes),size):string_view{};
}

using ReadBlockFn=void(__thiscall*)(Ptr,Ptr);
using ReadFieldFn=void(__thiscall*)(Ptr,Ptr,unsigned);
using DestroyFn=Ptr(__thiscall*)(Ptr,unsigned);
using ExecuteFn=void(__thiscall*)(Ptr,Ptr,Ptr);
using DescribeFn=Ptr(__thiscall*)(Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr);
using UpdateFn=void(__stdcall*)(Ptr);
using RemoveFn=void(__fastcall*)(Ptr,Ptr);
using NullLeaderFn=Ptr(__cdecl*)();
using AssignFn=void(__thiscall*)(Ptr,Ptr);

// These two functions use the original executable's ESI convention and
// callee stack cleanup. Keep the adapters separate from all C++ objects.
void setPrestige(Ptr leader,int prestige){
    Ptr target=addr(kPrestige);
    __asm {
        mov esi,leader
        push prestige
        call target
    }
}
void addLeader(Ptr country,Ptr leader){
    Ptr target=addr(kAdd);
    __asm {
        mov esi,country
        push 0
        push leader
        call target
    }
}
void setOwner(Ptr leader,Ptr country){
    at(leader+0x8C)=at(country+0x1C);
    at(leader+0x90)=at(country+0x20);
}

// The native parser dispatches both define_* blocks through slot 3, and
// passes each field to slot 4. Track explicitly supplied keys only: the
// constructor initializes both trait pointers even when the script omits them.
struct Definition {
    history::Fields fields;
    bool invalid=false;
};
std::mutex definitionLock;
std::map<Ptr,Definition> definitions;
thread_local Definition* reading=nullptr;

void readBlock(Ptr self,Ptr node){
    reinterpret_cast<ReadBlockFn>(addr(kReadBlock))(self,node);
}
void __fastcall readBlockHook(Ptr self,Ptr,Ptr node){
    Definition entry;
    auto previous=reading;
    reading=&entry;
    readBlock(self,node);
    reading=previous;
    try{
        std::lock_guard lock(definitionLock);
        definitions.insert_or_assign(self,std::move(entry));
    }catch(...){log("historical_leader: failed to record definition");}
}
string nodeString(Ptr p){
    auto bytes=reinterpret_cast<const char*>(p);
    return string(bytes,strnlen(bytes,256));
}
void __fastcall readFieldHook(Ptr self,Ptr,Ptr node,unsigned key){
    auto native=reinterpret_cast<ReadFieldFn>(addr(kReadField));
    if(!reading || !node){native(self,node,key);return;}
    try{
        bool nested=at(node+0x228)==3;
        if(reading->invalid){
            if(nested) readBlock(self,node);
            return;
        }
        // These three keys are recognized by the stock reader, even when
        // the token table has already converted their names into numeric IDs.
        const char* stock=key==0x1A?"name":key==0x762?"personality":key==0x99?"background":nullptr;
        if(stock){
            native(self,node,key);
            reading->fields.insert_or_assign(stock,nodeString(node+0x22C));
            return;
        }
        auto field=key==0x3E7?string("death_date"):key==0x3ED?string("prestige"):lower(nodeString(node+0x24));
        if(field=="historical_id") field="id";
        else if(field!="birth_date" && field!="age" && field!="death_date" &&
                field!="portrait" && field!="prestige" && field!="loyalty"){
            native(self,node,key);
            return;
        }
        if(nested || !reading->fields.emplace(field,nodeString(node+0x22C)).second){
            reading->invalid=true;
            log("historical_leader: duplicate or nested definition field '%s'",field.c_str());
            if(nested) readBlock(self,node);
        }
    }catch(...){reading->invalid=true;}
}
Ptr __fastcall destroyHook(Ptr self,Ptr,unsigned flags){
    {
        std::lock_guard lock(definitionLock);
        definitions.erase(self);
    }
    return reinterpret_cast<DestroyFn>(addr(kDestroy))(self,flags);
}
Definition definition(Ptr self){
    std::lock_guard lock(definitionLock);
    auto it=definitions.find(self);
    return it!=definitions.end()?it->second:Definition{};
}

// Both game readers use a 0x44-byte CLeaderEffect. Only borrow the native
// effect for this call, never assign to its owned string or mutate its traits.
// The game copies the name at +20 before returning from the stock executor.
using EffectCopy=std::array<Ptr,0x44/sizeof(Ptr)>;
Ptr withDefaults(Ptr self,const history::Fields& fields,EffectCopy& copy){
    std::memcpy(copy.data(),reinterpret_cast<const void*>(self),sizeof(copy));
    Ptr result=reinterpret_cast<Ptr>(copy.data());
    if(auto it=fields.find("name");it!=fields.end()){
        const auto& value=it->second;
        if(value.empty() || value.size()>4096) return 0;
        Ptr s=result+0x20;
        at(s+0x10)=static_cast<unsigned>(value.size());
        if(value.size()<16){
            std::memcpy(reinterpret_cast<void*>(s),value.c_str(),value.size()+1);
            at(s+0x14)=15;
        }else{
            at(s)=reinterpret_cast<Ptr>(value.c_str());
            at(s+0x14)=static_cast<unsigned>(value.size());
        }
    }
    for(bool background:{false,true}){
        auto it=fields.find(background?"background":"personality");
        if(it==fields.end()) continue;
        auto trait=leaderTrait(it->second,background);
        if(!trait) return 0;
        at(result+(background?0x40:0x3C))=trait;
    }
    return result;
}

Ptr __fastcall describeHook(Ptr self,Ptr,Ptr out,Ptr context,Ptr a2,Ptr a3,Ptr a4,
                            Ptr a5,Ptr a6,Ptr a7,Ptr a8,Ptr a9){
    auto fn=reinterpret_cast<DescribeFn>(addr(at(self)==addr(kAdmiralTable)?
        kAdmiralDescription:kGeneralDescription));
    EffectCopy copy{};
    history::Fields defaults;
    Ptr effect=self;
    try{
        auto entry=definition(self);
        auto id=entry.fields.find("id");
        if(!entry.invalid && id!=entry.fields.end()){
            defaults=leaderDefinitionDefaults(id->second);
            for(auto& [key,value]:entry.fields) defaults.erase(key);
            if(auto resolved=withDefaults(self,defaults,copy)) effect=resolved;
        }
    }catch(...){log("historical_leader: could not resolve definition tooltip");}
    return fn(effect,out,context,a2,a3,a4,a5,a6,a7,a8,a9);
}

void __fastcall executeHook(Ptr self,Ptr,Ptr context,Ptr param){
    try{
        auto world=at(addr(0x12587E4));
        if(!context || !world || !at(world+4)) return;
        auto index=at(context+12);
        if(!index || index>=at(world)) return;
        Ptr country=at(at(world+4)+4*index);
        if(!validCountry(country)) return;
        bool admiral=at(self)==addr(kAdmiralTable);
        auto entry=definition(self);
        if(entry.invalid) return;
        auto& fields=entry.fields;
        if(!prepareLeaderDefinition(country,admiral,fields)) return;
        EffectCopy copy{};
        bool linked=fields.contains("type") || fields.contains("id");
        Ptr effect=linked?withDefaults(self,fields,copy):self;
        if(!effect){log("historical_leader: invalid native name or trait");return;}
        Ptr before=at(country+kLeaders);
        reinterpret_cast<ExecuteFn>(addr(admiral?kAdmiral:kGeneral))(effect,context,param);
        Ptr head=at(country+kLeaders);
        if(!head || head==before || !validLeader(at(head))) return;
        Ptr leader=at(head);
        // define_general/define_admiral leave the serialized country pair
        // unset. Populate it only for leaders managed by this extension.
        if(linked) setOwner(leader,country);
        finishLeaderDefinition(country,leader,admiral,fields);
    }catch(...){log("historical_leader: failed to process native definition");}
}
} // namespace

void install(){
    struct Hook {unsigned slot;Ptr original,replacement;};
    const Hook hooks[]={
        {0,kDestroy,reinterpret_cast<Ptr>(&destroyHook)},
        {3,kReadBlock,reinterpret_cast<Ptr>(&readBlockHook)},
        {4,kReadField,reinterpret_cast<Ptr>(&readFieldHook)},
        {9,kGeneralDescription,reinterpret_cast<Ptr>(&describeHook)},
        {11,kGeneral,reinterpret_cast<Ptr>(&executeHook)}
    };
    struct Edit {Ptr location,before,after;};
    Edit edits[2*std::size(hooks)]{};
    size_t n=0;
    if(!ready()) return;
    for(auto table:{kGeneralTable,kAdmiralTable}) for(auto h:hooks){
        if(table==kAdmiralTable){
            if(h.slot==9) h.original=kAdmiralDescription;
            if(h.slot==11) h.original=kAdmiral;
        }
        Ptr location=addr(table+h.slot*4);
        if(at(location)!=addr(h.original)){
            log("historical_leader: incompatible definition slot %u",h.slot);
            return;
        }
        edits[n++]={location,addr(h.original),h.replacement};
    }
    for(size_t i=0;i<n;++i){
        auto& edit=edits[i];
        if(patch(reinterpret_cast<void*>(edit.location),&edit.after,sizeof(Ptr))) continue;
        while(i){
            auto& prev=edits[--i];
            patch(reinterpret_cast<void*>(prev.location),&prev.before,sizeof(Ptr));
        }
        log("historical_leader: could not install native definition hooks");
        return;
    }
    log("historical_leader: define_general / define_admiral hooks ready");
}

string_view name(Ptr leader){
    return validLeader(leader)?leaderName(leader):string_view{};
}

Ptr find(Ptr country,unsigned id,string_view name){
    // Some vanilla OOB names contain incidental leading spaces. Retain the
    // exact spelling on CLeader and normalize only the comparison.
    name=history::trimName(name);
    if(!ready() || !validCountry(country) || (!id && name.empty())) return 0;
    Ptr match=0;
    auto remaining=at(country+kLeaders+8);
    for(auto node=at(country+kLeaders);node && remaining;node=at(node+8),--remaining){
        // Native list erasure can be deferred while the game iterates it.
        if(at<unsigned char>(node+12)) continue;
        auto leader=at(node);
        if(!validLeader(leader) || (id && at(leader+12)!=id)) continue;
        if(!name.empty() && history::trimName(leaderName(leader))!=name) continue;
        if(id) return leader;
        if(match) return 0;
        match=leader;
    }
    return match;
}

bool update(Ptr leader,string_view personality,string_view background,int prestige){
    if(!ready() || !validLeader(leader) || prestige < -1 || prestige>100000) return false;
    auto p=personality.empty()?at(leader+0x7C):leaderTrait(personality,false);
    auto b=background.empty()?at(leader+0x80):leaderTrait(background,true);
    if(!p || !b) return false;
    bool changed=p!=at(leader+0x7C) || b!=at(leader+0x80);
    at(leader+0x7C)=p;
    at(leader+0x80)=b;
    // The native setter also recomputes morale, organisation and combat
    // stats, but only if the actual prestige changed.
    if(prestige>=0 && prestige!=at<int>(leader+0xD8)) setPrestige(leader,prestige);
    else if(changed) reinterpret_cast<UpdateFn>(addr(kRefresh))(leader);
    return at(leader+0x7C)==p && at(leader+0x80)==b &&
           (prestige<0 || at<int>(leader+0xD8)==prestige);
}

bool detach(Ptr leader){
    if(!ready() || !validLeader(leader)) return false;
    Ptr unit=at(leader+0x88);
    if(!unit) return true;
    if(at(unit+0xD8)!=leader) return false;
    auto none=reinterpret_cast<NullLeaderFn>(addr(kNullLeader))();
    if(!none) return false;
    reinterpret_cast<AssignFn>(addr(kAssign))(unit,none);
    return !at(leader+0x88) && at(unit+0xD8)==none;
}

bool kill(Ptr country,Ptr leader){
    if(!ready() || !validLeader(leader)) return false;
    const auto id=at(leader+12);
    if(!id || find(country,id)!=leader || !detach(leader)) return false;
    // Same detach-and-remove sequence as the stock kill_leader executor.
    // Object lifetime and historical references remain owned by the game.
    reinterpret_cast<RemoveFn>(addr(kRemove))(country,leader);
    return !find(country,id);
}

bool transfer(Ptr leader,Ptr source,Ptr destination){
    if(!ready() || !validLeader(leader) || !validCountry(destination) || source==destination) return false;
    auto id=at(leader+12);
    if(!id || find(destination,id) || find(source,id)!=leader || !detach(leader)) return false;
    // A transfer keeps the object, its dated history, its portrait and its
    // unique save ID. Do not issue a second recruitment or move the army.
    reinterpret_cast<RemoveFn>(addr(kRemove))(source,leader);
    if(find(source,id)) return false;
    setOwner(leader,destination);
    addLeader(destination,leader);
    if(find(destination,id)==leader) return true;
    setOwner(leader,source);
    addLeader(source,leader);
    return false;
}

} // namespace v2::nativeLeader
