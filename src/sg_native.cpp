#include "sg_tree.h"
#include "sg_native.h"
#include "historical_leaders.h"
#include <memory>

namespace v2::sg {
namespace {
// The supported 3.04 CN build embeds CAndTrigger and CEffect directly in
// CDecision. Use its own decision database, never retain game pointers.
constexpr Ptr kDecision=0xE29B54,kAnd=0xDF9994,kOr=0xE2FB70,kNot=0xE2FBA8,kEffect=0xDFA6EC;
constexpr Ptr kDatabase=0x1319730,kWorld=0x12587E4,kState=0x12588E8;
constexpr Ptr kContextInit=0x8A8650;
using ContextInit=Ptr(__thiscall*)(Ptr,unsigned);
using Test=bool(__thiscall*)(Ptr,Ptr);
using Execute=void(__thiscall*)(Ptr,Ptr,Ptr);

struct Block {
    bool effect=false;
    string name,script;
    Node root;
    std::atomic<bool> reported=false;
};
std::mutex registryLock;
std::vector<std::shared_ptr<Block>> blocks;
std::map<std::pair<bool,string>,int> identifiers;
bool installed=false;
bool sealed=false;

string nativeText(string_view script){
    auto w=wide(script);
    if(w.empty()) return {};
    BOOL replaced=FALSE;
    string bytes(w.size()*2,'\0');
    int size=WideCharToMultiByte(936,WC_NO_BEST_FIT_CHARS,w.data(),int(w.size()),
                                 bytes.data(),int(bytes.size()),nullptr,&replaced);
    if(!size || replaced) return {};
    bytes.resize(size);
    return bytes;
}

// Match the political decision index built by 0x8B2480. Database reloads
// and reopening the same input file can both replace the native objects.
Ptr lookup(string_view name){
    auto db=at(addr(kDatabase));
    if(!db) return 0;
    auto table=db+0x1C,count=at(table),buckets=at(table+4),slots=at(table+8);
    if(!count || !buckets || !slots) return 0;
    unsigned hash=0;
    for(unsigned char c:name) hash=(hash+c)*61;
    for(auto p=at(slots+4*(hash%buckets));p && count;p=at(p+4),--count){
        auto decision=at(p);
        if(!decision || at(decision)!=addr(kDecision)) continue;
        auto key=decision+8;
        if(at(key+16)!=name.size() || at(key+20)<name.size()) continue;
        auto bytes=at(key+20)>=16?at(key):key;
        if(bytes && name==string_view(reinterpret_cast<const char*>(bytes),name.size())) return decision;
    }
    return 0;
}

// The native parser can skip unknown keywords. In particular an empty AND
// evaluates true, so require each condition to survive compilation.
bool compiledGroup(Ptr group,const Node& expected,Ptr type){
    if(!group || at(group)!=addr(type)) return false;
    auto first=at(group+8),end=at(group+12);
    if(!first || expected.children.empty() || end-first!=4*expected.children.size()) return false;
    for(auto& child:expected.children){
        auto actual=at(first);
        if(!actual) return false;
        first+=4;
        if(!child.block) continue;
        auto key=lower(child.key);
        Ptr nested=key=="and"?kAnd:key=="or"?kOr:key=="not"?kNot:0;
        if(nested && !compiledGroup(actual,child,nested)) return false;
    }
    return true;
}
bool compiled(Ptr decision,const Block& block){
    if(!decision) return false;
    if(!block.effect) return compiledGroup(decision+0x40,block.root,kAnd);
    auto effect=decision+0x5C;
    // A contiguous if/else_if/else chain compiles into one flow effect.
    size_t count=0;
    bool chain=false;
    for(auto& n:block.root.children){
        auto k=lower(n.key);
        if(chain && (k=="else_if" || k=="elseif" || k=="else")){
            if(k=="else") chain=false;
            continue;
        }
        chain=k=="if";
        ++count;
    }
    return at(effect)==addr(kEffect) && at(effect+8) && at(effect+0x10)==count;
}

unsigned decisionSeed(Ptr state){
    // Same year + zero-based month as a native decision click (0x6DCE7B).
    int day=(at<int>(state+0xB0C)-history::epoch)/24;
    int d=day%365,month=0;
    while(month<11 && d>=history::months[month]) d-=history::months[month++];
    return unsigned(day/365+month);
}
Ptr resolve(int id,int expectedEffect){
    std::shared_ptr<Block> block;
    {
        std::lock_guard lock(registryLock);
        if(!installed || id<0 || size_t(id)>=blocks.size()) return 0;
        block=blocks[id];
    }
    if(expectedEffect>=0 && int(block->effect)!=expectedEffect) return 0;
    auto decision=lookup(block->name);
    if(!compiled(decision,*block)){
        if(!block->reported.exchange(true))
            log("scripted_gui: native %s %s: %s",block->name.c_str(),
                decision?"incomplete":"missing",block->script.c_str());
        return 0;
    }
    return decision;
}
bool invoke(int id,Ptr country,bool effect){
    if(!country) return false;
    auto decision=resolve(id,int(effect));
    if(!decision) return false;
    auto world=at(addr(kWorld)),state=at(addr(kState));
    if(!world || !state || at(country)!=addr(0xDFFACC)) return false;
    auto index=at(country+0x20);
    if(!index || index>=at(world) || !at(world+4) || at(at(world+4)+4*index)!=country) return false;
    // CEventScope contains a self pointer. Construct in place and set the
    // same pair of country tag/index fields as the native decision handler.
    alignas(8) Ptr scope[0x48/sizeof(Ptr)]{};
    auto context=reinterpret_cast<Ptr>(scope);
    reinterpret_cast<ContextInit>(addr(kContextInit))(context,effect?decisionSeed(state):0);
    scope[2]=at(country+0x1C);
    scope[3]=index;
    if(!effect){
        auto allow=decision+0x40;
        return reinterpret_cast<Test>(at(at(allow)+6*4))(allow,context);
    }
    auto actions=decision+0x5C;
    reinterpret_cast<Execute>(at(at(actions)+11*4))(actions,context,0);
    return true;
}
}

bool installNative(){
    std::lock_guard lock(registryLock);
    installed=base && at(addr(kDecision)+4*4)==addr(0x874CE0) &&
              at(addr(kAnd)+6*4)==addr(0x8B8260) && at(addr(kEffect)+11*4)==addr(0x87A690) &&
              at(addr(kContextInit)+0x3E)==addr(0xE2C904);
    return installed;
}

int registerNative(bool effect,string_view script){
    auto key=std::make_pair(effect,string(script));
    std::lock_guard lock(registryLock);
    if(auto it=identifiers.find(key);it!=identifiers.end()) return it->second;
    if(sealed) return -1;
    auto block=std::make_shared<Block>();
    try{
        block->root=parseTree(script);
    }catch(const std::runtime_error& e){
        log("scripted_gui: invalid native statement: %s",e.what());
        return -1;
    }
    if(block->root.children.empty()) return -1;
    for(auto& child:block->root.children) if(child.key.empty() || child.op!="=") return -1;
    block->script=nativeText(script);
    if(block->script.empty()) return -1;
    int id=int(blocks.size());
    block->name="athena_scripted_gui_native_"+std::to_string(id);
    block->effect=effect;
    blocks.push_back(std::move(block));
    identifiers.emplace(std::move(key),id);
    return id;
}

string nativeDecisions(){
    std::lock_guard lock(registryLock);
    if(!installed) return {};
    sealed=true;
    if(blocks.empty()) return {};
    string text="\r\npolitical_decisions = {\r\n";
    for(auto& block:blocks){
        text+=block->name+" = {\r\npotential = { always = no }\r\nallow = {\r\n";
        text+=block->effect?"always = no":block->script;
        text+="\r\n}\r\neffect = {\r\n";
        if(block->effect) text+=block->script;
        text+="\r\n}\r\nai_will_do = { factor = 0 }\r\n}\r\n";
    }
    return text+"}\r\n";
}
bool nativeReady(int id){return resolve(id,-1)!=0;}
bool nativeCheck(int id,Ptr country){return invoke(id,country,false);}
bool nativeExecute(int id,Ptr country){return invoke(id,country,true);}
}
