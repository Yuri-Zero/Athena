#pragma once
#include "government_flags.h"
#include <optional>

namespace v2::cosmetic {
struct Appearance {
    string name, adjective, flag;
    std::optional<uint32_t> color; // 0xRRGGBB, including black
};
// The map caches the large country name and the adjective used on outlying
// territories separately from province names, flags and the political colours.
inline bool labelChanged(const Appearance& before,const Appearance& after) {
    return before.name!=after.name || before.adjective!=after.adjective;
}
inline bool markCountryLabel(uintptr_t first,uintptr_t last,unsigned index) {
    if(!first || last<=first || !index || index>=last-first) return false;
    reinterpret_cast<unsigned char*>(first)[index]=1;
    return true;
}
using Catalog = std::map<string,Appearance>;
inline bool validId(string_view id) {
    return !id.empty() && id.size()<=96 &&
        id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-.")==id.npos;
}
inline bool readColor(const std::vector<Token>& t,size_t start,size_t end,uint32_t& rgb) {
    if(start+5>end || !flags::symbol(t[start],"{") || !flags::symbol(t[start+4],"}")) return false;
    rgb=0;
    for(size_t i=start+1;i<start+4;++i) {
        auto part=t[i].value;
        unsigned n=0;
        auto last=part.data()+part.size();
        auto [p,err]=std::from_chars(part.data(),last,n);
        if(t[i].quoted || err!=std::errc{} || p!=last || n>255) return false;
        rgb=(rgb<<8)|n;
    }
    return true;
}

inline bool readAppearance(const std::vector<Token>& t,size_t i,size_t end,Appearance& value) {
    if(i==end) return false;
    while(i<end) {
        if(i+2>=end || t[i].quoted || !flags::symbol(t[i+1],"=")) return false;
        auto key=lower(t[i].value);
        i+=2;
        if(key=="color") {
            uint32_t rgb=0;
            if(value.color || !readColor(t,i,end,rgb)) return false;
            value.color=rgb;
            i+=5;
            continue;
        }
        string* field=nullptr;
        if(key=="name") field=&value.name;
        if(key=="adjective") field=&value.adjective;
        if(key=="flag") field=&value.flag;
        if(!field || !field->empty() || !flags::scalar(t[i])) return false;
        auto s=t[i].value;
        if(s.size()>4096 || s.find('\0')!=s.npos || s.find_first_not_of(" \t\r\n")==s.npos ||
           (t[i].quoted && t[i].end-t[i].begin!=s.size()+2)) return false;
        *field=s;
        ++i;
    }
    return true;
}

// Called in increasing precedence order. A malformed entry never overwrites
// an earlier valid one, and nested braces stay local to the current preset.
template<class Report>
void parseDefinitions(string_view text,Catalog& result,Report report) {
    auto t=tokenize(text,false);
    size_t i=0;
    while(i<t.size()) {
        size_t start=i;
        auto id=t[i++].value;
        if(i>=t.size() || !flags::symbol(t[i],"=")) {
            report(t[start].begin,id,"expected '='");
            continue;
        }
        ++i;
        if(i>=t.size() || !flags::symbol(t[i],"{")) {
            report(t[start].begin,id,"expected a block");
            if(i<t.size()) ++i;
            continue;
        }
        size_t first=++i;
        unsigned depth=1;
        for(;i<t.size() && depth;++i) {
            if(flags::symbol(t[i],"{")) ++depth;
            else if(flags::symbol(t[i],"}")) --depth;
        }
        Appearance value;
        if(depth || !validId(id) || !readAppearance(t,first,i-1,value)) {
            report(t[start].begin,id,"invalid preset, check ID, fields and RGB");
            continue;
        }
        if(!result.insert_or_assign(string(id),std::move(value)).second)
            report(t[start].begin,id,"overrides an earlier preset");
    }
}

// New saves store a preset ID. The legacy bytes are only for an unconverted
// 0.15 save, and are never mixed into a selected preset.
struct Selection {
    string id, legacyName, legacyFlag;
};
using Records=std::map<string,Selection>;

// File reads can be previews. Only a completed game load consumes the data.
// Switching to history, consuming a save or starting another read retires
// the previous token, including a read that is still in progress.
class SaveTransition {
    uint64_t generation=0;
    Records pending;
public:
    uint64_t reset(){
        pending.clear();
        return ++generation;
    }
    bool stage(uint64_t token,Records records){
        if(token!=generation) return false;
        pending=std::move(records);
        return true;
    }
    Records take(){
        Records result;
        result.swap(pending);
        ++generation;
        return result;
    }
};
inline bool validTag(string_view tag) {
    return tag.size()==3 && validId(tag);
}
inline string trim(string_view s) {
    size_t a=s.find_first_not_of(" \t\r\n");
    if(a==s.npos) return {};
    return string(s.substr(a,s.find_last_not_of(" \t\r\n")-a+1));
}
constexpr string_view kSaveBlockMarker = "athena_v2extend_country_customization";

inline std::string hexEncode(string_view bytes){
    static constexpr char digits[]="0123456789ABCDEF";
    std::string result;
    result.reserve(bytes.size()*2);
    for(unsigned char c:bytes){
        result.push_back(digits[c>>4]);
        result.push_back(digits[c&0x0F]);
    }
    return result;
}

inline bool hexDecode(string_view text,std::string& result){
    if(text.empty() || text.size()%2 || text.size()>0x2000) return false;
    auto value=[](char c)->int{
        if(c>='0'&&c<='9') return c-'0';
        if(c>='A'&&c<='F') return c-'A'+10;
        if(c>='a'&&c<='f') return c-'a'+10;
        return -1;
    };
    result.clear();
    result.reserve(text.size()/2);
    for(size_t i=0;i<text.size();i+=2){
        int hi=value(text[i]),lo=value(text[i+1]);
        if(hi<0||lo<0) return false;
        result.push_back(static_cast<char>((hi<<4)|lo));
    }
    return true;
}

inline string buildSaveBlock(const Records& entries) {
    string names,flags,ids;
    for(const auto& [tag,entry]:entries) {
        if(!validTag(tag)) continue;
        auto prefix="\t\t"+tag+"=";
        if(!entry.id.empty()) {
            if(validId(entry.id)) ids+=prefix+entry.id+"\r\n";
            continue;
        }
        if(!entry.legacyName.empty()) names+=prefix+hexEncode(entry.legacyName)+"\r\n";
        if(!entry.legacyFlag.empty()) flags+=prefix+hexEncode(entry.legacyFlag)+"\r\n";
    }
    if(names.empty() && flags.empty() && ids.empty()) return {};
    string block=string(kSaveBlockMarker)+"=\r\n{\r\n";
    if(!ids.empty()) block+="\tcosmetic_tags=\r\n\t{\r\n"+ids+"\t}\r\n";
    if(!names.empty()) block+="\tnames=\r\n\t{\r\n"+names+"\t}\r\n";
    if(!flags.empty()) block+="\tflags=\r\n\t{\r\n"+flags+"\t}\r\n";
    return block+"}\r\n";
}

// Only consider the exact top-level line emitted by this plugin. Never
// interpret another mod's trailing fields as Athena data or erase them.
inline bool saveRange(string_view data,size_t& pos,size_t& end) {
    pos=data.rfind(kSaveBlockMarker);
    while(pos!=data.npos) {
        auto after=pos+kSaveBlockMarker.size();
        if((!pos || data[pos-1]=='\n') && data.substr(after,1)=="=") {
            auto open=data.find_first_not_of(" \r\n\t",after+1);
            if(open==data.npos || data[open]!='{') return false;
            unsigned depth=1;
            for(size_t i=open+1;i<data.size();++i) {
                if(data[i]=='{') ++depth;
                if(data[i]=='}' && !--depth) {
                    end=i+1;
                    if(end<data.size() && data[end]=='\r') ++end;
                    if(end<data.size() && data[end]=='\n') ++end;
                    return true;
                }
                if(data[i]=='"' || data[i]=='#') return false;
            }
            return false;
        }
        pos=pos?data.rfind(kSaveBlockMarker,pos-1):data.npos;
    }
    return true;
}
inline bool stripSaveBlock(string& data) {
    size_t pos,end;
    if(!saveRange(data,pos,end)) return false;
    if(pos!=data.npos) data.erase(pos,end-pos);
    return true;
}
inline Records parseSaveBlock(string_view data) {
    size_t pos,end;
    Records records;
    if(!saveRange(data,pos,end) || pos==data.npos) return records;
    auto t=tokenize(data.substr(pos,end-pos),false);
    if(t.size()<4 || t.front().value!=kSaveBlockMarker) return {};
    for(size_t i=3;i+2<t.size();) {
        auto section=t[i].value;
        if(!flags::symbol(t[i+1],"=") || !flags::symbol(t[i+2],"{")) break;
        i+=3;
        while(i+2<t.size() && !flags::symbol(t[i],"}")) {
            auto tag=t[i].value;
            if(!flags::symbol(t[i+1],"=")) return {};
            auto value=t[i+2].value;
            i+=3;
            if(!validTag(tag)) continue;
            if(section=="cosmetic_tags" && validId(value)) {
                records[string(tag)]={string(value),{},{}};
            } else if(section=="names" || section=="flags") {
                string bytes;
                if(!hexDecode(value,bytes) || bytes.find('\0')!=bytes.npos) continue;
                auto& entry=records[string(tag)];
                if(entry.id.empty()) (section=="names"?entry.legacyName:entry.legacyFlag)=std::move(bytes);
            }
        }
        if(i>=t.size() || !flags::symbol(t[i],"}")) return {};
        ++i;
    }
    return records;
}
} // namespace v2::cosmetic
