#pragma once
#include "sg_logic.h"
namespace v2::sg {
inline bool writesTemporary(const Node& node){
    if(node.native>=0) return false;
    if(assignment(lower(node.key)) && lower(node.key).find("temp_")!=string::npos) return true;
    return std::any_of(node.children.begin(),node.children.end(),writesTemporary);
}
// Temporary computations feed both the list and later properties. Run them
// once for the window or once per row, even if the control has several clicks.
using CheckBlock=bool(*)(Context&,const Node&);
struct Checks {
    CheckBlock test;
    Context& ctx;
    const Binding& binding;
    std::map<string,bool> prepared;
    Checks(Context& scope,const Binding& b,const std::vector<Widget>& widgets,CheckBlock fn):test(fn),ctx(scope),binding(b){
        for(auto& [key,block]:b.triggers){
            if(!writesTemporary(block)) continue;
            for(auto& w:widgets) if(key.starts_with(w.id+"_")){
                auto suffix=string_view(key).substr(w.id.size()+1);
                while(!suffix.empty() && among(suffix.substr(0,suffix.find('_')),{"alt","shift","ctrl","right"})){
                    auto i=suffix.find('_');
                    if(i==suffix.npos) break;
                    suffix.remove_prefix(i+1);
                }
                if(suffix!="visible" && suffix!="click_enabled") continue;
                prepared[key]=test(scope,block);
                break;
            }
        }
    }
    bool check(const string& id){
        if(auto it=prepared.find(id);it!=prepared.end()) return it->second;
        auto it=binding.triggers.find(id);
        return it==binding.triggers.end() || test(ctx,it->second);
    }
    bool enabled(const string& id,const string& action){
        auto common=id+"_click_enabled";
        return check(binding.triggers.contains(common)?common:action+"_enabled");
    }
};
} // namespace v2::sg
