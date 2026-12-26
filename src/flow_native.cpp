#include "flow_native.h"
#include "flow_script.h"
#include "historical_leaders.h"
#include "ruling_party.h"
#include "sg_runtime.h"
#include <array>
#include <cstring>
#include <deque>
#include <memory>

namespace v2::flow {
namespace {
constexpr Ptr kEffect=0xDFA6EC,kAnd=0xDF9994,kOr=0xE2FB70,kNot=0xE2FBA8;
constexpr Ptr kEffectCarrier=0xE2C79C,kCheckCarrier=0xE304A0;
constexpr Ptr kWorld=0x12587E4,kState=0x12588E8,kPop=0xE36428;
using Method=void(__thiscall*)(Ptr,Ptr);
using Predicate=bool(__thiscall*)(Ptr,Ptr);
using Execute=void(__thiscall*)(Ptr,Ptr,Ptr);
using Destroy=Ptr(__thiscall*)(Ptr,unsigned);
using Assign=void*(__thiscall*)(Ptr,const char*,size_t);
using Description=Ptr(__thiscall*)(Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr,Ptr);
Ptr effects[16]{},conditions[15]{};
bool ready=false;
State data; // same recursive guard as the Scripted GUI variable store

string keyAt(Ptr p){auto s=(const char*)p;return string(s,strnlen(s,256));}
Ptr country(unsigned index){
    auto w=at(addr(kWorld));
    if(!w || !at(w+4) || !index || index>=at(w)) return 0;
    return at(at(w+4)+4*index);
}
Ptr province(unsigned id){
    auto s=at(addr(kState));
    if(!s || !id) return 0;
    auto b=at(s+0xACC),e=at(s+0xAD0);
    if(!b || e<=b || id>=(e-b)/4) return 0;
    auto p=at(b+id*4);
    return p && at(p+0x58)==id?p:0;
}
Ptr findPop(Ptr prov,unsigned id){
    auto types=at(addr(0x131BB34));
    if(!types || !prov || !at(prov+0x194) || !id) return 0;
    unsigned count=(at(types+16)-at(types+12))/4;
    if(count>1024) return 0;
    for(unsigned i=0;i<count;++i){
        auto bucket=at(prov+0x194)+16*i;
        unsigned left=at(bucket+8);
        for(Ptr p=at(bucket);p && left;p=at(p+0x27C),--left)
            if(at(p)==addr(kPop) && at(p+12)==id && !at<uint8_t>(p+0x280) &&
               at(p+0x64)==prov && at<int>(p+0x58)>0) return p;
    }
    return 0;
}
struct Scope {
    Ptr nation=0,prov=0,pop=0;
    explicit operator bool() const {return nation || prov || pop;}
    string id() const {
        if(pop) return "O:"+std::to_string(at(prov+0x58))+":"+std::to_string(at(pop+12));
        if(prov) return "P:"+std::to_string(at(prov+0x58));
        if(nation) return "C:"+string((const char*)(nation+0x1C),3);
        return {};
    }
};
Scope active(Ptr ctx){
    if(!ctx) return {};
    auto p=at(ctx+0x14);
    if(p && at(p)==addr(kPop) && at(p+0x64)) return {0,at(p+0x64),p};
    if(auto loc=province(at(ctx+0x10))) return {0,loc,0};
    return {country(at(ctx+0xC)),0,0};
}
Scope resolve(string_view ref){
    if(!scopeId(ref)) return {};
    if(ref.starts_with("C:")){
        auto w=at(addr(kWorld));
        if(!w || !at(w+4)) return {};
        for(unsigned i=1;i<at(w);++i){
            auto c=at(at(w+4)+4*i);
            if(c && !memcmp((void*)(c+0x1C),ref.data()+2,3)) return {c,0,0};
        }
        return {};
    }
    unsigned pid=0;
    auto pos=std::from_chars(ref.data()+2,ref.data()+ref.size(),pid).ptr;
    auto loc=province(pid);
    if(!loc || ref.starts_with("P:")) return {0,loc,0};
    unsigned id=0;
    std::from_chars(pos+1,ref.data()+ref.size(),id);
    auto p=findPop(loc,id);
    return p?Scope{0,loc,p}:Scope{};
}
Value metric(Scope scope,string_view key){
    auto s=at(addr(kState));
    if(!s) fail("no world");
    int day=(at<int>(s+0xB0C)-history::epoch)/24;
    if(key=="year") return (day/365)*scale;
    if(key=="month" || key=="day"){
        int d=day%365,m=0;
        while(m<11 && d>=history::months[m]) d-=history::months[m++];
        return (key=="month"?m+1:d+1)*scale;
    }
    if(key=="pop_size" && scope.pop) return at(scope.pop+0x58)*scale;
    if(key=="province_id" && scope.prov) return at(scope.prov+0x58)*scale;
    if(scope.nation){
        if(key=="treasury"){
            auto balance=at<int64_t>(scope.nation+0xE78);
            return bounded(balance/32768*scale+balance%32768*scale/32768);
        }
        if(key=="research_points") return at<int>(scope.nation+0xE3C);
        if(key=="leaders") return at(scope.nation+0xBDC)*scale;
        if(key=="capital") return at(scope.nation+0xBE4)*scale;
    }
    fail("unknown or unavailable game value "+string(key));
}
std::optional<Value> nativeRead(Ptr nation,const string& name){
    if(!nation) fail("stock variable requires country");
    static_assert(sizeof(string)==24);
    auto table=nation+0x1DC;
    using Find=Ptr(__thiscall*)(Ptr,const string*);
    auto entry=reinterpret_cast<Find>(at(at(table)+4))(table,&name);
    if(entry) return at<int>(entry+0x1C);
    return {};
}
void nativeSet(Ptr ctx,const string& name,Value n){
    if(!country(at(ctx+12)) || n<INT32_MIN || n>INT32_MAX) fail("invalid stock assignment");
    // CSetVariableEffect borrows the key for the call and copies it if
    // inserting a new entry. The stock store is in thousandths.
    alignas(8) Ptr object[16]{};
    object[0]=addr(0xE2B51C);
    std::memcpy(object+8,&name,sizeof(string));
    object[15]=static_cast<Ptr>(n);
    reinterpret_cast<Execute>(addr(0x88E7D0))((Ptr)object,ctx,0);
}
void amount(const Spec& spec,Ptr ctx,Ptr param,Value n){
    if(!country(at(ctx+12)) || n<INT32_MIN || n>INT32_MAX) fail("stock effect needs a country and 32-bit amount");
    static const std::map<string,Ptr> tables{
        {"money",0xE2C030},{"prestige",0xE2BCF0},{"research_points",0xE2C0A8},
        {"leadership",0xE2C06C},{"badboy",0xE2C244},{"plurality",0xE2BD68}
    };
    alignas(8) Ptr object[10]{};
    object[0]=addr(tables.at(spec.keyword));
    if(at(object[0]+28)!=addr(0x87AAD0)) fail("unexpected numeric effect");
    object[8]=static_cast<Ptr>(n);
    reinterpret_cast<Execute>(at(object[0]+44))((Ptr)object,ctx,param);
}
Access access(Ptr ctx){
    auto scope=active(ctx);
    auto origin=ctx?active(at(ctx+0x24)).id():string{};
    if(origin.empty()) origin=scope.id();
    return {data,sg::runtime().records,scope.id(),origin,
        [](string_view s){return bool(resolve(s));},
        [scope](string_view key){return metric(scope,key);},
        [scope](const string& key){return nativeRead(scope.nation,key);},
        [ctx](const string& key,Value n){nativeSet(ctx,key,n);},sg::stagedData};
}
bool complete(Ptr group,const Shape& shape,bool test){
    if(!test) return at(group+0x10)==shape.children.size();
    auto p=at(group+8),end=at(group+12);
    if(!p || end<p || end-p!=4*shape.children.size()) return false;
    for(auto& part:shape.children){
        auto child=at(p);p+=4;
        if(!child) return false;
        if(part.group.empty()) continue;
        auto vt=part.group=="and"?kAnd:part.group=="or"?kOr:kNot;
        if(at(child)!=addr(vt) || !complete(child,part,true)) return false;
    }
    return true;
}
// The group header is embedded just as in CDecision. Its member objects
// are allocated and disposed of by the stock reader and non-deleting dtor.
struct Group {
    alignas(8) Ptr value[12]{};
    bool test;
    Group(bool condition,Ptr node):test(condition){
        value[0]=addr(test?kAnd:kEffect);
        value[1]=0x18D;
        reinterpret_cast<Method>(addr(0x9A2A90))((Ptr)value,node);
    }
    Group(const Group&)=delete;
    ~Group(){reinterpret_cast<Destroy>(at(value[0]))((Ptr)value,0);}
    bool run(Ptr context,Ptr param){
        if(test) return reinterpret_cast<Predicate>(at(value[0]+24))((Ptr)value,context);
        reinterpret_cast<Execute>(at(value[0]+44))((Ptr)value,context,param);
        return true;
    }
};
struct Instance {
    const Spec* spec=nullptr;
    bool trigger=false,valid=true;
    std::deque<Group> groups;
    std::atomic<bool> reported=false;
};
std::recursive_mutex registry;
std::deque<Spec> specs;
std::map<Ptr,std::shared_ptr<Instance>> instances;
thread_local Instance* reading=nullptr;
std::shared_ptr<Instance> instance(Ptr p){
    std::lock_guard guard(registry);
    auto it=instances.find(p);
    return it==instances.end()?nullptr:it->second;
}
Ptr __fastcall dispose(Ptr self,Ptr,unsigned flags){
    auto table=at(self)==(Ptr)(conditions+1)?kCheckCarrier:kEffectCarrier;
    {
        std::shared_ptr<Instance> retired;
        std::lock_guard guard(registry);
        auto it=instances.find(self);
        if(it!=instances.end()){
            retired=std::move(it->second);
            instances.erase(it);
        }
    }
    at(self)=addr(table);
    return reinterpret_cast<Destroy>(at(addr(table)))(self,flags);
}
Ptr __fastcall readField(Ptr self,Ptr,Ptr node,unsigned){
    if(!reading || !node) return self;
    auto& r=*reading;
    auto k=keyAt(node+0x24);
    if(at(node+0x228)!=3){
        if(k=="ax_id" && !r.spec){
            unsigned id=0;
            auto text=keyAt(node+0x22C);
            auto index=std::from_chars(text.data(),text.data()+text.size(),id);
            if(index.ec==std::errc{} && index.ptr==text.data()+text.size() && id<specs.size()){
                r.spec=&specs[id];return self;
            }
        }
        r.valid=false;
        return self;
    }
    auto i=r.groups.size();
    bool test=k=="ax_test" || (k=="ax_scope" && r.trigger);
    // Reading the group can recursively construct other instances.
    auto& g=r.groups.emplace_back(test,node);
    if(!r.spec || i>=r.spec->groups.size() || k!=r.spec->groups[i].group ||
       !complete((Ptr)g.value,r.spec->groups[i],test)) r.valid=false;
    return self;
}
void configure(Ptr object,Ptr node,bool trigger){
    std::lock_guard guard(registry);
    auto r=std::make_shared<Instance>();
    r->trigger=trigger;
    at(object)=(Ptr)(trigger?conditions+1:effects+1);
    instances[object]=r;
    struct Reset {Instance* before;~Reset(){reading=before;}} reset{reading};
    reading=r.get();
    reinterpret_cast<Method>(addr(0x9A2A90))(object,node);
    auto c=r->spec;
    if(!c || c->op==Op::Invalid || (c->op!=Op::Scope && c->trigger()!=trigger) ||
       c->groups.size()!=r->groups.size()) r->valid=false;
    if(!r->valid) log("flow: incomplete %s ignored",c?c->keyword.c_str():"carrier");
}
bool invoke(Instance& r,Ptr ctx,Ptr param){
    if(!r.valid || !ctx || !r.spec) return false;
    auto& c=*r.spec;
    if(c.op==Op::AiReady || c.op==Op::AiRun)
        return sg::aiDecision(active(ctx).nation,c.op==Op::AiRun);
    if(c.op==Op::Branch){
        for(size_t i=0;i<r.groups.size();){
            auto& part=r.groups[i++];
            if(!part.test) return part.run(ctx,param);
            if(i>=r.groups.size()) return false;
            auto& body=r.groups[i++];
            if(part.run(ctx,param)) return body.run(ctx,param);
        }
        return true;
    }
    Scope target;
    {
        std::lock_guard lock(sg::runtime().guard);
        auto a=access(ctx);
        if(c.op==Op::Scope){
            auto ref=a.target(c.name,c.global,false);
            if(ref.empty()) return false;
            target=resolve(ref);
        }else if(r.trigger) return c.matches(a);
        else if(c.op==Op::Amount){
            amount(c,ctx,param,a.eval(c.rhs));return true;
        }
        else if(c.op==Op::Log){
            auto n=a.read(a.address(c.name));
            log("flow: %s %s = %s",a.current.c_str(),c.name.c_str(),n?display(*n).c_str():"(unset)");
            return true;
        }else{
            c.apply(a);
            return true;
        }
    }
    if(!target || r.groups.empty()) return false;
    // Copy by value and retain the original ROOT/FROM and random seed.
    // Do not mutate the caller's current province or country.
    alignas(8) Ptr scoped[18]{};
    std::memcpy(scoped,(const void*)ctx,0x40);
    scoped[16]=1;
    scoped[2]=target.nation?at(target.nation+0x1C):0x2D2D2D;
    scoped[3]=target.nation?at(target.nation+0x20):0;
    scoped[4]=target.prov?at(target.prov+0x58):0;
    scoped[5]=target.pop?target.pop:at(addr(0x1258A10));
    scoped[6]=0;
    return r.groups.front().run((Ptr)scoped,param);
}
bool dispatch(Ptr self,Ptr context,Ptr param){
    auto r=instance(self);
    if(!r) return false;
    try{return invoke(*r,context,param);}
    catch(const std::exception& e){
        if(!r->reported.exchange(true))
            log("flow: %s ignored: %s",r->spec?r->spec->keyword.c_str():"command",e.what());
        return false;
    }
}
void __fastcall execute(Ptr self,Ptr,Ptr ctx,Ptr param){dispatch(self,ctx,param);}
bool __fastcall check(Ptr self,Ptr,Ptr ctx){return dispatch(self,ctx,0);}
void describe(Ptr self,Ptr out,bool negated){
    auto r=instance(self);
    if(!r || !r->spec) return;
    auto& c=*r->spec;
    string text=negated?"NOT ":"";
    text+=c.keyword;
    if(c.op!=Op::Scope) text+=" "+c.name;
    if(!c.rhs.empty()) text+=" "+c.comparison+" "+c.rhs;
    if(!c.upper.empty()) text+=" .. "+c.upper;
    text+="\n";
    reinterpret_cast<Assign>(addr(0x409350))(out,text.data(),text.size());
}
Ptr __fastcall describeTrigger(Ptr self,Ptr,Ptr out,Ptr,unsigned negated,int){
    at(out+16)=0;at(out+20)=15;at<char>(out)=0;
    describe(self,out,(negated&255)!=0);
    return out;
}
Ptr __fastcall describeEffect(Ptr self,Ptr,Ptr out,Ptr context,Ptr a,Ptr b,Ptr c,Ptr d,Ptr e,Ptr f,Ptr g,Ptr h){
    auto result=reinterpret_cast<Description>(addr(0x88FC70))(self,out,context,a,b,c,d,e,f,g,h);
    describe(self,out,false);
    return result;
}
bool ours(void* node){
    return ready && node && at((Ptr)node+0x228)==3 &&
        !std::memcmp((void*)((Ptr)node+0x24),"ath_flow",9);
}
} // namespace

void install(){
    ready=at(addr(kAnd)+24)==addr(0x8B8260) && at(addr(kEffect)+44)==addr(0x87A690) &&
          at(addr(kEffectCarrier))==addr(0x87A330) && at(addr(kCheckCarrier))==addr(0x8B7E40);
    if(!ready){log("flow: unsupported native groups");return;}
    std::copy_n((Ptr*)(addr(kEffectCarrier)-4),15,effects);
    std::copy_n((Ptr*)(addr(kCheckCarrier)-4),14,conditions);
    effects[1]=conditions[1]=(Ptr)&dispose;
    effects[5]=conditions[5]=(Ptr)&readField;
    effects[10]=(Ptr)&describeEffect;
    effects[12]=(Ptr)&execute;
    conditions[7]=(Ptr)&check;
    conditions[11]=(Ptr)&describeTrigger;
    log("flow: branches, event targets and variables ready");
}
void* effect(void* parent,void* node){
    if(!parent || !ours(node)) return nullptr;
    auto object=callOriginalEffectFactory(parent,node,0x9DF);
    if(object && at((Ptr)object)==addr(kEffectCarrier)) configure((Ptr)object,(Ptr)node,false);
    return object;
}
bool trigger(void* parent,void* node){
    if(!parent || !ours(node)) return false;
    auto p=(Ptr)parent,old=at(p+12)-at(p+8);
    callOriginalTriggerFactory(parent,node,0x636);
    auto end=at(p+12);
    if(end && end-at(p+8)==old+4 && at(end-4) && at(at(end-4))==addr(kCheckCarrier))
        configure(at(end-4),(Ptr)node,true);
    else log("flow: missing trigger carrier");
    return true;
}
// A single AI-only decision uses the engine's normal country evaluation
// cadence. Neither carrier is a public effect in the script vocabulary.
string aiDecision(){
    if(!ready || !sg::aiEnabled()) return {};
    std::lock_guard guard(registry);
    auto carrier=[](Op op){
        auto id=specs.size();
        auto& s=specs.emplace_back();
        s.op=op;s.keyword=op==Op::AiReady?"sg_ai_ready":"sg_ai_run";
        return "ath_flow = { ax_id = "+std::to_string(id)+" }";
    };
    auto test=carrier(Op::AiReady),run=carrier(Op::AiRun);
    return "\r\npolitical_decisions = { athena_scripted_gui_ai = {\r\n"
        "potential = { ai = yes }\r\nallow = { ai = yes "+test+" }\r\n"
        "effect = { "+run+" }\r\nai_will_do = { factor = 1 }\r\n} }\r\n";
}
string compile(string_view text,const wchar_t* path){
    if(!ready) return {};
    return preprocess(text,[](Spec spec){
        std::lock_guard guard(registry);
        auto id=unsigned(specs.size());
        specs.push_back(std::move(spec));return id;
    },[&](size_t pos,const string& error){
        log("flow: %ls(%d) %s",path,1+int(std::count(text.begin(),text.begin()+pos,'\n')),error.c_str());
    });
}
void restore(State value){
    std::lock_guard lock(sg::runtime().guard);
    data=std::move(value);
    if(!data.vars.empty() || !data.targets.empty())
        log("flow: restored %zu variables and %zu targets",data.vars.size(),data.targets.size());
}
string save(){
    std::lock_guard lock(sg::runtime().guard);
    return data.save();
}
string argument(Ptr context,string_view input){
    std::lock_guard lock(sg::runtime().guard);
    auto a=access(context);
    if((input.starts_with("event_target:") || input.starts_with("global_event_target:")) &&
       input.find('.')==input.npos){
        auto ref=a.target(input.substr(input.find(':')+1),input.starts_with("global_"));
        if(ref.starts_with("O:")) fail("expected a country or province target");
        return ref.substr(2);
    }
    return display(a.eval(input));
}
} // namespace v2::flow
