#pragma once
#include "script.h"
#include <set>
#include <span>

namespace v2 {
void installLeaderPool();
void inspectLeaderTraits(string_view text,Source& filtered);
bool extendLeaderTraits(string& baseText);
// false = personality, true = background. Empty key requests the native
// group default. Named lookups intentionally also find event-only traits.
uintptr_t leaderTrait(string_view key,bool background) noexcept;
string_view leaderTraitKey(uintptr_t trait) noexcept;
bool isSpecialLeaderTrait(string_view key,bool background);

namespace leader_pool {
using Names=std::set<string,std::less<>>;
struct Rules {
    Names restricted[2];
    unsigned invalid=0;
};

// Both native trait lists share one name dictionary. Validate the entire
// addition before inserting either group, without reserialising stock data.
inline bool appendDefinitions(string& baseText,string_view addition,string& error){
    error.clear();
    Names names;
    size_t close[2]={string::npos,string::npos};
    string_view extra[2];
    auto scan=[&](string_view text,bool adding){
        auto t=tokenize(text,false);
        size_t i=0;
        auto bad=[&](string reason){
            auto pos=i<t.size()?t[i].begin:text.size();
            error=string(adding?"addition":"base")+" byte "+std::to_string(pos)+": "+reason;
            return false;
        };
        auto is=[&](string_view s){return i<t.size() && !t[i].quoted && t[i].value==s;};
        auto accept=[&](string_view s){
            if(!is(s)) return false;
            ++i;
            return true;
        };
        auto scalar=[&]{
            if(i>=t.size() || t[i].value.empty() || is("{") || is("}") || is("=")) return false;
            return !t[i].quoted || t[i].end-t[i].begin==t[i].value.size()+2;
        };
        if(text.find('\0')!=text.npos) return bad("embedded NUL");
        bool seen[2]{},any=false;
        while(i<t.size()){
            auto group=lower(t[i].value);
            int g=group=="personality"?0:group=="background"?1:-1;
            if(g<0 || t[i].quoted) return bad("expected personality or background");
            if(seen[g]) return bad("duplicate group "+group);
            seen[g]=true;
            if(adding && close[g]==string::npos) return bad("missing base group "+group);
            ++i;
            if(!accept("=") || !accept("{")) return bad("expected group = { ... }");
            auto start=t[i-1].end;
            bool hasTraits=false;
            while(!is("}")){
                if(!scalar()) return bad("expected trait name or closing brace");
                auto name=lower(t[i].value);
                if(adding && (name=="no_personality" || name=="no_background" ||
                   name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-.")!=string::npos))
                    return bad("invalid trait name "+name);
                if(!names.insert(name).second && adding) return bad("duplicate trait "+name);
                ++i;
                if(!accept("=") || !accept("{")) return bad("expected trait = { ... }");
                while(!is("}")){
                    if(!scalar() || t[i].quoted) return bad("expected modifier name or closing brace");
                    auto key=lower(t[i++].value);
                    if(!accept("=") || !scalar()) return bad("expected scalar value for "+key);
                    if(adding && (key=="special" || key=="random")){
                        auto value=lower(t[i].value);
                        if(value!="yes" && value!="no") return bad("expected yes or no for "+key);
                    }
                    ++i;
                }
                ++i;
                hasTraits=any=true;
            }
            if(!adding) close[g]=t[i].begin;
            else if(hasTraits) extra[g]=text.substr(start,t[i].begin-start);
            ++i;
        }
        return any || bad("no trait definitions");
    };
    if(!scan(baseText,false) || !scan(addition,true)) return false;
    string merged=baseText;
    const char* newline=baseText.find("\r\n")==string::npos?"\n":"\r\n";
    int last=close[0]>close[1]?0:1;
    for(int g:{last,1-last}){
        if(!extra[g].empty()) merged.insert(close[g],newline+string(extra[g])+newline);
    }
    baseText.swap(merged);
    return true;
}

// Remove just our annotations, leaving the name, order, stock combat
// modifiers and offsets of every definition untouched.
inline Rules parseRules(string_view text,Source& filtered){
    auto tokens=tokenize(text,false);
    auto is=[&](size_t i,string_view symbol){
        return i<tokens.size() && !tokens[i].quoted && tokens[i].value==symbol;
    };
    Rules result;
    unsigned depth=0;
    int group=-1;
    string_view trait;
    for(size_t i=0;i<tokens.size();++i){
        if(is(i,"{")){
            auto key=i>=2 && is(i-1,"=")?tokens[i-2].value:string_view{};
            if(!depth){
                auto name=lower(key);
                group=name=="personality"?0:name=="background"?1:-1;
            }else if(depth==1) trait=key;
            ++depth;
            continue;
        }
        if(is(i,"}")){
            if(depth) --depth;
            continue;
        }
        if(depth!=2 || group<0 || trait.empty() || tokens[i].quoted || !is(i+1,"=")) continue;
        auto field=lower(tokens[i].value);
        if(field!="special" && field!="random") continue;
        size_t end=i+2;
        if(end>=tokens.size() || is(end,"}") || is(end,"{") || is(end,"=") || is(end+1,"=")){
            ++result.invalid;
            continue;
        }
        auto value=lower(tokens[end].value);
        bool reserved=trait=="no_personality" || trait=="no_background";
        if(value!="yes" && value!="no") ++result.invalid;
        else if((field=="special" && value=="yes") || (field=="random" && value=="no")){
            if(reserved) ++result.invalid;
            else result.restricted[group].emplace(trait);
        }
        filtered.edits.push_back({tokens[i].begin,tokens[end].end-tokens[i].begin,{}});
        i=end;
    }
    return result;
}

// The stock sampler skips position 0. Keep it even when the remaining
// pool becomes empty: a one-entry pool uses the constructor's default.
template<class KeyOf>
void candidates(std::span<const uintptr_t> all,const Names& restricted,
                std::vector<uintptr_t>& out,KeyOf keyOf){
    out.clear();
    out.reserve(all.size());
    for(size_t i=0;i<all.size();++i)
        if(!i || (all[i] && !restricted.contains(keyOf(all[i])))) out.push_back(all[i]);
}
} // namespace leader_pool
} // namespace v2
