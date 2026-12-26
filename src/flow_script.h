#pragma once
#include "flow_command.h"

namespace v2::flow {
// Rewrite only extensions; keep the original bytes of every native statement.
// Native scopes and their nested effects are compiled later by the game.
using Register=std::function<unsigned(Spec)>;
using Report=std::function<void(size_t,const string&)>;
namespace syntax {
inline Shape shape(const sg::Node& block){
    Shape s;
    for(auto& child:block.children){
        auto k=lower(child.key);
        if(child.key.empty() || child.op!="=") fail("invalid statement in branch");
        if(child.block && (k=="and" || k=="or" || k=="not")){
            auto sub=shape(child);
            if(sub.children.empty()) fail("empty logical group");
            sub.group=k;
            s.children.push_back(std::move(sub));
        }else s.children.emplace_back();
    }
    return s;
}
struct Rewriter {
    string_view input;
    const Register& save;
    const Report& report;
    std::vector<Token> tokens;
    std::vector<size_t> closing;
    bool changed=false;
    Rewriter(string_view bytes,const Register& reg,const Report& error):
        input(bytes),save(reg),report(error),tokens(tokenize(input,false)),closing(tokens.size(),tokens.size()){
        std::vector<size_t> stack;
        for(size_t i=0;i<tokens.size();++i){
            if(sym(i,"{")) stack.push_back(i);
            if(sym(i,"}") && !stack.empty()){
                closing[stack.back()]=i;
                stack.pop_back();
            }
        }
    }
    bool sym(size_t i,string_view s) const {
        return i<tokens.size() && !tokens[i].quoted && tokens[i].value==s;
    }
    bool block(size_t i,size_t end) const {
        return i+2<end && !tokens[i].quoted && sym(i+1,"=") && sym(i+2,"{") && closing[i+2]<end;
    }
    string_view slice(size_t first,size_t last) const {
        return first<last?input.substr(tokens[first].begin,tokens[last-1].end-tokens[first].begin):string_view{};
    }
    string group(Spec& spec,string key,size_t first,size_t last,int depth){
        string text=rewrite(first,last,depth+1);
        auto expected=shape(sg::parseTree(text));
        if(key=="ax_test" && expected.children.empty()) fail("empty limit");
        expected.group=key;
        spec.groups.push_back(std::move(expected));
        return " "+key+" = { "+text+"\n }";
    }
    string branch(Spec& spec,size_t start,size_t end,int depth){
        string groups;
        bool fallback=false;
        for(size_t i=start;i<end;i=closing[i+2]+1){
            if(!block(i,end) || fallback) fail("invalid else order");
            auto stop=closing[i+2];
            size_t first=i+3;
            if(lower(tokens[i].value)=="else") fallback=true;
            else{
                if(!block(first,stop) || lower(tokens[first].value)!="limit") fail("if requires limit as its first field");
                groups+=group(spec,"ax_test",first+3,closing[first+2],depth);
                first=closing[first+2]+1;
            }
            size_t bodyEnd=stop;
            for(size_t j=first;j<stop;++j){
                if(block(j,stop)){
                    auto k=lower(tokens[j].value);
                    if(k=="limit") fail("duplicate limit");
                    if(k=="else" || k=="else_if" || k=="elseif"){
                        if(fallback || stop+1!=end) fail("unexpected nested else");
                        bodyEnd=j;break;
                    }
                    if(k=="if"){
                        j=chainEnd(j,stop)-1;continue;
                    }
                    j=closing[j+2];
                }
            }
            groups+=group(spec,"ax_run",first,bodyEnd,depth);
            if(bodyEnd!=stop){
                if(depth>=32) fail("nested else limit exceeded");
                groups+=branch(spec,bodyEnd,stop,depth+1);
            }
        }
        return groups;
    }
    size_t chainEnd(size_t start,size_t end) const {
        size_t next=closing[start+2]+1;
        while(block(next,end)){
            auto k=lower(tokens[next].value);
            if(k!="else_if" && k!="elseif" && k!="else") break;
            next=closing[next+2]+1;
        }
        return next;
    }
    string rewrite(size_t first,size_t end,int depth){
        if(depth>32) fail("branch nesting limit exceeded");
        if(first>=end) return {};
        size_t pos=depth?tokens[first].begin:0;
        size_t finish=depth?tokens[end-1].end:input.size();
        string result;
        for(size_t i=first;i+2<end;++i){
            if(tokens[i].quoted || !sym(i+1,"=")) continue;
            auto k=lower(tokens[i].value);
            auto op=opcode(k);
            auto rhs=tokens[i+2].value;
            if((k=="money" || k=="prestige" || k=="research_points" || k=="leadership" ||
                k=="badboy" || k=="plurality") && (rhs.starts_with("var:") || rhs.starts_with("global:") ||
                rhs.starts_with("game:") || rhs.starts_with("gui:") || rhs.starts_with("native:") ||
                rhs.starts_with("root:") || rhs.starts_with("event_target:") || rhs.starts_with("global_event_target:")))
                op=Op::Amount;
            bool orphan=k=="else_if" || k=="elseif" || k=="else";
            if(op==Op::Invalid && !orphan) continue;
            bool braced=block(i,end);
            if(sym(i+2,"{") && !braced) continue;
            size_t next=braced?closing[i+2]+1:i+3;
            if(op==Op::Branch && braced) next=chainEnd(i,end);
            Spec spec;string groups;
            try{
                spec.op=op;spec.keyword=k;
                if(orphan) fail("else without preceding if");
                if(op==Op::Amount){
                    spec.rhs=rhs;
                }else if(op==Op::Branch){
                    if(!braced) fail("if requires a block");
                    groups=branch(spec,i,next,depth);
                }else if(op==Op::Scope){
                    if(!braced) fail("target scope requires a block");
                    spec.global=k.starts_with("global_");
                    spec.name=tokens[i].value.substr(k.find(':')+1);
                    if(!identifier(spec.name)) fail("invalid scope name");
                    groups=group(spec,"ax_scope",i+3,next-1,depth);
                }else{
                    auto parsed=sg::parseTree(slice(i,next));
                    if(parsed.children.size()!=1) fail("expected single statement");
                    auto& node=parsed.children[0];
                    // Vanilla numeric which/value commands keep the game's own
                    // variable store, arithmetic, comparison and save format.
                    if((k=="set_variable" || k=="change_variable" || k=="check_variable") &&
                        node.find("which") && node.find("value") && node.children.size()==2 &&
                        node.find("value")->value.find_first_not_of("0123456789.+-")==string::npos){
                        i=next-1;continue;
                    }
                    spec=command(node);
                }
            }catch(const std::runtime_error& e){
                report(tokens[i].begin,e.what());
                spec={};groups.clear();
            }
            changed=true;
            result.append(input.substr(pos,tokens[i].begin-pos));
            auto id=save(std::move(spec));
            result+="ath_flow = { ax_id = "+std::to_string(id)+groups+" }";
            pos=tokens[next-1].end;
            i=next-1;
        }
        result.append(input.substr(pos,finish-pos));
        return result;
    }
};
} // namespace syntax
inline string preprocess(string_view text,const Register& reg,const Report& report){
    if(text.empty()) return {};
    syntax::Rewriter r(text,reg,report);
    auto result=r.rewrite(0,r.tokens.size(),0);
    return r.changed?std::move(result):string{};
}
} // namespace v2::flow
