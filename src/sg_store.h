#pragma once
#include "sg_model.h"

namespace v2::sg {
// Each line stands on its own. An array carries its length so a truncated
// save cannot silently turn into a shorter array, or an empty one.
inline constexpr string_view saveMarker="# athena_sgui_v1 ";
namespace store {
inline bool validValue(int value){return value>=-valueLimit && value<=valueLimit;}
inline bool number(string_view s,int& value){
    // Accept only the canonical decimal spelling emitted by serialize().
    if(s.empty() || (s.size()>1 && s[0]=='0') || s.starts_with("-0")) return false;
    auto end=s.data()+s.size();
    auto r=std::from_chars(s.data(),end,value);
    return r.ec==std::errc{} && r.ptr==end && validValue(value);
}
inline bool record(string_view line,Records* records){
    if(line.empty() || line.size()>128+12*arrayLimit || line.back()==' ') return false;
    auto word=[&](){
        auto end=line.find(' ');
        auto token=line.substr(0,end);
        line.remove_prefix(end==line.npos?line.size():end+1);
        return token;
    };
    auto tag=word(),kind=word(),key=word();
    int value=0;
    if(!validTag(tag) || !validKey(key) || !number(word(),value)) return false;
    if(kind=="var"){
        if(!line.empty()) return false;
        if(records) (*records)[string(tag)].vars[string(key)]=value;
        return true;
    }
    if(kind=="ai_day"){
        if(value<1 || !line.empty()) return false;
        if(records) (*records)[string(tag)].aiDays[string(key)]=value;
        return true;
    }
    if(kind!="array" || value<0 || size_t(value)>arrayLimit) return false;
    auto count=size_t(value);
    if(line.size()+1<count*2) return false;
    std::vector<int> values;
    if(records) values.reserve(count);
    for(size_t i=0;i<count;++i){
        if(!number(word(),value)) return false;
        if(records) values.push_back(value);
    }
    if(!line.empty()) return false;
    if(records) (*records)[string(tag)].arrays[string(key)]=std::move(values);
    return true;
}

// Recognize only entire comment lines outside quoted game strings. Reading
// and stripping use exactly the same grammar, including on the last line.
template<class Visit>
inline void scan(string_view text,Records* records,Visit visit){
    if(text.find(saveMarker)==text.npos) return;
    bool quoted=false;
    for(size_t i=0;i<text.size();){
        auto ch=text[i];
        if(ch=='"') quoted=!quoted;
        if(ch!='#' || quoted){++i;continue;}
        auto end=text.find_first_of("\r\n",i);
        if(end==text.npos) end=text.size();
        auto next=end;
        if(next<text.size() && text[next]=='\r') ++next;
        if(next<text.size() && text[next]=='\n') ++next;
        if(!i || text[i-1]=='\r' || text[i-1]=='\n'){
            auto line=text.substr(i,end-i);
            if(line.starts_with(saveMarker) && record(line.substr(saveMarker.size()),records)) visit(i,next);
        }
        i=next;
    }
}
} // namespace store

inline string serialize(const Records& records){
    string out;
    for(auto& [tag,data]:records){
        if(!validTag(tag)) continue;
        auto prefix=string(saveMarker)+tag;
        for(auto& [key,value]:data.vars)
            if(validKey(key) && store::validValue(value))
                out+=prefix+" var "+key+" "+std::to_string(value)+"\r\n";
        for(auto& [key,day]:data.aiDays)
            if(validKey(key) && day>0 && store::validValue(day))
                out+=prefix+" ai_day "+key+" "+std::to_string(day)+"\r\n";
        for(auto& [key,values]:data.arrays){
            if(!validKey(key) || values.size()>arrayLimit ||
               !std::all_of(values.begin(),values.end(),store::validValue)) continue;
            out+=prefix+" array "+key+" "+std::to_string(values.size());
            for(int value:values) out+=" "+std::to_string(value);
            out+="\r\n";
        }
    }
    return out;
}
inline Records readRecords(string_view data){
    Records records;
    store::scan(data,&records,[](size_t,size_t){});
    return records;
}
inline void stripRecords(string& data){
    // Compact retained spans once, even with thousands of stored variables.
    size_t first=0,write=0;
    auto keep=[&](size_t end){
        if(first<end && write!=first)
            string::traits_type::move(data.data()+write,data.data()+first,end-first);
        write+=end-first;
    };
    store::scan(data,nullptr,[&](size_t start,size_t next){
        keep(start);
        first=next;
    });
    keep(data.size());
    data.resize(write);
}
} // namespace v2::sg
