#pragma once
#include "sg_checks.h"

namespace v2::sg::ai {
// Bind an explicit click to exactly one button at catalog load. A list
// action must name its grid and must not assume another country's scope.
inline void bind(Binding& b,const Windows& windows){
    for(auto& [id,rule]:b.ai.actions){
        auto fail=[&](string message){throw std::runtime_error(b.id+"."+id+": "+message);};
        auto panel=&windows.at(b.window);
        if(!rule.grid.empty()){
            auto& list=b.lists.at(rule.grid);
            if(list.changeScope) fail("AI cannot use change_scope lists");
            panel=&windows.at(list.container);
        }
        rule.widget.clear();
        for(auto& w:panel->widgets){
            if(w.kind!=Kind::Button || w.id.empty() || !id.starts_with(w.id+"_")) continue;
            auto suffix=string_view(id).substr(w.id.size()+1);
            while(suffix.starts_with("alt_") || suffix.starts_with("ctrl_") ||
                  suffix.starts_with("shift_") || suffix.starts_with("right_"))
                suffix.remove_prefix(suffix.find('_')+1);
            if(suffix!="click") continue;
            if(!rule.widget.empty()) fail("ambiguous AI button");
            rule.widget=w.id;
        }
        if(rule.widget.empty()) fail("AI needs a button in the specified window or grid");
    }
}
inline bool due(const Binding& b,const Data& data,int day){
    if(b.ai.actions.empty() || day<=0) return false;
    auto it=data.aiDays.find(b.id);
    return it==data.aiDays.end() || (b.ai.cooldown>0 && day-it->second>=b.ai.cooldown);
}
// GUI operands also accept TAGs as country indices. An explicit AI
// var: reference must only read a variable, even for a name such as GDP.
inline int weightOf(const Context& ctx,string_view key){
    if(!key.starts_with("var:")){
        int value=0;
        return numeric(key,value)?value:0;
    }
    key.remove_prefix(4);
    auto temp=ctx.temp.vars.find(key);
    if(temp!=ctx.temp.vars.end()) return temp->second;
    auto real=ctx.data.vars.find(key);
    return real==ctx.data.vars.end()?0:real->second;
}
// The draw depends only on game date, country and binding. Checking
// eligibility never consumes the game's RNG, even when the AI polls twice.
struct Draw {
    uint64_t state=14695981039346656037ULL,total=0;
    Draw(string_view tag,string_view binding,int day){
        for(auto s:{tag,binding})
            for(unsigned char c:s) state=(state^c)*1099511628211ULL;
        state^=uint64_t(day);
    }
    bool add(int weight){
        if(weight<=0) return false;
        total+=weight;
        auto n=(state+=0x9e3779b97f4a7c15ULL);
        n=(n^(n>>30))*0xbf58476d1ce4e5b9ULL;
        n=(n^(n>>27))*0x94d049bb133111ebULL;
        return ((n^(n>>31))%total)<uint64_t(weight);
    }
};
inline bool visible(const std::vector<Widget>& widgets,Checks& checks,string_view id){
    auto it=std::find_if(widgets.begin(),widgets.end(),[&](const Widget& w){return w.id==id;});
    if(it==widgets.end()) return false;
    for(;;){
        if(!it->enabled || !checks.check(it->id+"_visible")) return false;
        if(it->parent<0) return !checks.ctx.failed;
        if(size_t(it->parent)>=size_t(it-widgets.begin())) return false;
        it=widgets.begin()+it->parent;
    }
}
struct Choice {
    string action;
    int row=-1;
    Data temp;
};
// Evaluate script visibility, never a human's window stack, hotkeys,
// scrolling or viewport. No UI state or persistent data is changed here.
inline Choice select(const Binding& b,const Bindings& bindings,const Windows& windows,
                     Context& ctx,int day,bool probe,CheckBlock test,bool (*ready)(const Node&)){
    if(!due(b,ctx.data,day) || !test(ctx,b.potential) || !test(ctx,b.visible) || ctx.failed) return {};
    for(auto child=&b;!child->parent.empty();){
        auto& parent=bindings.at(child->parent);
        Context ancestor(ctx.data,ctx.rootTag,ctx.root,ctx.native);
        ancestor.refreshScope=ctx.refreshScope;ancestor.indexOf=ctx.indexOf;
        if(ancestor.refreshScope) ancestor.refreshScope(ancestor);
        ancestor.temp.vars["year"]=day/365;
        if(!test(ancestor,parent.potential) || !test(ancestor,parent.visible) || ancestor.failed) return {};
        if(!child->anchorWidget.empty()){
            auto& widgets=windows.at(parent.window).widgets;
            Checks checks(ancestor,parent,widgets,test);
            if(!visible(widgets,checks,child->anchorWidget)) return {};
        }
        child=&parent;
    }
    auto& main=windows.at(b.window).widgets;
    Checks checks(ctx,b,main,test);
    if(ctx.failed || !test(ctx,b.ai.trigger) || ctx.failed) return {};
    Choice choice;
    Draw draw(ctx.tag,b.id,day);
    for(auto& [name,rule]:b.ai.actions){
        if(!ready(b.effects.at(name))) continue;
        auto consider=[&](Context& scope,Checks& gate,const std::vector<Widget>& widgets,int index){
            if(!visible(widgets,gate,rule.widget) || !gate.enabled(rule.widget,name) || scope.failed) return false;
            // Keep the click's temporary values identical to a manual action.
            Context filter=scope;
            if(!test(filter,rule.trigger) || filter.failed) return false;
            int weight=weightOf(filter,rule.weight);
            if(weight<=0) return false;
            if(probe || draw.add(weight)){
                choice.action=name;choice.row=index;
                if(!probe) choice.temp=scope.temp;
            }
            return probe;
        };
        if(rule.grid.empty()){
            if(consider(ctx,checks,main,-1)) return choice;
        }else{
            if(!visible(main,checks,rule.grid)) continue;
            auto& list=b.lists.at(rule.grid);
            auto& rows=windows.at(list.container).widgets;
            auto& values=ctx.array(list.array);
            for(size_t i=0;i<values.size();++i){
                Context row=ctx;
                row.temp.vars[list.index]=int(i);
                row.temp.vars[list.value]=values[i];
                Checks gate(row,b,rows,test);
                if(consider(row,gate,rows,int(i))) return choice;
            }
        }
    }
    return choice;
}
} // namespace v2::sg::ai
