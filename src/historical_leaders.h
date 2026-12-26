#pragma once
#include "cosmetic_tags.h"
#include <climits>

namespace v2::history {
// CDate counts hours from year -5000. The simulation has no leap days.
constexpr int epoch=5000*365*24;
constexpr int months[]={31,28,31,30,31,30,31,31,30,31,30,31};
constexpr int lastDay=10000*365-1;
inline bool number(string_view text,int& value,int lo,int hi){
    if(text.empty()) return false;
    int n=0;
    auto r=std::from_chars(text.data(),text.data()+text.size(),n);
    if(r.ec!=std::errc{} || r.ptr!=text.data()+text.size() || n<lo || n>hi) return false;
    value=n;
    return true;
}
inline int date(string_view text){
    auto a=text.find('.');
    if(a==text.npos) return 0;
    auto b=text.find('.',a+1);
    int y,m,d;
    if(b==text.npos || !number(text.substr(0,a),y,1,9999) ||
       !number(text.substr(a+1,b-a-1),m,1,12) || !number(text.substr(b+1),d,1,months[m-1])) return 0;
    for(int i=1;i<m;++i) d+=months[i-1];
    return y*365+d-1;
}
inline string formatDate(int day){
    int d=day%365,m=0;
    while(m<11 && d>=months[m]) d-=months[m++];
    return std::to_string(day/365)+"."+std::to_string(m+1)+"."+std::to_string(d+1);
}
inline bool validTag(string_view tag){
    return tag.size()==3 && tag.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==tag.npos;
}
inline int prestigeValue(string_view s){
    if(s.starts_with('+')) s.remove_prefix(1);
    if(s.find_first_not_of("0123456789.")!=s.npos) return -1;
    int whole=0,fraction=0;
    auto dot=s.find('.');
    if(!number(s.substr(0,dot),whole,0,1)) return -1;
    if(dot!=s.npos){
        auto decimals=s.substr(dot+1);
        if(decimals.size()>3 || !number(decimals,fraction,0,999)) return -1;
        for(size_t i=decimals.size();i<3;i++) fraction*=10;
    }
    int v=whole*1000+fraction;
    return v<=1000?v:-1;
}
using Fields=std::map<string,string,std::less<>>;
inline string get(const Fields& f,string_view k,string fallback={}){
    auto i=f.find(k);
    return i==f.end()?fallback:i->second;
}
struct Leader {
    string id,name,owner,portrait,personality,background,loyalty;
    bool admiral=false,dead=false,rebelled=false,defected=false;
    unsigned nativeId=0;
    int birth=0,death=0;
    int age(int day) const {return (day-birth)/365;}
    bool due(int day) const {return !dead && death && day>=death;}
};
using Roster=std::map<string,Leader>;
using Catalog=std::map<string,Fields>;
enum class Op {
    Definition,Death,Portrait,Traits,Rebel,Defect,Loyalty,
    CreateArmy,TransferArmy,MovePop,ConvertType,ConvertCulture,ConvertReligion,
    Has,Exists,Appeared,Named
};
struct Action {const char* name; Op op; const char* label; const char* keys;};
inline constexpr Action definition{"",Op::Definition,"","name type country portrait birth_date age death_date personality background prestige loyalty"};
inline constexpr Action actions[]={
    {"set_leader_death_date",Op::Death,"设置死亡日期","death_date"},
    {"set_leader_portrait",Op::Portrait,"更换将领肖像","portrait"},
    {"set_leader_traits",Op::Traits,"调整将领特质","personality background"},
    {"rebel_leader",Op::Rebel,"将领叛变",""},
    {"defect_leader",Op::Defect,"将领投奔外国","target"},
    {"set_leader_loyalty",Op::Loyalty,"设置将领效忠派系","loyalty"},
    {"create_army",Op::CreateArmy,"组建陆军",""},
    {"transfer_army",Op::TransferArmy,"陆军转移至",""},
    {"move_pop",Op::MovePop,"人口迁往",""},
    {"convert_pop_amount",Op::ConvertType,"人口转职为",""},
    {"convert_pop_culture",Op::ConvertCulture,"人口文化转为",""},
    {"convert_pop_religion",Op::ConvertReligion,"人口宗教转为",""},
    {"has_historical_leader",Op::Has,"本国拥有将领","age max_age personality background type rebelled defected loyalty"},
    {"historical_leader_exists",Op::Exists,"在世将领","country age max_age personality background type rebelled defected loyalty"},
    {"historical_leader_has_appeared",Op::Appeared,"将领曾登场",""},
    {"has_leader_named",Op::Named,"本国拥有将领","name"},
};
inline const Action* action(string_view name,bool trigger){
    for(auto& a:actions) if((a.op>=Op::Has)==trigger && name==a.name) return &a;
    return nullptr;
}
inline string_view trimName(string_view value){
    const auto first=value.find_first_not_of(" \t");
    if(first==value.npos) return {};
    return value.substr(first,value.find_last_not_of(" \t")-first+1);
}
inline bool validText(string_view s){
    return !s.empty() && s.size()<=128 && s.find_first_of("\r\n\"")==s.npos &&
           s.find('\0')==s.npos;
}
inline bool validate(const Action& a,const Fields& f,string& error){
    auto bad=[&](string key){error="missing or invalid "+key;return false;};
    const bool effect=a.op>Op::Definition && a.op<Op::Has;
    if(f.contains("id") && !cosmetic::validId(f.at("id"))) return bad("id");
    if(effect){
        if(int(f.contains("id"))+f.contains("name")+f.contains("leader_id")!=1)
            return bad("exactly one of id, name, leader_id");
    }else if(a.op==Op::Named){
        if(f.contains("id") || !f.contains("name")) return bad("name");
    }else if(a.op!=Op::Definition && !f.contains("id")) return bad("id");
    string allowed=string(" ")+a.keys+" ";
    if(effect) allowed+="name leader_id ";
    for(auto& [key,v]:f){
        if(key=="id") continue;
        if(!cosmetic::validId(key) || allowed.find(" "+key+" ")==string::npos || !validText(v)) return bad(key);
        int n=0;
        if(key=="name" && trimName(v).empty()) return bad(key);
        if(key=="leader_id" && !number(v,n,1,INT_MAX)) return bad(key);
        if((key=="age" || key=="max_age") && !number(v,n,0,9999)) return bad(key);
        if(key=="prestige" && prestigeValue(v)<0) return bad(key);
        if((key=="country" || key=="target") && !validTag(v)) return bad(key);
        if(key=="target" && v=="REB") return bad("target (use rebel_leader for REB)");
        if(key=="type" && v!="general" && v!="admiral") return bad(key);
        if((key=="rebelled" || key=="defected") && v!="yes" && v!="no") return bad(key);
        if((key=="personality" || key=="background" || key=="loyalty") && !cosmetic::validId(v)) return bad(key);
        if(key=="birth_date" && !date(v)) return bad(key);
        if(key=="death_date" && !date(v) && v!="none") return bad(key);
    }
    if(f.contains("birth_date") && f.contains("age")) return bad("birth_date + age");
    if(a.op==Op::Traits){
        return f.contains("personality") || f.contains("background") || bad("trait");
    }
    if(a.op==Op::Death || a.op==Op::Portrait || a.op==Op::Defect || a.op==Op::Loyalty)
        if(!f.contains(a.keys)) return bad(a.keys);
    return true;
}
inline int integer(const Fields& f,string_view k,int fallback){
    auto it=f.find(k);
    if(it!=f.end()) number(it->second,fallback,0,INT_MAX);
    return fallback;
}
// A plain native effect is left untouched unless a single preset matches
// its name, country and branch. Only explicit script fields override presets.
inline bool extendDefinition(Fields& input,const Catalog& defs,string_view country,bool admiral,string& error){
    const string branch=admiral?"admiral":"general";
    const Fields* preset=nullptr;
    if(input.contains("id")){
        auto it=defs.find(input.at("id"));
        if(it!=defs.end()) preset=&it->second;
    }else if(input.contains("name")){
        for(auto& [id,def]:defs){
            if(trimName(def.at("name"))!=trimName(input.at("name")) || get(def,"type","general")!=branch ||
               (def.contains("country") && def.at("country")!=country)) continue;
            if(preset){preset=nullptr;break;}
            preset=&def;
        }
    }
    if(!preset && std::all_of(input.begin(),input.end(),[](auto& item){
        return item.first=="name" || item.first=="personality" || item.first=="background";
    })) return true;
    if(preset){
        if(get(*preset,"type","general")!=branch){error="wrong branch";return false;}
        Fields merged=*preset;
        if(input.contains("age")) merged.erase("birth_date");
        if(input.contains("birth_date")) merged.erase("age");
        for(auto& [key,value]:input) merged[key]=value;
        input=std::move(merged);
    }
    input["type"]=branch;
    return true;
}
inline bool makeLeader(Leader& l,const Fields& f,string_view country,int day,string& error){
    if(!validate(definition,f,error)) return false;
    if(!f.contains("name")){error="missing name or unknown definition";return false;}
    if(get(f,"country",string(country))!=country){error="wrong country";return false;}
    l={};
    l.id=get(f,"id");l.owner=country;l.name=f.at("name");
    l.admiral=get(f,"type")=="admiral";
    l.portrait=get(f,"portrait");
    l.loyalty=get(f,"loyalty");
    l.personality=get(f,"personality","no_personality");
    l.background=get(f,"background","no_background");
    l.birth=f.contains("birth_date")?date(f.at("birth_date")):day-365*integer(f,"age",30);
    l.death=date(get(f,"death_date"));
    if(l.birth<365 || l.birth>day || l.due(day)){error="outside lifetime";return false;}
    return true;
}
inline bool matches(const Leader& l,const Fields& f,int day){
    if(l.dead) return false;
    if(f.contains("age") || f.contains("max_age")){
        if(!l.birth || l.age(day)<integer(f,"age",0) || l.age(day)>integer(f,"max_age",9999)) return false;
    }
    auto eq=[&](string_view key,string_view expected){
        auto it=f.find(key);return it==f.end() || it->second==expected;
    };
    return eq("country",l.owner) && eq("type",l.admiral?"admiral":"general") &&
        eq("personality",l.personality) && eq("background",l.background) && eq("loyalty",l.loyalty) &&
        eq("rebelled",l.rebelled?"yes":"no") && eq("defected",l.defected?"yes":"no");
}
// Apply to a copy. Commit only after the corresponding native operation succeeds.
inline bool change(Leader& l,Op op,const Fields& f,int day){
    if(l.dead) return false;
    switch(op){
    case Op::Death:{
        int when=date(f.at("death_date"));
        if(when && when<l.birth) return false;
        l.death=when;
        if(l.due(day)) l.dead=true;
        break;
    }
    case Op::Portrait:l.portrait=f.at("portrait");break;
    case Op::Loyalty:l.loyalty=f.at("loyalty");break;
    case Op::Traits:
        if(f.contains("personality")) l.personality=f.at("personality");
        if(f.contains("background")) l.background=f.at("background");
        break;
    case Op::Rebel:
        if(l.owner=="REB") return false;
        l.owner="REB";l.rebelled=true;break;
    case Op::Defect:
        if(l.owner==f.at("target")) return false;
        l.owner=f.at("target");l.defected=true;break;
    default:return false;
    }
    return true;
}
template<class Report>
void parseDefinitions(string_view text,Catalog& result,Report report){
    auto t=tokenize(text,false);
    for(size_t i=0;i<t.size();){
        size_t start=i;
        if(i+2>=t.size() || !flags::symbol(t[i+1],"=") || !flags::symbol(t[i+2],"{")){
            report(t[i].begin,"expected ID = { ... }");return;
        }
        string id(t[i].value);
        Fields f{{"id",id}};
        i+=3;
        int depth=1;
        bool invalid=false;
        while(i<t.size() && depth){
            if(flags::symbol(t[i],"}")){--depth;++i;continue;}
            if(flags::symbol(t[i],"{")){++depth;++i;invalid=true;continue;}
            if(depth!=1 || i+2>=t.size() || !flags::symbol(t[i+1],"=") || !flags::scalar(t[i+2])){
                invalid=true;++i;continue;
            }
            if(t[i+2].quoted && text[t[i+2].end-1]!='"') invalid=true;
            if(!f.emplace(lower(t[i].value),t[i+2].value).second) invalid=true;
            i+=3;
        }
        string error;
        if(invalid || depth || !f.contains("name") || !validate(definition,f,error)){
            report(t[start].begin,error.empty()?"invalid historical leader block":error);continue;
        }
        result.insert_or_assign(id,std::move(f));
    }
}
} // namespace v2::history
