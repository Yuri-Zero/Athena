#include "campaign_native.h"
#include "leader_native.h"
#include <array>

namespace v2::campaign {
namespace {
// Native 3.04 CN object layouts. Resolve definitions at execution time so
// starting another scenario never reuses pointers from the previous world.
constexpr Ptr kState=0x12588E8, kPopTypes=0x131BB34, kUnits=0x125FDD8;
constexpr Ptr kArmy=0xDF88CC, kRegiment=0xDF8884, kPop=0xE36428;
using One=void(__stdcall*)(Ptr);
using Method=void(__thiscall*)(Ptr,Ptr);
using Effect=void(__thiscall*)(Ptr,Ptr,Ptr);

Ptr province(unsigned id){
    Ptr state=at(addr(kState));
    if(!state || !id) return 0;
    auto a=at(state+0xACC),end=at(state+0xAD0);
    if(!a || end<=a || id>=(end-a)/4) return 0;
    Ptr p=at(a+4*id);
    return p && at(p+0x58)==id?p:0;
}
unsigned provinceId(const Fields& f,const char* field,Ptr country,unsigned fallback){
    if(!f.contains(field)) return fallback;
    if(f.at(field)=="capital") return country?at(country+0xBE4):0;
    return integer(f,field,0);
}
Ptr lookup(Ptr table,Ptr fn,Ptr key){
    if(!table || !at(table+4) || !at(table+8)) return 0;
    Ptr result;
    __asm {
        mov eax,table
        push key
        call fn
        mov result,eax
    }
    return result;
}
Ptr definition(Ptr global,const string& key){
    static_assert(sizeof(string)==24);
    Ptr fn=global==0x12587E8?0x4A2F70:global==0x125EA24?0x5677B0:0x5C2AD0;
    return lookup(at(addr(global)),addr(fn),(Ptr)&key);
}
void refresh(Ptr army){
    reinterpret_cast<One>(addr(0x5C68C0))(army);
    reinterpret_cast<One>(addr(0x5CAE80))(army);
}
void merge(Ptr from,Ptr recipientArmy){
    Ptr fn=addr(0x5D5BC0);
    __asm {
        mov eax,from
        push recipientArmy
        call fn
    }
    // Same cleanup as CMergeCommand, only the empty temporary is destroyed.
    if(!at(from+0x40)) reinterpret_cast<Method>(addr(0x68AA10))(at(addr(kState)),from);
}
void renameArmy(Ptr army,const string& name){
    Ptr fn=addr(0x5CDC70),key=(Ptr)&name;
    __asm {
        mov esi,army
        push key
        call fn
    }
}
void assignGeneral(Ptr army,Ptr general){
    reinterpret_cast<Method>(addr(0x5CBCC0))(army,general);
}
bool create(const Fields& f,Ptr country,Ptr context,Ptr param,history::Roster& roster,string& error){
    const auto pid=provinceId(f,"province",country,at(country+0xBE4));
    Ptr location=province(pid);
    if(!location || at(location+0x12C)!=at(country+0x20)){
        error="deployment province must belong to country";return false;
    }
    Ptr general=0;
    if(f.contains("leader")){
        auto it=roster.find(f.at("leader"));
        if(it!=roster.end() && !it->second.dead && !it->second.admiral)
            general=nativeLeader::find(country,it->second.nativeId,it->second.name);
        if(!general || at(general+0x88)){error="general unavailable or already assigned";return false;}
    }
    std::vector<Ptr> plan;
    for(auto& [key,value]:f) if(key.starts_with("units.")){
        auto type=definition(kUnits,key.substr(6));
        if(!type || !at<unsigned char>(type+0x39)){error="unknown or non-land "+key;return false;}
        plan.insert(plan.end(),integer(f,key,0),type);
    }
    if(plan.empty() || at<unsigned char>(country+0x7C0)){error="cannot create army now";return false;}
    std::array<Ptr,12> effect{};
    effect[0]=addr(0xE2AAF4);
    effect[8]=pid*1000;
    auto run=reinterpret_cast<Effect>(addr(0x886410));
    Ptr army=0;
    for(auto type:plan){
        effect[9]=type;
        auto tail=at(country+0x7B8);
        run((Ptr)effect.data(),context,param);
        auto last=at(country+0x7B8);
        auto unit=last && last!=tail?at(last):0;
        if(!unit || at(unit)!=addr(kArmy) || at(unit+0x40)!=1 || at(unit+0xDC)!=location){
            error="unexpected native sub_unit result";return false;
        }
        if(!army) army=unit;
        else merge(unit,army);
    }
    if(at(army+0x40)!=plan.size()){error="native merge incomplete";return false;}
    if(f.contains("name")) renameArmy(army,f.at("name"));
    if(general) assignGeneral(army,general);
    refresh(army);
    const int strength=integer(f,"strength",3000);
    for(Ptr n=at(army+0x38);n;n=at(n+8)) at(at(n)+0x3C)=strength;
    log("campaign: create_army province=%u regiments=%zu men=%u speed=%u leader=%u",pid,plan.size(),
        unsigned(plan.size())*strength,at(at(army+0xA4)+0xB8),general?at(general+12):0);
    return true;
}

// CCountry::AddUnit also updates the owner in every regiment. The secondary
// controller is independent for expeditionary forces, which we exclude.
void rehome(Ptr list,Ptr node,Ptr country,Ptr army){
    Ptr remove=addr(0x5F2AE0),addUnit=addr(0x513C80);
    __asm {
        mov esi,list
        push node
        call remove
        mov edi,country
        mov eax,army
        call addUnit
    }
    at(army+0xC8)=at(country+0x1C);
    at(army+0xCC)=at(country+0x20);
}
struct Candidate {
    Ptr node,army,general;
    history::Leader* record;
    struct Regiment { Ptr reg,stats; unsigned strength; };
    std::vector<Regiment> regiments;
};
bool collect(Candidate& c,Ptr destination){
    // Rebind each regiment to the receiving country's technology-adjusted
    // definition. The soldier POP and regiment IDs remain unchanged.
    auto tech=at(destination+0xBCC);
    if(!tech || !at(tech+0x310)) return false;
    auto count=at(c.army+0x40);
    for(Ptr n=at(c.army+0x38);n && c.regiments.size()<count;n=at(n+8)){
        Ptr r=at(n);
        if(!r || at(r)!=addr(kRegiment) || at(r+0x74)!=c.army || !at(r+0x38) || at<uint8_t>(n+12)) return false;
        auto type=lookup(at(addr(kUnits)),addr(0x5C2AD0),at(r+0x38)+8);
        if(!type || !at<uint8_t>(type+0x39)) return false;
        auto stats=at(at(tech+0x310)+4*at(type+0x24));
        if(!stats) return false;
        c.regiments.push_back({r,stats,at(r+0x3C)});
    }
    return count && c.regiments.size()==count;
}
bool transfer(const Fields& f,Ptr source,Ptr dest,history::Roster& roster,string& error){
    auto home=dest?province(at(dest+0xBE4)):0;
    if(!home || source==dest || at(home+0x12C)!=at(dest+0x20)){
        error="target must be another living country";return false;
    }
    if(at<uint8_t>(source+0x7C0) || at<uint8_t>(dest+0x7C0)){
        error="busy country unit list";return false;
    }
    auto pid=provinceId(f,"province",source,0);
    if(f.contains("province") && !province(pid)){error="invalid location";return false;}
    std::vector<Candidate> choices;
    auto left=at(source+0x7BC),owner=at(source+0x20);
    for(auto node=at(source+0x7B4);node && left;node=at(node+8),--left){
        auto a=at(node);
        if(at<uint8_t>(node+12) || !a || at(a)!=addr(kArmy) || !at(a+0xDC) ||
           at(a+0xC4)!=owner || (at(a+0xCC) && at(a+0xCC)!=owner) ||
           at(a+0x70) || at(a+0x74) || at(a+0x138) || at(a+0x1B4) ||
           at<uint8_t>(a+0x78) || at<uint8_t>(a+0x104) ||
           at<uint8_t>(a+0x48) || (pid && at(at(a+0xDC)+0x58)!=pid)) continue;
        auto general=at(a+0xD8);
        history::Leader* record=nullptr;
        if(general && at(general)==addr(0xE02694)){
            if(at(general+0x88)!=a || at(general+0xB0) || nativeLeader::find(source,at(general+12))!=general) continue;
            string_view sourceTag(reinterpret_cast<const char*>(source+0x1C),3);
            for(auto& [id,l]:roster) if(!l.dead && l.owner==sourceTag && l.nativeId==at(general+12) && l.name==nativeLeader::name(general)){
                record=&l;break;
            }
        }else general=0;
        if(f.contains("leader_loyalty") && (!record || record->loyalty!=f.at("leader_loyalty"))) continue;
        if(f.contains("leader_id") && (!record || record->id!=f.at("leader_id"))) continue;
        Candidate c{node,a,general,record,{}};
        if(collect(c,dest)) choices.push_back(std::move(c));
    }
    std::stable_sort(choices.begin(),choices.end(),[](auto& a,auto& b){
        return at(a.army+0x14)<at(b.army+0x14);
    });
    const int requested=share(f,int(choices.size()));
    int done=0,regiments=0;
    int64_t men=0;
    for(auto& c:choices){
        if(done==requested) break;
        if(c.general && !nativeLeader::transfer(c.general,source,dest)) continue;
        rehome(source+0x7B4,c.node,dest,c.army);
        if(c.general) assignGeneral(c.army,c.general);
        if(c.record){
            c.record->owner=f.at("target");
            c.record->defected=true;
        }
        for(auto& r:c.regiments) at(r.reg+0x38)=r.stats;
        refresh(c.army);
        // Recomputing stats clamps oversized event regiments. Preserve the
        // exact current strength, including existing unit_value overrides.
        for(auto& r:c.regiments){
            at(r.reg+0x3C)=r.strength;
            ++regiments;
            men+=r.strength;
        }
        ++done;
    }
    log("campaign: transfer_army target=%s eligible=%zu moved=%d regiments=%d men=%lld",
        f.at("target").c_str(),choices.size(),done,regiments,men);
    if(done!=requested){error="general transfer failed";return false;}
    return true;
}

// CPop::SetSize updates the workforce for supported professions. Never
// unlink a live POP during a native any_pop iteration.
void resizePop(Ptr population,int count){
    Ptr fn=addr(0x955FD0);
    __asm {
        mov esi,population
        mov eax,count
        call fn
    }
}
void copyPop(Ptr dest,Ptr source){
    Ptr fn=addr(0x955A00);
    __asm {
        mov edi,source
        mov esi,dest
        call fn
    }
}
constexpr int maxPop=2000000;
struct Population {
    Ptr province,type,culture,religion;
    bool matches(Ptr p) const {
        return (!type || at(p+0x68)==type) && (!culture || at(p+0x6C)==culture) &&
               (!religion || at(p+0x70)==religion);
    }
};
template<class Visit>
bool enumerate(const Population& filter,Visit visit){
    auto types=at(addr(kPopTypes));
    if(!types || !filter.province || !at(filter.province+0x194)) return false;
    unsigned count=(at(types+16)-at(types+12))/4;
    if(!count || count>1024) return false;
    unsigned first=0;
    if(filter.type){
        first=at(filter.type+0x28);
        if(first>=count) return false;
        count=first+1;
    }
    for(unsigned i=first;i<count;++i){
        auto bucket=at(filter.province+0x194)+16*i;
        unsigned left=at(bucket+8);
        for(Ptr p=at(bucket);p && left;p=at(p+0x27C),--left){
            if(at(p)!=addr(kPop) || at(p+0x64)!=filter.province) return false;
            if(!at<uint8_t>(p+0x280) && filter.matches(p)) visit(p);
        }
    }
    return true;
}
Ptr recipient(const Population& dest,Ptr source,int amount){
    Ptr match=0;
    if(!enumerate(dest,[&](Ptr p){
        if(!match && at<int>(p+0x58)>0 && at<int>(p+0x58)<=maxPop-amount) match=p;
    })) return 0;
    if(match) return match;
    using NewPop=Ptr(__stdcall*)(Ptr,Ptr);
    auto result=reinterpret_cast<NewPop>(addr(0x4B8D30))(dest.province,dest.type);
    if(!result || at(result)!=addr(kPop) || at(result+0x68)!=dest.type) return 0;
    copyPop(result,source);
    at(result+0x6C)=dest.culture;
    at(result+0x70)=dest.religion;
    return result;
}
bool populations(Op op,const Fields& f,Ptr country,Ptr context,string& error){
    auto scoped=at(context+0x14);
    if(scoped && at(scoped)!=addr(kPop)) scoped=0;
    unsigned pid=provinceId(f,"province",country,at(context+0x10));
    if(scoped && !f.contains("province") && at(scoped+0x64)) pid=at(at(scoped+0x64)+0x58);
    Population filter{province(pid),0,0,0};
    if(!filter.province || !at(filter.province+0x12C) ||
       (scoped && at(scoped+0x64)!=filter.province)){
        error="expected a settled source province or POP";return false;
    }
    if(f.contains("type")) filter.type=definition(kPopTypes,f.at("type"));
    if(f.contains("culture")) filter.culture=definition(0x12587E8,f.at("culture"));
    if(f.contains("religion")) filter.religion=definition(0x125EA24,f.at("religion"));
    if((f.contains("type") && !filter.type) || (f.contains("culture") && !filter.culture) ||
       (f.contains("religion") && !filter.religion)){
        error="unknown POP filter";return false;
    }
    auto& key=f.at("target");
    Ptr target=op==Op::MovePop?province(provinceId(f,"target",country,0)):
        definition(op==Op::ConvertCulture?0x12587E8:op==Op::ConvertReligion?0x125EA24:kPopTypes,key);
    if(!target || (op==Op::MovePop && (!at(target+0x12C) || target==filter.province))){
        error="invalid or identical destination";return false;
    }
    std::vector<std::pair<Ptr,Population>> sources;
    int total=0;
    // Freeze the sources before allocating any target POPs. An amount is
    // a single budget across all matches, never an amount per bucket.
    if(!enumerate(filter,[&](Ptr p){
        int size=at<int>(p+0x58);
        if((scoped && p!=scoped) || size<1 || size>maxPop) return;
        Population dest{filter.province,at(p+0x68),at(p+0x6C),at(p+0x70)};
        switch(op){
        case Op::MovePop:dest.province=target;break;
        case Op::ConvertType:dest.type=target;break;
        case Op::ConvertCulture:dest.culture=target;break;
        case Op::ConvertReligion:dest.religion=target;break;
        default:return;
        }
        if(dest.province==filter.province && dest.matches(p)) return;
        // Farmers/labourers are paired by RGO. Do not silently turn a
        // requested conversion into a different profession.
        using ActualType=Ptr(__cdecl*)(Ptr,Ptr);
        auto actual=reinterpret_cast<ActualType>(addr(0x4B8C80))(dest.type,dest.province);
        if(op==Op::ConvertType && actual!=dest.type) return;
        if(op==Op::MovePop) dest.type=actual;
        if(size>INT_MAX-total) return;
        total+=size;
        sources.emplace_back(p,dest);
    })){error="invalid POP list";return false;}
    const int requested=share(f,total);
    int moved=0;
    for(auto& [p,dest]:sources){
        if(moved==requested) break;
        int before=at<int>(p+0x58);
        int take=(std::min)(before,requested-moved);
        auto other=recipient(dest,p,take);
        if(!other || other==p){error="could not create destination POP";return false;}
        int previous=at<int>(other+0x58);
        resizePop(p,before-take);
        resizePop(other,previous+take);
        if(at<int>(p+0x58)!=before-take || at<int>(other+0x58)!=previous+take){
            resizePop(p,before);resizePop(other,previous);
            error="population size invariant failed";return false;
        }
        // These are the two fixed-point balances split by stock promotion.
        // Leave a rounding remainder with the source, including on repeats.
        for(unsigned offset:{0x180u,0x250u}){
            auto& src=at<int64_t>(p+offset);
            auto& dst=at<int64_t>(other+offset);
            auto delta=splitBalance(src,take,before);
            if(dst<=INT64_MAX-delta){src-=delta;dst+=delta;}
        }
        moved+=take;
    }
    log("campaign: POP province=%u target=%s sources=%zu eligible=%d changed=%d",pid,key.c_str(),sources.size(),total,moved);
    return true;
}
} // namespace

bool execute(Op op,const Fields& f,Ptr country,Ptr destination,Ptr context,Ptr param,
             history::Roster& roster,string& error){
    if(!context || !at(addr(kState))){error="no world";return false;}
    if(op>=Op::MovePop && op<=Op::ConvertReligion) return populations(op,f,country,context,error);
    if(!country){error="expected country scope";return false;}
    if(op==Op::CreateArmy) return create(f,country,context,param,roster,error);
    if(op==Op::TransferArmy) return transfer(f,country,destination,roster,error);
    error="unknown action";return false;
}
} // namespace v2::campaign
