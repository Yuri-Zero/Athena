#pragma once
#include "script.h"
#include <filesystem>

namespace v2::flags {
namespace fs=std::filesystem;
using Tags=std::map<string,string>;
struct Rule { string government, file; };
struct Definitions {
    std::vector<Rule> rules;
    Source cleaned;
    unsigned invalid=0;
};
inline bool symbol(const Token& t, string_view v){return !t.quoted && t.value==v;}
inline bool scalar(const Token& t){
    return !t.value.empty() && (t.quoted || (t.value!="{" && t.value!="}" && t.value!="="));
}
inline string keyPath(string_view value){
    auto s=lower(value);
    std::replace(s.begin(),s.end(),'\\','/');
    while(s.starts_with("./")) s.erase(0,2);
    if(s.starts_with("common/")) s.erase(0,7);
    return s;
}
// The file stem need not resemble the tag (e.g. ENG = "countries/United Kingdom.txt").
inline Tags readTags(string_view text){
    auto t=tokenize(text,false);
    Tags result;
    for(size_t i=0;i+2<t.size();i++){
        if(t[i].value.size()!=3 || !symbol(t[i+1],"=") || !scalar(t[i+2])) continue;
        auto file=keyPath(t[i+2].value);
        if(file.starts_with("countries/")) result[lower(t[i].value)]=std::move(file);
        i+=2;
    }
    return result;
}
inline Definitions readCountry(string_view text){
    auto t=tokenize(text,false);
    Definitions out;
    unsigned depth=0;
    for(size_t i=0;i<t.size();++i){
        if(symbol(t[i],"{")){++depth; continue;}
        if(symbol(t[i],"}")){if(depth) --depth; continue;}
        if(depth || t[i].quoted || lower(t[i].value)!="government_flag" ||
           i+2>=t.size() || !symbol(t[i+1],"=")) continue;
        size_t end=i+2;
        Rule rule;
        bool ok=symbol(t[end],"{");
        if(ok){
            unsigned nesting=1;
            while(++end<t.size()){
                if(symbol(t[end],"{")) ++nesting;
                if(symbol(t[end],"}") && !--nesting) break;
            }
            // Never consume the remaining parties or names after an unmatched opening brace.
            if(end==t.size()){++out.invalid;break;}
            for(size_t j=i+3;j<end;j+=3){
                if(j+2>=end || t[j].quoted || !symbol(t[j+1],"=") || !scalar(t[j+2])){
                    ok=false;break;
                }
                auto key=lower(t[j].value);
                if(key=="government_type") rule.government=lower(t[j+2].value);
                else if(key=="flag_file") rule.file=t[j+2].value;
                else ok=false;
            }
        }
        if(ok && !rule.government.empty() && !rule.file.empty()) out.rules.push_back(std::move(rule));
        else ++out.invalid;
        out.cleaned.edits.push_back({t[i].begin,t[end].end-t[i].begin,{}});
        i=end;
    }
    return out;
}
inline fs::path relativeAsset(std::wstring s){
    if(s.empty() || s.size()>512 || s.find_first_of(L":*?\"<>|\r\n")!=s.npos ||
       s.find(L'\0')!=s.npos || s.front()=='/' || s.front()=='\\') return {};
    std::replace(s.begin(),s.end(),L'\\',L'/');
    fs::path path;
    for(const auto& part:fs::path(s)){
        const auto& name=part.native();
        if(name==L".") continue;
        if(name==L".." || name.empty() || name.back()==L'.' || name.back()==L' ') return {};
        path/=part;
    }
    if(path.empty() || path.has_root_path()) return {};
    if(!path.has_extension()) path+=L".tga";
    auto ext=path.extension().wstring();
    if(_wcsicmp(ext.c_str(),L".tga") && _wcsicmp(ext.c_str(),L".png") &&
       _wcsicmp(ext.c_str(),L".dds") && _wcsicmp(ext.c_str(),L".bmp")) return {};
    if(_wcsicmp(path.begin()->c_str(),L"gfx")) path=fs::path(L"gfx/flags")/path;
    return path;
}
bool setCountryFlagOverride(unsigned country,const std::string& file,
                            const std::vector<fs::path>& roots,std::string& error);
bool clearCountryFlagOverride(unsigned country);
std::vector<std::pair<unsigned,std::string>> flagOverrideInputSnapshot();
}
