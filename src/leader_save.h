#pragma once
#include "historical_leaders.h"
#include <set>

namespace v2::history {
// Keep the game's own leader blocks authoritative. Additional data uses
// comment records so older versions never try to parse new save keywords.
inline constexpr string_view marker="# athena_leader_v2 ";
inline constexpr string_view previewMarker="# athena_leader_v1 ";
// An internal key cannot be a script ID. Ordinary officers never reserve
// an ID that a mod could later use in a historical definition.
inline string nativeKey(unsigned id){return "@"+std::to_string(id);}
inline string serialize(const Roster& roster){
    string data;
    for(auto& [id,l]:roster){
        data+=marker;
        data+=id+" "+l.owner+" "+std::to_string(l.nativeId);
        auto n=[&](int i){data+=" "+std::to_string(i);};
        n(int(l.admiral) | (l.dead<<1) | (l.rebelled<<2) | (l.defected<<3));
        n(l.birth);n(l.death);
        auto field=[&](string_view s){data+=' ';data+=s.empty()?"-":cosmetic::hexEncode(s);};
        field(l.name);field(l.portrait);field(l.personality);field(l.background);
        if(!l.loyalty.empty()) field(l.loyalty);
        data+="\r\n";
    }
    return data;
}
inline bool readRecord(string_view line,Leader& l,bool preview=false){
    auto next=[&](){
        size_t end=line.find(' ');
        auto s=line.substr(0,end);
        line=end==line.npos?string_view{}:line.substr(end+1);
        return s;
    };
    l.id=next();l.owner=next();
    int id=0,bits=0;
    if(!validTag(l.owner) ||
       !number(next(),id,1,0x7fffffff) || !number(next(),bits,0,15) ||
       !number(next(),l.birth,0,lastDay) || (l.birth && l.birth<365) || !number(next(),l.death,0,lastDay) ||
       (l.death && l.death<l.birth)) return false;
    const bool native=l.id==nativeKey(id);
    if(!native && !cosmetic::validId(l.id)) return false;
    if(preview) next(); // obsolete field from the development build
    l.nativeId=id;l.admiral=(bits&1)!=0;l.dead=(bits&2)!=0;
    l.rebelled=(bits&4)!=0;l.defected=(bits&8)!=0;
    auto field=[&](string& out){
        auto s=next();
        if(s=="-"){out.clear();return true;}
        if(!cosmetic::hexDecode(s,out)) return false;
        return native?out.find_first_of("\r\n\0",0,3)==out.npos:validText(out);
    };
    if(!field(l.name) || l.name.empty() || !field(l.portrait) ||
       !field(l.personality) || !field(l.background)) return false;
    if(!line.empty() && (preview || !field(l.loyalty) || !cosmetic::validId(l.loyalty) || !line.empty())) return false;
    if(!native && (!cosmetic::validId(l.personality) || !cosmetic::validId(l.background))) return false;
    return true;
}
inline Roster parseRoster(string_view data){
    Roster records;
    std::set<unsigned> live;
    for(auto prefix:{marker,previewMarker}) for(size_t p=data.find(prefix);p!=data.npos;p=data.find(prefix,p+prefix.size())){
        if(p && data[p-1]!='\n') continue;
        auto start=p+prefix.size();
        auto line=data.substr(start,data.find_first_of("\r\n",start)-start);
        Leader l;
        if(line.size()>4*8192+256 || !readRecord(line,l,prefix==previewMarker) || records.contains(l.id)) continue;
        if(l.dead || live.insert(l.nativeId).second) records.emplace(l.id,std::move(l));
    }
    return records;
}
inline void stripRoster(string& data){
    for(auto prefix:{marker,previewMarker}) for(size_t p=0;(p=data.find(prefix,p))!=data.npos;){
        if(p && data[p-1]!='\n'){p+=prefix.size();continue;}
        auto end=data.find('\n',p);
        data.erase(p,end==data.npos?data.npos:end+1-p);
    }
}
} // namespace v2::history
