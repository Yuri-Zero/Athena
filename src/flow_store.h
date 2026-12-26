#pragma once
#include "flow_math.h"
#include "sg_store.h"

namespace v2::flow {
// Stable identifiers only. A POP is looked up by (province, game ID).
// A missing or merged POP never turns into an unrelated POP at that address.
inline bool natural(string_view s,unsigned limit=0x7fffffff){
    unsigned n=0;
    auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    return r.ec==std::errc{} && r.ptr==s.data()+s.size() && n && n<=limit && s.front()!='0';
}
inline bool scopeId(string_view s){
    if(s.starts_with("C:")) return sg::validTag(s.substr(2)) && s!="C:---";
    if(s.starts_with("P:")) return natural(s.substr(2),19999);
    if(!s.starts_with("O:")) return false;
    auto p=s.find(':',2);
    return p!=s.npos && natural(s.substr(2,p-2),19999) && natural(s.substr(p+1));
}
using Key=std::pair<string,string>;
struct State {
    std::map<Key,Value> vars;
    std::map<Key,string> targets;
    string save() const {
        string out;
        for(auto& [k,v]:vars)
            out+="# athena_flow_v1 v "+k.first+" "+k.second+" "+std::to_string(v)+"\r\n";
        for(auto& [k,v]:targets)
            out+="# athena_flow_v1 t "+k.first+" "+k.second+" "+v+"\r\n";
        return out;
    }
};
inline bool parseLine(string_view line,State* state){
    constexpr string_view marker="# athena_flow_v1 ";
    if(!line.starts_with(marker) || line.size()>180) return false;
    line.remove_prefix(marker.size());
    auto word=[&](){
        auto pos=line.find(' ');
        auto s=line.substr(0,pos);
        line=pos==line.npos?string_view{}:line.substr(pos+1);
        return s;
    };
    auto kind=word(),scope=word(),name=word();
    if((scope!="G" && !scopeId(scope)) || !identifier(name) || line.empty()) return false;
    if(kind=="v"){
        Value v=0;
        auto r=std::from_chars(line.data(),line.data()+line.size(),v);
        if(r.ec!=std::errc{} || r.ptr!=line.data()+line.size() || v< -maximum || v>maximum) return false;
        if(state) state->vars[{string(scope),string(name)}]=v;
    }else if(kind=="t" && scopeId(line)){
        if(state) state->targets[{string(scope),string(name)}]=line;
    }else return false;
    return true;
}
inline void scanSave(string_view data,State* state,string* clean){
    if(data.find("# athena_flow_v1 ")==data.npos) return;
    size_t begin=0,write=0;
    bool quoted=false;
    for(size_t i=0;i<data.size();){
        if(data[i]=='"') quoted=!quoted;
        if(quoted || data[i]!='#'){++i;continue;}
        auto end=data.find_first_of("\r\n",i);
        if(end==data.npos) end=data.size();
        auto next=end;
        if(next<data.size() && data[next]=='\r') ++next;
        if(next<data.size() && data[next]=='\n') ++next;
        if((!i || data[i-1]=='\r' || data[i-1]=='\n') && parseLine(data.substr(i,end-i),state) && clean){
            string::traits_type::move(clean->data()+write,data.data()+begin,i-begin);
            write+=i-begin;
            begin=next;
        }
        i=next;
    }
    if(clean && begin){
        string::traits_type::move(clean->data()+write,data.data()+begin,data.size()-begin);
        clean->resize(write+data.size()-begin);
    }
}
inline State load(string_view data){State s;scanSave(data,&s,nullptr);return s;}
inline void strip(string& data){scanSave(data,nullptr,&data);}

struct Access {
    State& state;
    sg::Records& gui;
    string current,root;
    std::function<bool(string_view)> live;
    std::function<Value(string_view)> metric;
    std::function<std::optional<Value>(const string&)> readNative;
    std::function<void(const string&,Value)> writeNative;
    std::function<sg::Data*(string_view)> staged{};
    string target(string_view name,bool global,bool required=true) const {
        if(!identifier(name)) fail("bad event target name");
        auto it=state.targets.find({global?"G":root,string(name)});
        if(it!=state.targets.end() && live(it->second)) return it->second;
        if(required) fail("missing event target "+string(name));
        return {};
    }
    Key address(string_view path) const {
        string scope=current;
        if(path.starts_with('?')) path.remove_prefix(1);
        if(path.starts_with("var:")) path.remove_prefix(4);
        if(path.starts_with("global:")){scope="G";path.remove_prefix(7);}
        else if(path.starts_with("root:")){scope=root;path.remove_prefix(5);}
        else if(path.starts_with("native:")){
            if(!current.starts_with("C:")) fail("native: needs country scope");
            scope="N:"+current.substr(2);path.remove_prefix(7);
        }else if(path.starts_with("gui:")){
            if(!current.starts_with("C:")) fail("gui: needs country scope");
            scope="U:"+current.substr(2);path.remove_prefix(4);
        }else if(path.starts_with("event_target:") || path.starts_with("global_event_target:")){
            bool global=path.starts_with("global_");
            path.remove_prefix(global?20:13);
            auto dot=path.find('.');
            if(dot==path.npos) fail("expected event_target:name.variable");
            scope=target(path.substr(0,dot),global);
            path.remove_prefix(dot+1);
            if(path.starts_with("var:")) path.remove_prefix(4);
        }
        if(!identifier(path) || scope.empty()) fail("invalid variable address "+string(path));
        return {scope,string(path)};
    }
    std::optional<Value> read(const Key& key) const {
        if(key.first.starts_with("N:")) return readNative(key.second);
        if(key.first.starts_with("U:")){
            auto tag=key.first.substr(2);
            auto player=staged?staged(tag):nullptr;
            if(!player){
                if(!gui.contains(tag)) return {};
                player=&gui.at(tag);
            }
            auto it=player->vars.find(key.second);
            if(it==player->vars.end()) return {};
            return it->second*scale;
        }
        auto it=state.vars.find(key);
        if(it==state.vars.end()) return {};
        return it->second;
    }
    void write(const Key& key,std::optional<Value> value){
        if(key.first.starts_with("N:")){
            if(!value) fail("stock variables can be reset to 0, not deleted");
            writeNative(key.second,*value);
        }else if(key.first.starts_with("U:")){
            auto tag=key.first.substr(2);
            auto next=staged?staged(tag):nullptr;
            if(value){
                if(*value%scale) fail("gui: requires integer");
                (next?*next:gui[tag]).vars[key.second]=int(*value/scale);
            }else if(next) next->vars.erase(key.second);
            else if(gui.contains(tag)) gui.at(tag).vars.erase(key.second);
        }else if(value) state.vars[key]=bounded(*value);
        else state.vars.erase(key);
    }
    Value eval(string_view expr) const {
        return evaluate(expr,[&](string_view name){
            if(name.starts_with("game:")) return metric(name.substr(5));
            return read(address(name)).value_or(0);
        });
    }
};
} // namespace v2::flow
