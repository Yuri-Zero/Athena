#pragma once
#include "sg_tree.h"
#include <functional>
#include <optional>
#include <stdexcept>

namespace v2::flow {
using Value=int64_t;
constexpr Value scale=1000, maximum=1000000000LL*scale;
using Lookup=std::function<Value(string_view)>;
[[noreturn]] inline void fail(string reason){throw std::runtime_error(std::move(reason));}
inline Value bounded(Value n){
    if(n>maximum || n< -maximum) fail("numeric overflow");
    return n;
}
inline Value product(Value a,Value b){
    // Split first, so even the largest valid operands cannot wrap int64.
    auto positiveB=b<0?-b:b;
    if(positiveB && (a<0?-a:a)/scale>maximum/positiveB) fail("numeric overflow");
    return bounded((a/scale)*b+(a%scale)*b/scale);
}
inline Value quotient(Value a,Value b){
    if(!b) fail("division by zero");
    return bounded(a*scale/b);
}
inline Value mod(Value a,Value b){
    if(!b) fail("modulo by zero");
    return a%b;
}
inline Value between(Value n,Value lo,Value hi){
    if(lo>hi) fail("min exceeds max");
    return std::clamp(n,lo,hi);
}
inline Value power(Value n,Value exponent){
    if(exponent%scale || exponent<0 || exponent>63*scale) fail("power needs an integer from 0 to 63");
    Value r=scale;
    for(int i=int(exponent/scale);i;i>>=1){
        if(i&1) r=product(r,n);
        if(i>1) n=product(n,n);
    }
    return r;
}
inline Value unary(string_view name,Value a){
    if(name=="abs") return a<0?-a:a;
    if(name=="floor") return (a/scale-(a%scale<0))*scale;
    if(name=="ceil") return (a/scale+(a%scale>0))*scale;
    if(name=="round") return ((a+(a<0?-500:500))/scale)*scale;
    if(name=="sqrt"){
        if(a<0) fail("negative square root");
        Value lo=0,hi=32000001;
        while(lo+1<hi){
            auto mid=(lo+hi)/2;
            if(mid*mid<=a*scale) lo=mid;else hi=mid;
        }
        return lo;
    }
    fail("unknown function "+string(name));
}
inline string display(Value n){
    string out=n<0?"-":"";
    if(n<0) n=-n;
    out+=std::to_string(n/scale);
    if(n%scale){
        out+="."+std::to_string(scale+n%scale).substr(1);
        while(out.back()=='0') out.pop_back();
    }
    return out;
}
inline bool identifier(string_view name){
    return !name.empty() && name.size()<=80 && (name.front()<'0' || name.front()>'9') &&
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==name.npos;
}
inline bool compare(Value a,string_view op,Value b){
    if(op=="=" || op=="==" || op=="eq" || op=="equals") return a==b;
    if(op=="!=" || op=="ne" || op=="not_equals") return a!=b;
    if(op==">" || op=="gt" || op=="greater_than") return a>b;
    if(op=="<" || op=="lt" || op=="less_than") return a<b;
    if(op==">=" || op=="ge" || op=="greater_than_or_equals") return a>=b;
    if(op=="<=" || op=="le" || op=="less_than_or_equals") return a<=b;
    fail("unknown comparison");
}
namespace math {
struct Parser {
    string_view input;
    const Lookup& lookup;
    unsigned pos=0;
    char peek(){
        while(pos<input.size() && ws(input[pos])) ++pos;
        return pos==input.size()?0:input[pos];
    }
    bool eat(char c){if(peek()!=c) return false;++pos;return true;}
    void need(char c){if(!eat(c)) fail(string("expected ")+c);}
    static bool digit(char c){return c>='0' && c<='9';}
    Value literal(){
        Value n=0;
        bool any=false;
        while(pos<input.size() && digit(input[pos])){
            any=true;
            n=n*10+(input[pos++]-'0');
            if(n>maximum/scale) fail("number out of range");
        }
        n*=scale;
        if(pos<input.size() && input[pos]=='.'){
            ++pos;
            int factor=100;
            while(pos<input.size() && digit(input[pos])){
                if(!factor) fail("more than three decimal places");
                any=true;
                n+=factor*(input[pos++]-'0');factor/=10;
            }
        }
        if(!any) fail("expected number");
        return bounded(n);
    }
    Value atom(int depth){
        if(depth>32) fail("expression nesting too deep");
        if(eat('-')) return -atom(depth+1);
        if(eat('+')) return atom(depth+1);
        if(eat('(')){
            auto n=sum(depth+1);
            need(')');return n;
        }
        if(digit(peek()) || peek()=='.') return literal();
        size_t start=pos;
        while(pos<input.size() && !ws(input[pos]) && string_view("()+-*/%,").find(input[pos])==input.npos) ++pos;
        if(pos==start) fail("missing operand");
        auto name=input.substr(start,pos-start);
        if(!eat('(')) return bounded(lookup(name));
        auto a=sum(depth+1);
        if(eat(')')) return unary(name,a);
        need(',');
        auto b=sum(depth+1);
        if(name=="clamp"){
            need(',');auto c=sum(depth+1);need(')');
            return between(a,b,c);
        }
        need(')');
        if(name=="max") return (std::max)(a,b);
        if(name=="min") return (std::min)(a,b);
        if(name=="pow") return power(a,b);
        fail("bad function or argument count");
    }
    Value term(int depth){
        auto a=atom(depth);
        for(;;){
            if(eat('*')) a=product(a,atom(depth));
            else if(eat('/')) a=quotient(a,atom(depth));
            else if(eat('%')) a=mod(a,atom(depth));
            else return a;
        }
    }
    Value sum(int depth){
        auto a=term(depth);
        for(;;){
            if(eat('+')) a=bounded(a+term(depth));
            else if(eat('-')) a=bounded(a-term(depth));
            else return a;
        }
    }
};
}
inline Value evaluate(string_view expr,const Lookup& lookup){
    if(expr.size()>512) fail("expression too long");
    math::Parser p{expr,lookup};
    auto n=p.sum(0);
    if(p.peek()) fail("unexpected trailing input");
    return n;
}
} // namespace v2::flow
