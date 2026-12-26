#pragma once
#include "sg_model.h"
namespace v2::sg {
namespace syntax {
struct Parser {
    string_view s;
    size_t pos=0, count=0;
    int line=1;
    [[noreturn]] void error(string reason) const {
        throw std::runtime_error("line "+std::to_string(line)+": "+reason);
    }
    char peek() const {return pos>=s.size()?0:s[pos];}
    char skip(){
        while(pos<s.size()){
            if(peek()=='#'){
                while(peek() && peek()!='\r' && peek()!='\n') ++pos;
            }else if(ws(peek())){
                if(peek()=='\n' || (peek()=='\r' && (pos+1>=s.size() || s[pos+1]!='\n'))) ++line;
                ++pos;
            }else break;
        }
        return peek();
    }
    string word(){
        if(peek()=='"'){
            ++pos;
            string out;
            while(peek() && peek()!='"'){
                char c=s[pos++];
                if(c=='\n' || c=='\r') error("unclosed quote");
                if(c=='\\' && (peek()=='"' || peek()=='\\' || peek()=='n')){
                    c=s[pos++];if(c=='n') c='\n';
                }
                out+=c;
            }
            if(!peek()) error("unclosed quote");
            ++pos;return out;
        }
        size_t start=pos;
        while(peek() && !ws(peek()) && string_view("=#{}\"<>!").find(peek())==s.npos) ++pos;
        if(start==pos) error("expected a name or value");
        return string(s.substr(start,pos-start));
    }
    void group(Node& n,int depth){
        if(depth>48) error("nesting too deep");
        n.block=true;
        while(skip() && peek()!='}'){
            if(++count>50000) error("too many fields");
            Node c;c.line=line;
            bool quoted=peek()=='"';
            auto key=word();
            auto ch=skip();
            if(ch=='=' || ch=='<' || ch=='>' || ch=='!'){
                c.key=std::move(key);
                if(c.key.empty()) error("empty name");
                c.op=s[pos++];
                if(peek()=='=') c.op+=s[pos++];
                if(c.op=="!") error("invalid comparison");
                if(skip()=='{'){
                    if(c.op!="=") error("expected = before block");
                    ++pos;group(c,depth+1);
                }else{
                    c.quoted=peek()=='"';c.value=word();
                }
            }else{
                c.quoted=quoted;c.value=std::move(key);
            }
            n.children.push_back(std::move(c));
        }
        if(depth){
            if(!peek()) error("missing }");
            ++pos;
        }else if(peek()) error("stray }");
    }
};
}
inline Node parseTree(string_view text){
    if(text.size()>1024*1024 || text.find('\0')!=text.npos) throw std::runtime_error("invalid script size or NUL");
    if(text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    syntax::Parser parser{text};
    Node tree;
    parser.group(tree,0);
    return tree;
}
inline string toScript(const Node& n){
    string out=n.key.empty()?string{}:n.key+" "+n.op+" ";
    if(n.block){
        out+="{ ";
        for(auto& c:n.children) out+=toScript(c)+" ";
        out+="}";
    }else if(n.quoted){
        if(n.value.find_first_of("\"\r\n")!=string::npos) n.fail("invalid native string");
        out+='"'+n.value+'"';
    }else out+=n.value;
    return out;
}
}
