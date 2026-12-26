#include "leader_runtime.h"
#include "campaign_native.h"
#include "flow_native.h"
#include "leader_native.h"
#include "leader_pool.h"
#include "leader_portrait.h"
#include "ruling_party.h"
#include <cstring>
#include <deque>
#include <fstream>

namespace v2 {
namespace {
using namespace history;
constexpr Ptr kWorld=0x12587E4,kState=0x12588E8;
constexpr Ptr effectTable=0xE2C79C,triggerTable=0xE304A0;
Ptr effects[16]{},triggers[15]{};
std::recursive_mutex rosterLock;
Roster roster;

int today(){
    auto state=at(addr(kState));
    return state?(at<int>(state+0xB0C)-epoch)/24:0;
}
string tag(Ptr country){
    return country?string(reinterpret_cast<const char*>(country+0x1C),3):string{};
}
Ptr countryByTag(string_view code){
    auto world=at(addr(kWorld));
    if(!world || !at(world+4) || code.size()!=3) return 0;
    for(unsigned i=1;i<at(world);++i){
        auto c=at(at(world+4)+4*i);
        if(c && !std::memcmp((void*)(c+0x1C),code.data(),3)) return c;
    }
    return 0;
}
Ptr scope(void* context){
    auto world=at(addr(kWorld));
    if(!context || !world || !at(world+4)) return 0;
    unsigned i=at((Ptr)context+0xC);
    return i && i<at(world)?at(at(world+4)+i*4):0;
}
string gbk(string_view utf8){
    if(utf8.empty()) return {};
    auto w=wide(utf8);
    int n=WideCharToMultiByte(936,0,w.data(),int(w.size()),nullptr,0,nullptr,nullptr);
    string s(n,'\0');
    if(n) WideCharToMultiByte(936,0,w.data(),int(w.size()),s.data(),n,nullptr,nullptr);
    return s;
}
const Catalog& catalog(){
    static const auto definitions=[]{
        Catalog result;
        auto roots=scriptAssetRoots();
        for(auto it=roots.rbegin();it!=roots.rend();++it){
            auto folder=*it/L"common"/L"historical_leaders";
            std::error_code ec;
            std::vector<fs::path> files;
            for(fs::directory_iterator d(folder,ec),end;!ec && d!=end;d.increment(ec)){
                if(!_wcsicmp(d->path().extension().c_str(),L".txt") && d->is_regular_file(ec))
                    files.push_back(d->path());
            }
            std::sort(files.begin(),files.end());
            for(auto& file:files){
                if(fs::file_size(file,ec)>16*1024*1024 || ec) continue;
                std::ifstream in(file,std::ios::binary);
                if(!in) continue;
                string text((std::istreambuf_iterator<char>(in)),{});
                history::parseDefinitions(text,result,[&](size_t pos,const string& error){
                    int line=1+int(std::count(text.begin(),text.begin()+pos,'\n'));
                    log("historical_leader: %ls(%d) %s",file.c_str(),line,error.c_str());
                });
            }
        }
        for(auto& [id,f]:result) f["name"]=gbk(f.at("name"));
        log("historical_leader: %zu definitions",result.size());
        return result;
    }();
    return definitions;
}
struct Command {
    const Action* action;
    Fields fields;
    string error;
    string group;
    bool grouped=false;
};
// Descriptors have stable indices. Both native carrier types own a string,
// so use that storage for the index without relying on spare object bytes.
std::deque<Command> commands;
thread_local Command* reading=nullptr;
using Assign=void*(__thiscall*)(void*,const char*,size_t);
void assign(Ptr s,string_view text){
    reinterpret_cast<Assign>(addr(0x409350))((void*)s,text.data(),text.size());
}
const Command* command(void* self,bool trigger){
    if(!self) return nullptr;
    Ptr s=(Ptr)self+(trigger?0x1C:0x20);
    auto size=at(s+16),capacity=at(s+20);
    if(!size || size>10 || size>capacity) return nullptr;
    unsigned index=0;
    // A long scalar ID can leave the proxy's string in heap storage even
    // after assigning a short command index.
    auto bytes=reinterpret_cast<const char*>(capacity>=16?at(s):s);
    if(!bytes) return nullptr;
    auto r=std::from_chars(bytes,bytes+size,index);
    if(r.ec!=std::errc{} || r.ptr!=bytes+size || index>=commands.size()) return nullptr;
    const auto& c=commands[index];
    return c.error.empty() && (c.action->op>=Op::Has)==trigger?&c:nullptr;
}
void block(Ptr self,Ptr node){
    using Read=void(__thiscall*)(Ptr,Ptr);
    reinterpret_cast<Read>(addr(0x9A2A90))(self,node);
}
string nodeString(Ptr field){
    auto bytes=(const char*)field;
    return string(bytes,strnlen(bytes,256));
}
void* __fastcall readField(void* self,void*,void* node,unsigned){
    if(!reading || !node) return self;
    auto p=(Ptr)node;
    auto key=lower(nodeString(p+0x24));
    auto op=reading->action->op;
    if(at(p+0x228)==3){
        bool accepted=campaign::handles(op) && !reading->grouped &&
            key==(op==Op::CreateArmy?"units":"limit");
        if(!accepted) reading->error="unexpected nested block "+key;
        reading->grouped=true;
        auto before=reading->fields.size();
        reading->group=key;
        block((Ptr)self,p);
        reading->group.clear();
        if(before==reading->fields.size()) reading->error="empty "+key;
    }else{
        if(campaign::handles(op)) key=campaign::field(op,reading->group,std::move(key));
        if(reading->group=="limit" && key!="province" && key!="leader_id" && key!="leader_loyalty" &&
           key!="type" && key!="culture" && key!="religion") reading->error="invalid filter "+key;
        if(!reading->fields.emplace(key,nodeString(p+0x22C)).second)
            reading->error="duplicate field "+key;
    }
    return self;
}
void configure(Ptr object,Ptr node,const Action* a,bool trigger){
    at(object)=reinterpret_cast<Ptr>(trigger?&triggers[1]:&effects[1]);
    auto index=commands.size();
    auto& c=commands.emplace_back(Command{a,{},{},{}});
    if(at(node+0x228)==3){
        auto previous=reading;
        reading=&c;
        block(object,node);
        reading=previous;
    }else c.fields.emplace(a->op==Op::Named?"name":"id",nodeString(node+0x22C));
    if(c.error.empty()){
        if(campaign::handles(a->op)) campaign::validate(a->op,c.fields,c.error);
        else validate(*a,c.fields,c.error);
    }
    if(!c.error.empty()) log("script: %s ignored: %s",a->name,c.error.c_str());
    assign(object+(trigger?0x1C:0x20),std::to_string(index));
}
Leader* byNative(Ptr p){
    if(!p) return nullptr;
    for(auto& [id,l]:roster){
        if(l.dead || l.nativeId!=at(p+0xC)) continue;
        if(at(p+0x90) && std::memcmp((void*)(p+0x8C),l.owner.data(),3)) continue;
        if(nativeLeader::name(p)==l.name) return &l;
    }
    return nullptr;
}
void remember(Leader l){
    if(l.id.empty()) l.id=nativeKey(l.nativeId);
    roster.insert_or_assign(l.id,std::move(l));
}
bool perform(Ptr country,const Command& c,string& error){
    auto op=c.action->op;
    auto& f=c.fields;
    if(!country){error="no country scope";return false;}
    std::lock_guard lock(rosterLock);
    Ptr p=0;
    Leader* record=nullptr;
    if(f.contains("id")){
        auto it=roster.find(f.at("id"));
        if(it==roster.end() || it->second.dead || it->second.owner!=tag(country)){
            error="not serving this country";return false;
        }
        record=&it->second;
        p=nativeLeader::find(country,record->nativeId,record->name);
    }else{
        p=nativeLeader::find(country,integer(f,"leader_id",0),get(f,"name"));
        record=byNative(p);
    }
    if(!p){error="leader missing or name ambiguous";return false;}
    Leader next;
    if(record) next=*record;
    else{
        // The stock roster is authoritative even when no history was supplied.
        // Do not invent birth dates for officers who already existed.
        next.nativeId=at(p+0xC);
        next.owner=tag(country);
        next.name=nativeLeader::name(p);
        next.admiral=at(p+0xB0)!=0;
        next.personality=leaderTraitKey(at(p+0x7C));
        next.background=leaderTraitKey(at(p+0x80));
        if(next.personality.empty()) next.personality="no_personality";
        if(next.background.empty()) next.background="no_background";
    }
    if(!change(next,op,f,today())){error="invalid transition";return false;}
    if(next.dead){
        if(!nativeLeader::kill(country,p)){error="removal failed";return false;}
    }else if(op==Op::Rebel || op==Op::Defect){
        if(!nativeLeader::transfer(p,country,countryByTag(next.owner))){error="transfer failed";return false;}
    }else if(op==Op::Portrait){
        if(!setLeaderPortrait(p,next.portrait)){error="invalid picture";return false;}
    }else if(op==Op::Traits){
        if(!nativeLeader::update(p,get(f,"personality"),get(f,"background"),-1)){
            error="trait update failed";return false;
        }
    }
    if(record) *record=std::move(next);
    else if(!next.dead && (next.death || next.rebelled || next.defected || !next.loyalty.empty())) remember(std::move(next));
    return true;
}
void __fastcall execute(void* self,void*,void* context,void* param){
    try{
        auto c=command(self,false);
        if(!c) return;
        string error;
        auto country=scope(context);
        if(campaign::handles(c->action->op)){
            auto op=c->action->op;
            auto fields=c->fields;
            for(auto& [key,v]:fields){
                if(key=="name" || !campaign::dynamic(v)) continue;
                try{v=flow::argument((Ptr)context,v);}
                catch(const std::exception& ex){
                    log("campaign: %s skipped: %s",c->action->name,ex.what());
                    return;
                }
            }
            if(!campaign::validate(op,fields,error,false)){
                log("campaign: %s skipped: %s",c->action->name,error.c_str());
                return;
            }
            auto target=op==Op::TransferArmy?countryByTag(get(fields,"target")):0;
            std::lock_guard lock(rosterLock);
            if(!campaign::execute(op,fields,country,target,(Ptr)context,(Ptr)param,roster,error))
                log("campaign: %s skipped: %s",c->action->name,error.c_str());
            return;
        }
        auto ok=perform(country,*c,error);
        auto subject=get(c->fields,"id",get(c->fields,"name",get(c->fields,"leader_id")));
        log("historical_leader: %s %s %s %s",tag(country).c_str(),c->action->name,
            subject.c_str(),ok?"OK":error.c_str());
    }catch(...){log("historical_leader: execution error");}
}
bool __fastcall check(void* self,void*,void* context){
    try{
        auto c=command(self,true);
        if(!c) return false;
        std::lock_guard lock(rosterLock);
        if(c->action->op==Op::Named) return nativeLeader::find(scope(context),0,c->fields.at("name"))!=0;
        auto it=roster.find(c->fields.at("id"));
        if(it==roster.end()) return false;
        if(c->action->op==Op::Appeared) return true;
        auto& l=it->second;
        if(!matches(l,c->fields,today())) return false;
        auto country=c->action->op==Op::Has?scope(context):countryByTag(l.owner);
        return country && tag(country)==l.owner && nativeLeader::find(country,l.nativeId,l.name);
    }catch(...){return false;}
}
string description(const Command& c){
    auto& f=c.fields;
    if(campaign::handles(c.action->op)){
        string text=gbk(c.action->label)+" "+get(f,"target",get(f,"name"));
        for(auto& [key,value]:f){
            if(key=="target" || key=="name") continue;
            if(key.starts_with("units.")) text+="  "+key.substr(6)+" x"+value;
            else if(key=="percentage" && !campaign::dynamic(value)){
                auto rate=prestigeValue(value);
                text+="  "+std::to_string(rate/10);
                if(rate%10) text+="."+std::to_string(rate%10);
                text+="%";
            }
            else{
                static const Fields labels{{"province","省份"},{"amount","人数"},{"strength","每团人数"},
                    {"leader","将领"},{"leader_id","将领"},{"leader_loyalty","效忠"},{"type","职业"},
                    {"culture","文化"},{"religion","宗教"}};
                text+="  "+gbk(get(labels,key,key))+" "+(value=="capital"?gbk("首都"):value);
            }
        }
        return text+"\n";
    }
    auto id=get(f,"id");
    auto name=get(f,"name",id);
    std::lock_guard lock(rosterLock);
    if(auto current=roster.find(id);current!=roster.end()) name=current->second.name;
    else if(f.contains("leader_id")) name="#"+f.at("leader_id");
    else if(!f.contains("name")){
        if(auto def=catalog().find(id);def!=catalog().end()) name=def->second.at("name");
    }
    auto text=gbk(c.action->label)+" "+name;
    const std::pair<const char*,const char*> labels[]={
        {"age","年龄"},{"max_age","最高年龄"},
        {"target","目的国"},{"country","所属国"},{"death_date","死亡日期"},{"portrait","肖像"},
        {"personality","性格"},{"background","背景"},{"prestige","威望"},{"type","军种"},
        {"rebelled","曾叛变"},{"defected","曾投奔外国"},{"loyalty","效忠"}
    };
    for(auto& [key,label]:labels) if(f.contains(key)){
        auto v=f.at(key);
        if(v=="yes" || v=="no") v=gbk(v=="yes"?"是":"否");
        if(v=="none") v=gbk("不指定");
        if(v=="general" || v=="admiral") v=gbk(v=="general"?"陆军":"海军");
        text+="  "+gbk(label)+" "+v;
    }
    return text+"\n";
}
void* __fastcall describeCheck(void* self,void*,void* out,void*,unsigned negated,int){
    auto s=(Ptr)out;
    at(s+16)=0;at(s+20)=15;at<char>(s)=0;
    try{
        if(auto c=command(self,true)) assign(s,((negated&0xff)?gbk("不满足 "):string{})+description(*c));
    }catch(...){}
    return out;
}
void* __fastcall describe(void* self,void*,void* out,void* context,void* a,void* b,void* c,
                          void* d,void* e,void* f,void* g,void* h){
    using Fn=void*(__thiscall*)(void*,void*,void*,void*,void*,void*,void*,void*,void*,void*,void*);
    auto result=reinterpret_cast<Fn>(addr(0x88FC70))(self,out,context,a,b,c,d,e,f,g,h);
    try{
        auto spec=command(self,false);
        assign((Ptr)out,spec?description(*spec):gbk("无效的脚本指令\n"));
    }catch(...){}
    return result;
}
} // namespace

history::Fields leaderDefinitionDefaults(string_view historicalId){
    auto it=catalog().find(string(historicalId));
    return it==catalog().end()?Fields{}:it->second;
}
bool prepareLeaderDefinition(Ptr country,bool admiral,Fields& fields){
    string error;
    auto owner=tag(country);
    auto fail=[&](const char* why){
        log("historical_leader: %s %s skipped: %s",admiral?"define_admiral":"define_general",
            get(fields,"id",get(fields,"name")).c_str(),why);
        return false;
    };
    if(!extendDefinition(fields,catalog(),owner,admiral,error)) return fail(error.c_str());
    if(!fields.contains("type")) return true;
    std::lock_guard lock(rosterLock);
    Leader l;
    if(!makeLeader(l,fields,owner,today(),error)) return fail(error.c_str());
    if(!l.id.empty() && roster.contains(l.id)) return fail("already appeared");
    if(!l.portrait.empty() && !validLeaderPortrait(l.portrait)) return fail("invalid portrait");
    if(!leaderTrait(l.personality,false) || !leaderTrait(l.background,true)) return fail("unknown trait");
    return true;
}
void finishLeaderDefinition(Ptr country,Ptr p,bool admiral,const Fields& fields){
    if(!fields.contains("type") || !p) return;
    std::lock_guard lock(rosterLock);
    Leader l;
    string error;
    if(!makeLeader(l,fields,tag(country),today(),error) || l.admiral!=admiral ||
       l.name!=nativeLeader::name(p) || !at(p+0xC)){
        log("historical_leader: unexpected native definition result %s",error.c_str());return;
    }
    l.nativeId=at(p+0xC);
    if(fields.contains("prestige") && !nativeLeader::update(p,{},{},prestigeValue(fields.at("prestige"))))
        log("historical_leader: could not set prestige for #%u",l.nativeId);
    if(!l.portrait.empty() && !setLeaderPortrait(p,l.portrait))
        log("historical_leader: could not set portrait for #%u",l.nativeId);
    l.personality=leaderTraitKey(at(p+0x7C));
    l.background=leaderTraitKey(at(p+0x80));
    log("historical_leader: %s -> %s #%u %s / %s",l.id.empty()?"inline":l.id.c_str(),l.owner.c_str(),l.nativeId,
        l.personality.c_str(),l.background.c_str());
    remember(std::move(l));
}
void onLeaderRemoved(Ptr country,unsigned nativeId) noexcept{
    try{
        std::lock_guard lock(rosterLock);
        for(auto& [id,l]:roster){
            if(l.dead || l.nativeId!=nativeId || l.owner!=tag(country)) continue;
            l.dead=true;
            l.death=today();
            break;
        }
    }catch(...){log("historical_leader: removal notification failed");}
}
void* createLeaderEffect(void* parent,void* node){
    if(!parent || !node) return nullptr;
    auto key=lower(nodeString((Ptr)node+0x24));
    auto a=history::action(key=="v2e_move"?"move_pop":key,false);
    if(!a) return nullptr;
    // Preserve the game's scalar move_pop = <province> and unrelated stock syntax.
    if(campaign::handles(a->op) && at((Ptr)node+0x228)!=3) return nullptr;
    auto obj=callOriginalEffectFactory(parent,node,0x9DF);
    if(obj && at((Ptr)obj)==addr(effectTable)) configure((Ptr)obj,(Ptr)node,a,false);
    return obj;
}
bool createLeaderTrigger(void* parent,void* node){
    if(!parent || !node) return false;
    try{
        auto a=history::action(lower(nodeString((Ptr)node+0x24)),true);
        if(!a) return false;
        auto owner=(Ptr)parent;
        auto oldSize=at(owner+12)-at(owner+8);
        callOriginalTriggerFactory(parent,node,0x636);
        auto end=at(owner+12);
        if(end && end-at(owner+8)==oldSize+4 && at(end-4) && at(at(end-4))==addr(triggerTable))
            configure(at(end-4),(Ptr)node,a,true);
        else log("historical_leader: unexpected trigger carrier");
        return true;
    }catch(...){log("historical_leader: trigger creation failed");return true;}
}
void installHistoricalLeaders(){
    nativeLeader::install();
    std::copy_n((Ptr*)(addr(effectTable)-4),15,effects);
    std::copy_n((Ptr*)(addr(triggerTable)-4),14,triggers);
    effects[1+4]=triggers[1+4]=(Ptr)&readField;
    effects[1+9]=(Ptr)&describe;
    effects[1+11]=(Ptr)&execute;
    triggers[1+6]=(Ptr)&check;
    triggers[1+10]=(Ptr)&describeCheck;
    log("historical_leader: effects, conditions and calendar ready");
}
string historicalLeaderTooltip(Ptr p){
    std::lock_guard lock(rosterLock);
    auto l=byNative(p);
    if(!l) return {};
    string text;
    auto line=[&](string value){
        if(!text.empty()) text+='\n';
        text+=value;
    };
    if(l->birth){
        line(gbk("年龄 ")+std::to_string(l->age(today()))+gbk(" 岁"));
        line(gbk("出生日期 ")+formatDate(l->birth));
    }
    if(l->death) line(gbk("指定死亡日期 ")+formatDate(l->death));
    if(!l->loyalty.empty()) line(gbk("效忠 ")+l->loyalty);
    if(l->rebelled) line(gbk("曾叛变"));
    if(l->defected) line(gbk("曾投奔外国"));
    return text;
}
void restoreHistoricalLeaders(history::Roster records){
    std::lock_guard lock(rosterLock);
    roster=std::move(records);
    if(!roster.empty()) log("historical_leader: restored %zu records",roster.size());
}
string saveHistoricalLeaders(){
    std::lock_guard lock(rosterLock);
    // Vanilla random deaths do not use the scripted removal effect. Reconcile
    // once at save time so a later game can safely reuse a native number.
    Roster snapshot;
    for(auto& [key,l]:roster){
        if(!l.dead && !nativeLeader::find(countryByTag(l.owner),l.nativeId,l.name)){
            l.dead=true;
            l.death=today();
        }
        if(!l.dead || !key.starts_with('@')) snapshot.emplace(key,l);
    }
    return history::serialize(snapshot);
}
bool protectHistoricalLeader(Ptr p) noexcept{
    try{
        std::lock_guard lock(rosterLock);
        auto l=byNative(p);
        return l && l->death>today();
    }catch(...){return false;}
}
void historicalLeaderDay(int day) noexcept{
    try{
        std::lock_guard lock(rosterLock);
        if(day<365 || day>lastDay) return;
        for(auto& [id,l]:roster){
            // A historical ID stays reserved after any death. Conditions
            // check actual roster membership, so an unscheduled vanilla
            // death does not need a full world search every game day.
            if(!l.due(day)) continue;
            auto country=countryByTag(l.owner);
            auto p=nativeLeader::find(country,l.nativeId,l.name);
            if(!p){
                l.dead=true;
            }else if(nativeLeader::kill(country,p)){
                l.dead=true;
                log("historical_leader: %s died on %s",id.c_str(),formatDate(day).c_str());
            }
        }
    }catch(...){log("historical_leader: daily processing failed");}
}
} // namespace v2
