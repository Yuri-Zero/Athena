#pragma once
#include <algorithm>
#include <istream>
#include <map>
#include <string>
#include <string_view>
#include <vector>
namespace athena {
using std::string;
using std::string_view;
inline string trim(string_view s){
    auto begin=s.find_first_not_of(" \t\r\n");
    return begin==s.npos?string{}:string(s.substr(begin,s.find_last_not_of(" \t\r\n")-begin+1));
}
inline string lower(string_view s){
    string result(s);
    for(auto& c:result) if(c>='A' && c<='Z') c+=32;
    return result;
}
inline bool validId(string_view id){
    return !id.empty() && id.size()<=80 && id.front()!='.' && id.find("..")==id.npos &&
        id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")==id.npos;
}
inline bool pluginName(string_view name){
    if(!lower(name).ends_with(".dll") || !validId(name.substr(0,name.size()-4))) return false;
    auto stem=lower(name.substr(0,name.find('.')));
    return stem!="athena" && stem!="d3d9" && stem!="dinput8" && stem!="con" && stem!="aux" &&
           stem!="prn" && stem!="nul" && !(stem.size()==4 && (stem.starts_with("com") ||
           stem.starts_with("lpt")) && stem[3]>='0' && stem[3]<='9');
}
inline int flag(string_view value){
    string v=lower(trim(value));
    if(v=="yes" || v=="1" || v=="true" || v=="on") return 1;
    if(v=="no" || v=="0" || v=="false" || v=="off") return 0;
    return -1;
}
struct Entry {string name;bool enabled;};
struct Config {
    bool enabled=false;
    std::vector<Entry> plugins;
    std::vector<string> errors;
};
inline Config readConfig(std::istream& in){
    Config config;
    std::map<string,size_t> seen;
    bool hasEnable=false;
    string section,line;
    unsigned index=0;
    while(std::getline(in,line)){
        ++index;
        if(index==1 && line.starts_with("\xef\xbb\xbf")) line.erase(0,3);
        auto comment=line.find_first_of(";#");
        if(comment!=string::npos) line.resize(comment);
        line=trim(line);
        if(line.empty()) continue;
        auto warn=[&](const char* problem){
            config.errors.push_back("line "+std::to_string(index)+": "+problem);
        };
        if(line.front()=='['){
            section.clear();
            if(line.back()==']') section=lower(trim(string_view(line).substr(1,line.size()-2)));
            else warn("invalid section");
            continue;
        }
        if(section!="plugins" && section!="athena") continue;
        auto eq=line.find('=');
        if(eq==string::npos){warn("expected name=value");continue;}
        string name=trim(string_view(line).substr(0,eq));
        int value=flag(string_view(line).substr(eq+1));
        if(value<0) warn("invalid switch, disabled");
        if(section=="athena"){
            if(lower(name)=="enabled"){
                if(hasEnable) warn("duplicate Enabled, disabled");
                config.enabled=!hasEnable && value==1;
                hasEnable=true;
            }
            continue;
        }
        if(!pluginName(name)){warn("invalid plugin filename, skipped");continue;}
        auto [where,added]=seen.emplace(lower(name),config.plugins.size());
        if(!added){
            config.plugins[where->second].enabled=false;
            warn("duplicate plugin filename, disabled");
            continue;
        }
        config.plugins.push_back({name,value==1});
    }
    if(!hasEnable) config.errors.push_back("missing [Athena] Enabled, disabled");
    if(in.bad()) config.enabled=false;
    return config;
}
}
