#pragma once
#include "sg_tree.h"
#include <functional>
#include <optional>
namespace v2::sg {
using Register=std::function<int(bool,string_view)>;
using Native=std::function<bool(bool,int,uintptr_t)>;
using Blocks=std::map<string,Node,std::less<>>;
struct List {
    string array,container,index="i",value="v";
    bool changeScope=false;
};
struct AiAction {
    string weight,grid,widget;
    Node trigger;
};
struct AiPolicy {
    int cooldown=0; // Omitted = one choice per campaign.
    Node trigger;
    std::map<string,AiAction,std::less<>> actions;
};
struct Binding {
    string id,window,parent,anchorWidget,token,dirty;
    Node potential,visible;
    Blocks effects,triggers,properties;
    std::map<string,List,std::less<>> lists;
    AiPolicy ai;
    bool initiallyVisible=true;
};
using Bindings=std::map<string,Binding,std::less<>>;
inline bool yes(const Node& n){
    auto s=lower(n.value);
    if(!n.block && (s=="yes" || s=="no")) return s=="yes";
    n.fail("expected yes or no");
}
inline bool compare(int a,string_view op,int b){
    if(op=="=" || op=="==" || op=="equals" || op=="eq") return a==b;
    if(op=="!=" || op=="not_equals" || op=="ne") return a!=b;
    if(op=="<" || op=="less_than" || op=="lt") return a<b;
    if(op==">" || op=="greater_than" || op=="gt") return a>b;
    if(op=="<=" || op=="less_than_or_equals" || op=="le") return a<=b;
    return (op==">=" || op=="greater_than_or_equals" || op=="ge") && a>=b;
}
inline bool numeric(string_view s,int& out){
    if(s.size()>1 && s.front()=='+' && s[1]>='0' && s[1]<='9') s.remove_prefix(1);
    if(s.empty()) return false;
    auto end=s.data()+s.size();
    auto r=std::from_chars(s.data(),end,out);
    return r.ec==std::errc{} && r.ptr==end && out>=-valueLimit && out<=valueLimit;
}
inline string_view unprefixed(string_view s){
    if(s.starts_with("var:")) s.remove_prefix(4);
    if(s.starts_with('?')) s.remove_prefix(1);
    return s;
}
// Invalid literals must not be mistaken for absent variables (which read as
// zero), especially in an expression used as a destination array index.
inline bool validOperand(string_view s){
    s=unprefixed(s);
    auto hat=s.find('^');
    if(hat!=s.npos){
        if(!validKey(s.substr(0,hat))) return false;
        s=unprefixed(s.substr(hat+1));
    }
    if(s.find_first_not_of("+-0123456789.")!=s.npos) return validKey(s);
    int value=0;
    return numeric(s,value);
}
inline int bounded(int64_t v){return int(std::clamp<int64_t>(v,-valueLimit,valueLimit));}
inline void blockOnly(const Node& n){if(!n.block) n.fail("expected a block");}
inline void identifier(const Node& n){if(!validKey(n.value) || n.block) n.fail("expected an identifier");}
inline bool among(string_view s,std::initializer_list<string_view> options){
    return std::find(options.begin(),options.end(),s)!=options.end();
}
inline bool assignment(string_view k){
    return among(k,{"set_variable","add_to_variable","subtract_from_variable","multiply_variable",
        "divide_variable","modulo_variable","clamp_variable","clear_variable","set_temp_variable",
        "add_to_temp_variable","subtract_from_temp_variable","multiply_temp_variable","divide_temp_variable",
        "clear_temp_variable","add_to_array","remove_from_array","set_array_element","clear_array",
        "add_to_temp_array","remove_from_temp_array","clear_temp_array","set_temp_array_element"});
}
struct Assignment {string key,operand,op;};
inline Assignment operands(const Node& n){
    if(!n.block) return {n.value,{},{}};
    if(n.children.size()==1){
        auto& child=n.children.front();
        return {child.key,child.value,child.op};
    }
    return {n.get("var",n.get("array",n.get("which",n.get("key")))),n.get("value"),n.get("compare","=")};
}
inline void compileBlock(Node& block,bool effect,const Register& registrar){
    blockOnly(block);
    bool loop=among(lower(block.key),{"all_of","any_of"});
    if(loop){
        if(effect) block.fail("array iteration is only valid in conditions");
        if(!block.find("array")) block.fail("array iteration requires array");
        if(block.get("value","v")==block.get("index","i")) block.fail("value and index must differ");
    }
    bool allowElse=false,hasLimit=false;
    for(auto& n:block.children){
        auto k=lower(n.key);
        if(n.key.empty() || !validKey(n.key)) n.fail("invalid script name");
        if(loop && among(k,{"array","value","index"})){
            if(n.op!="=" || block.find(k)!=&n) n.fail("expected a single assignment");
            identifier(n);
            continue;
        }
        if(k=="else" && !allowElse) n.fail("else must follow if");
        allowElse=k=="if";
        if(k=="all_of" || k=="any_of"){
            compileBlock(n,effect,registrar);
        }else if(!effect && among(k,{"or","and","not","nor","root","this"})){
            compileBlock(n,false,registrar);
        }else if(!effect && among(k,{"tag","always","has_variable","has_array","has_temp_variable"})){
            identifier(n);
            if(k=="tag" && !validTag(n.value)) n.fail("expected a three-character country tag");
            if(k=="always") yes(n);
        }else if(k=="if" || k=="else"){
            if(k=="if" && !n.find("limit")) n.fail("if requires limit");
            compileBlock(n,effect,registrar);
        }else if(k=="limit"){
            if(lower(block.key)!="if") n.fail("limit must be inside if");
            if(hasLimit) n.fail("duplicate limit");
            hasLimit=true;
            compileBlock(n,false,registrar);
        }else if(assignment(k) || (!effect && (k=="check_variable" || k=="is_in_array"))){
            if(!effect && assignment(k) && k.find("temp_")==k.npos) n.fail("persistent edits are forbidden in conditions");
            auto a=operands(n);
            if(k=="check_variable"?!validOperand(a.key):!validKey(a.key)) n.fail("invalid variable or array");
            if(k.starts_with("clear_")){identifier(n);continue;}
            blockOnly(n);
            if(k!="clamp_variable" && a.operand.empty() &&
                !(k.starts_with("remove_") && n.find("index"))) n.fail("expected value or index");
            if(k.ends_with("array_element") && !n.find("index")) n.fail("expected index");
            if(k=="check_variable" && !compare(0,a.op,1) && !compare(1,a.op,0) && !compare(1,a.op,1))
                n.fail("unknown comparison");
            bool compact=n.children.size()==1;
            std::set<string> fields;
            for(auto& p:n.children){
                if(p.block || p.key.empty() || (p.op!="=" && !(compact && k=="check_variable")))
                    p.fail("expected a scalar operand");
                auto field=lower(p.key);
                if(!fields.insert(field).second) p.fail("duplicate operand");
                if((compact || among(field,{"value","min","max","index"})) && !validOperand(p.value))
                    p.fail("invalid integer or variable reference");
            }
        }else{
            // Country effects and predicates go through Victoria's script parser.
            if(n.op!="=") n.fail("use check_variable for comparisons");
            auto code=toScript(n);
            if(k=="native"){
                blockOnly(n);code.clear();
                for(auto& child:n.children) code+=toScript(child)+"\n";
            }
            n.native=registrar(effect,code);
            if(n.native<0) n.fail("native script unavailable or changed; restart the game");
        }
    }
}
inline string canonicalAction(string key){
    auto tail=key.ends_with("_click_enabled")?string("_click_enabled"):string("_click");
    if(!key.ends_with(tail)) return key;
    key.resize(key.size()-tail.size());
    std::set<string> mods;
    for(;;){
        auto split=key.rfind('_');
        if(split==key.npos) break;
        auto mod=key.substr(split+1);
        if(mod=="control") mod="ctrl";
        if(!among(mod,{"alt","ctrl","shift","right"})) break;
        mods.insert(mod);
        key.resize(split);
    }
    for(auto m:{"alt","ctrl","shift","right"}) if(mods.contains(m)) key+="_"+string(m);
    return key+tail;
}
inline AiPolicy parseAi(Node& group,const Register& reg){
    blockOnly(group);
    AiPolicy ai;
    std::set<string> seen;
    for(auto& item:group.children){
        if(item.op!="=" || !seen.insert(item.key).second) item.fail("invalid or duplicate AI field");
        if(item.key=="cooldown_days"){
            if(item.block || !numeric(item.value,ai.cooldown) || ai.cooldown<1 || ai.cooldown>365000)
                item.fail("expected 1..365000 days, or omit for one action");
        }else if(item.key=="trigger"){
            compileBlock(item,false,reg);
            ai.trigger=std::move(item);
        }else{
            blockOnly(item);
            auto name=canonicalAction(item.key);
            if(!validKey(name) || !name.ends_with("_click")) item.fail("expected an AI click action");
            AiAction action;
            std::set<string> fields;
            for(auto& f:item.children){
                if(f.op!="=" || !fields.insert(f.key).second) f.fail("invalid or duplicate AI option");
                if(f.key=="weight"){
                    int n=0;
                    if(f.block || !((numeric(f.value,n) && n>=0) ||
                        (f.value.starts_with("var:") && validKey(string_view(f.value).substr(4)) &&
                         string_view(f.value).substr(4).find_first_not_of("+-0123456789.")!=string::npos)))
                        f.fail("expected non-negative integer or var:name");
                    action.weight=f.value;
                }else if(f.key=="trigger"){
                    compileBlock(f,false,reg);action.trigger=std::move(f);
                }else if(f.key=="grid"){
                    identifier(f);action.grid=f.value;
                }else f.fail("unknown AI option");
            }
            if(action.weight.empty()) item.fail("AI weight required");
            if(!ai.actions.emplace(name,std::move(action)).second) item.fail("duplicate AI click");
        }
    }
    if(ai.actions.empty()) group.fail("missing AI actions");
    return ai;
}
inline Binding parseBinding(Node n,const Register& reg){
    Binding b;
    blockOnly(n);
    b.id=n.key;
    if(!validKey(b.id)) n.fail("invalid scripted GUI ID");
    std::set<string> seen;
    for(auto& child:n.children){
        auto k=lower(child.key);
        if(!seen.insert(k).second) child.fail("duplicate field");
        if(k=="window_name"){identifier(child);b.window=child.value;}
        else if(k=="ai") b.ai=parseAi(child,reg);
        else if(k=="context_type"){
            if(lower(child.value)!="player_context") child.fail("expected player_context");
        }else if(k=="initially_visible") b.initiallyVisible=yes(child);
        else if(k=="parent_window_name"){identifier(child);b.parent=child.value;}
        else if(k=="parent_window_token"){
            b.token=lower(child.value);
            if(!among(b.token,{"top_bar","decision_tab"})) child.fail("unsupported game panel");
        }else if(k=="dirty"){identifier(child);b.dirty=child.value;}
        else if(k=="potential" || k=="visible"){
            compileBlock(child,false,reg);
            (k=="potential"?b.potential:b.visible)=std::move(child);
        }else if(k=="effects" || k=="triggers" || k=="properties"){
            blockOnly(child);
            auto& dest=k=="effects"?b.effects:k=="triggers"?b.triggers:b.properties;
            for(auto& a:child.children){
                blockOnly(a);
                string id=k=="properties"?a.key:canonicalAction(a.key);
                if(k=="properties"){
                    for(auto& p:a.children)
                        if(p.block || !among(lower(p.key),{"image","frame","x","y","text","value","tooltip"}))
                            p.fail("unsupported property");
                }else{
                    if(k=="effects" && !id.ends_with("_click") && id!="on_close") a.fail("expected a click action");
                    if(k=="triggers" && !id.ends_with("_visible") && !id.ends_with("_click_enabled"))
                        a.fail("expected _visible or _click_enabled");
                    compileBlock(a,k=="effects",reg);
                }
                if(!dest.emplace(id,std::move(a)).second) child.fail("duplicate binding "+id);
            }
        }else if(k=="dynamic_lists"){
            blockOnly(child);
            for(auto& a:child.children){
                blockOnly(a);
                List list;
                for(auto& f:a.children){
                    auto property=lower(f.key);
                    identifier(f);
                    if(property=="array") list.array=f.value;
                    else if(property=="entry_container") list.container=f.value;
                    else if(property=="index") list.index=f.value;
                    else if(property=="value") list.value=f.value;
                    else if(property=="change_scope") list.changeScope=yes(f);
                    else f.fail("unsupported list field");
                }
                if(list.array.empty() || list.container.empty() || list.value==list.index) a.fail("invalid list definition");
                if(!b.lists.emplace(a.key,std::move(list)).second) a.fail("duplicate grid");
            }
        }else child.fail("unsupported scripted GUI field");
    }
    if(b.window.empty() || (!b.parent.empty() && !b.token.empty())) n.fail("invalid window binding");
    for(auto& [key,a]:b.ai.actions){
        auto it=b.effects.find(key);
        if(it==b.effects.end() || it->second.children.empty()) n.fail("missing AI click effect "+key);
        if(!a.grid.empty() && !b.lists.contains(a.grid)) n.fail("unknown AI grid "+a.grid);
    }
    return b;
}
struct Context {
    Data& data;
    string tag;
    uintptr_t country;
    const Native& native;
    Data temp;
    uintptr_t root=0;
    string rootTag;
    bool failed=false;
    int (*indexOf)(string_view)=nullptr;
    void (*refreshScope)(Context&)=nullptr;
    Context(Data& data,string tag,uintptr_t country,const Native& native):
        data(data),tag(std::move(tag)),country(country),native(native),root(country),rootTag(this->tag){}
    const std::vector<int>& array(string_view key) const {
        static const std::vector<int> empty;
        auto it=temp.arrays.find(key);
        if(it!=temp.arrays.end()) return it->second;
        auto real=data.arrays.find(key);
        return real==data.arrays.end()?empty:real->second;
    }
    int number(string_view v) const {
        int amount=0;
        v=unprefixed(v);
        if(numeric(v,amount)) return amount;
        if(indexOf && validTag(v) && v[0]>='A' && v[0]<='Z') return indexOf(v);
        auto hat=v.find('^');
        if(hat!=v.npos){
            auto& list=array(v.substr(0,hat));
            auto index=v.substr(hat+1);
            if(index=="num") return int(list.size());
            if(index.find('^')!=index.npos) return 0;
            int i=number(index);
            return i<0 || size_t(i)>=list.size()?0:list[i];
        }
        auto i=temp.vars.find(v);
        if(i!=temp.vars.end()) return i->second;
        auto it=data.vars.find(v);
        return it==data.vars.end()?0:it->second;
    }
    bool write(const Node& n,string k){
        auto a=operands(n);
        auto p=k.find("temp_");
        Data& target=p==k.npos?data:temp;
        if(p!=k.npos) k.erase(p,5);
        if(k=="clear_variable"){target.vars.erase(a.key);return true;}
        if(k=="clear_array"){target.arrays.erase(a.key);return true;}
        int v=number(a.operand);
        if(k.find("array")!=k.npos){
            auto index=n.find("index");
            auto found=target.arrays.find(a.key);
            auto size=found==target.arrays.end()?size_t(0):found->second.size();
            int at=index?number(index->value):-1;
            if(k=="add_to_array"){
                if(size>=arrayLimit || (index && (at<0 || size_t(at)>size))) return false;
                auto& list=target.arrays[a.key];
                if(index) list.insert(list.begin()+at,v);
                else list.push_back(v);
            }else if(index || k=="set_array_element"){
                if(at<0 || size_t(at)>=size) return false;
                auto& list=found->second;
                if(k=="set_array_element") list[at]=v;
                else list.erase(list.begin()+at);
            }else if(found!=target.arrays.end()){
                auto& list=found->second;
                auto it=std::find(list.begin(),list.end(),v);
                if(it!=list.end()) list.erase(it);
            }
            return true;
        }
        // A failed operation must not create a zero-valued variable. Presence
        // is observable through has_variable and persisted in the save file.
        auto existing=target.vars.find(a.key);
        int var=existing==target.vars.end()?0:existing->second;
        if(k=="set_variable") var=v;
        else if(k=="add_to_variable") var=bounded(int64_t(var)+v);
        else if(k=="subtract_from_variable") var=bounded(int64_t(var)-v);
        else if(k=="multiply_variable") var=bounded(int64_t(var)*v);
        else if(k=="clamp_variable"){
            int lo=number(n.get("min","-1000000000")),hi=number(n.get("max","1000000000"));
            if(lo>hi) return false;
            var=std::clamp(var,lo,hi);
        }else if(!v) return false;
        else if(k=="divide_variable") var/=v;
        else var%=v;
        target.vars.insert_or_assign(a.key,var);
        return true;
    }
    bool run(const Node& group,bool effect=false){
        // Share one budget across the entire predicate, including nested
        // arrays and branches. Independent calls start with a fresh allowance.
        size_t budget=65536;
        return evaluate(group,effect,budget);
    }
private:
    // Restore both presence and value even if a condition clears its iterator,
    // fails, short-circuits, or runs another loop using the same names.
    struct Local {
        using Vars=decltype(Data::vars);
        Vars& vars;
        string key;
        Vars::node_type outer;
        Local(Data& d,string name):vars(d.vars),key(std::move(name)),outer(vars.extract(key)){}
        ~Local(){
            vars.erase(key);
            if(!outer.empty()) vars.insert(std::move(outer));
        }
    };
    bool iterate(const Node& n,bool any,size_t& budget){
        const auto& source=array(n.get("array"));
        if(source.empty()) return !any;
        if(source.size()>arrayLimit || source.size()>budget){failed=true;return false;}
        budget-=source.size();
        // A temporary collection may be changed or cleared by the body.
        const auto entries=source;
        Local value(temp,n.get("value","v")),index(temp,n.get("index","i"));
        for(size_t i=0;i<entries.size();++i){
            temp.vars[value.key]=entries[i];
            temp.vars[index.key]=int(i);
            bool matched=evaluate(n,false,budget,true);
            if(failed) return false;
            if(matched==any) return any;
        }
        return !any;
    }
    bool inRoot(const Node& n,size_t& budget){
        if(country==root && tag==rootTag) return evaluate(n,false,budget);
        Local money(temp,"money"),leaders(temp,"leaders"),index(temp,"country_index");
        struct Restore {
            Context& ctx;
            uintptr_t previous;
            string previousTag;
            ~Restore(){ctx.country=previous;ctx.tag=std::move(previousTag);}
        } restore{*this,country,std::move(tag)};
        country=root;tag=rootTag;
        if(refreshScope) refreshScope(*this);
        return evaluate(n,false,budget);
    }
    bool evaluate(const Node& group,bool effect,size_t& budget,bool loopBody=false){
        if(failed) return false;
        auto mode=lower(group.key);
        if(!loopBody && (mode=="all_of" || mode=="any_of")){
            if(effect){failed=true;return false;}
            return iterate(group,mode=="any_of",budget);
        }
        bool any=!effect && (mode=="or" || mode=="nor");
        bool invert=!effect && (mode=="not" || mode=="nor");
        bool result=!any,branch=false;
        for(auto& n:group.children){
            if(!budget){failed=true;return false;}
            --budget;
            auto k=lower(n.key);
            bool ok=false;
            if(loopBody && among(k,{"array","value","index"})) continue;
            if(k=="limit") continue;
            if(n.native>=0){
                ok=native(effect,n.native,country);
            }else if(k=="if" || k=="else"){
                if(k=="if"){
                    auto limit=n.find("limit");
                    if(!limit){failed=true;return false;}
                    branch=evaluate(*limit,false,budget);
                    // A failed temporary calculation is not a false predicate.
                    // Never dispatch the else branch or a subsequent effect.
                    if(failed) return false;
                }
                if(branch!=(k=="if")) continue;
                ok=evaluate(n,effect,budget);
            }else if(k=="root"){
                ok=inRoot(n,budget);
            }else if(k=="all_of" || k=="any_of") ok=evaluate(n,effect,budget);
            else if(among(k,{"and","or","not","nor","this"}))
                ok=evaluate(n,false,budget);
            else if(k=="tag") ok=tag==n.value;
            else if(k=="always") ok=yes(n);
            else if(k=="has_variable") ok=data.vars.contains(n.value);
            else if(k=="has_temp_variable") ok=temp.vars.contains(n.value);
            else if(k=="has_array") ok=data.arrays.contains(n.value);
            else if(k=="check_variable"){
                auto a=operands(n);
                ok=compare(number(a.key),a.op,number(a.operand));
            }else if(k=="is_in_array"){
                auto a=operands(n);
                auto& list=array(a.key);
                ok=std::find(list.begin(),list.end(),number(a.operand))!=list.end();
            }else if(assignment(k)){
                if(!effect && k.find("temp_")==k.npos){failed=true;return false;}
                ok=write(n,k);
                if(!ok){failed=true;return false;}
                if(!effect) continue;
            }
            if(failed) return false;
            if(ok==any){result=any;break;}
        }
        return invert?!result:result;
    }
};
}
