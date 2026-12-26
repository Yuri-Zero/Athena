#pragma once
#include "historical_leaders.h"

namespace v2::campaign {
using history::Fields;
using history::Op;
using history::get;
using history::integer;
using history::number;

inline bool handles(Op op){return op>=Op::CreateArmy && op<=Op::ConvertReligion;}
// Use fixed point throughout. Splits round down and a full move transfers
// the remainder, without multiplying the whole balance by a POP size.
inline int64_t splitBalance(int64_t balance,int people,int size){
    if(balance<=0 || people<=0 || people>size) return 0;
    return balance/size*people+(balance%size)*people/size;
}
inline string field(Op op,string_view group,string key){
    if(group=="units") return "units."+key;
    if(!group.empty()) return key;
    if(op==Op::CreateArmy){
        if(key=="unit_value") return "strength";
        if(key=="location") return "province";
        if(key!="name" && key!="leader" && key!="strength" && key!="province")
            return "units."+key;
    }
    if(op==Op::MovePop && key=="from") return "province";
    if(op>=Op::MovePop && op<=Op::ConvertReligion && key=="to") return "target";
    return key;
}
inline int share(const Fields& f,int total){
    if(f.contains("amount")) return (std::min)(total,integer(f,"amount",0));
    int ratio=history::prestigeValue(get(f,"percentage","1"));
    return ratio<0?0:int((int64_t(total)*ratio+500)/1000);
}
inline bool dynamic(string_view value){
    return value.starts_with("var:") || value.starts_with("global:") || value.starts_with("root:") ||
           value.starts_with("gui:") || value.starts_with("native:") || value.starts_with("game:") ||
           value.starts_with("event_target:") || value.starts_with("global_event_target:");
}
inline bool validate(Op op,const Fields& f,string& error,bool allowDynamic=true){
    auto bad=[&](string key){error="invalid or missing "+key;return false;};
    auto pid=[](const string& v){
        int n=0;
        return v=="capital" || number(v,n,1,19999);
    };
    int total=0;
    if(f.contains("percentage") && f.contains("amount")) return bad("amount + percentage");
    for(auto& [k,v]:f){
        int n=0;
        const bool deferred=allowDynamic && dynamic(v);
        if(k=="province"){
            if(!deferred && !pid(v)) return bad(k);
        }else if(op==Op::CreateArmy){
            if(k=="name"){
                if(!history::validText(v) || history::trimName(v).empty()) return bad(k);
            }else if(k=="leader"){
                if(!cosmetic::validId(v)) return bad(k);
            }else if(k=="strength"){
                if(!deferred && !number(v,n,1,100000)) return bad(k);
            }else if(k.starts_with("units.") && cosmetic::validId(string_view(k).substr(6))){
                n=1;
                if((!deferred && !number(v,n,1,100)) || (total+=n)>100) return bad(k);
            }else return bad(k);
        }else if(k=="percentage"){
            if(!deferred && history::prestigeValue(v)<0) return bad(k);
        }else if(k=="target"){
            if(op==Op::TransferArmy){
                if(!deferred && (!history::validTag(v) || v=="REB")) return bad(k);
            }else if(op==Op::MovePop){
                if(!deferred && !pid(v)) return bad(k);
            }else if(!cosmetic::validId(v)) return bad(k);
        }else if(op==Op::TransferArmy){
            if((k!="leader_loyalty" && k!="leader_id") || !cosmetic::validId(v)) return bad(k);
        }else if(k=="amount"){
            if(!deferred && !number(v,n,1,INT_MAX)) return bad(k);
        }else if(k=="type" || k=="culture" || k=="religion"){
            if(!cosmetic::validId(v)) return bad(k);
        }else return bad(k);
    }
    if(op==Op::CreateArmy) return total>0 || bad("units");
    if(!f.contains("target")) return bad("target");
    if(op!=Op::TransferArmy && !f.contains("amount") && !f.contains("percentage"))
        return bad("amount or percentage");
    return true;
}
} // namespace v2::campaign
