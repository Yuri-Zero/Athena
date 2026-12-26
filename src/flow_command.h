#pragma once
#include "flow_store.h"

namespace v2::flow {
enum class Op {
    Invalid,Branch,Scope,Amount,Save,Forget,HasTarget,IsTarget,
    Set,Add,Subtract,Multiply,Divide,Modulo,Power,Min,Max,Clamp,Abs,Floor,Ceil,Round,Sqrt,
    Clear,Has,Check,Log,AiReady,AiRun
};
inline Op opcode(string_view k){
    static const std::map<string,Op,std::less<>> names{
        {"if",Op::Branch},{"save_event_target_as",Op::Save},{"save_global_event_target_as",Op::Save},
        {"clear_event_target",Op::Forget},{"clear_global_event_target",Op::Forget},
        {"has_event_target",Op::HasTarget},{"has_global_event_target",Op::HasTarget},
        {"is_event_target",Op::IsTarget},{"is_global_event_target",Op::IsTarget},
        {"set_variable",Op::Set},{"calculate_variable",Op::Set},{"change_variable",Op::Add},
        {"add_to_variable",Op::Add},{"subtract_from_variable",Op::Subtract},
        {"multiply_variable",Op::Multiply},{"divide_variable",Op::Divide},{"modulo_variable",Op::Modulo},
        {"power_variable",Op::Power},{"min_variable",Op::Min},{"max_variable",Op::Max},
        {"clamp_variable",Op::Clamp},{"abs_variable",Op::Abs},{"floor_variable",Op::Floor},
        {"ceil_variable",Op::Ceil},{"round_variable",Op::Round},{"sqrt_variable",Op::Sqrt},
        {"clear_variable",Op::Clear},{"has_variable",Op::Has},{"check_variable",Op::Check},
        {"log_variable",Op::Log}
    };
    if(k.starts_with("event_target:") || k.starts_with("global_event_target:")) return Op::Scope;
    auto it=names.find(k);
    return it==names.end()?Op::Invalid:it->second;
}
struct Shape {
    string group;
    std::vector<Shape> children;
};
struct Spec {
    Op op=Op::Invalid;
    string keyword,name,rhs,comparison="=",upper;
    bool global=false;
    std::vector<Shape> groups;
    bool trigger() const {
        return op==Op::Has || op==Op::Check || op==Op::HasTarget || op==Op::IsTarget || op==Op::AiReady;
    }
    bool matches(Access& a) const {
        if(op==Op::HasTarget || op==Op::IsTarget){
            auto ref=a.target(name,global,false);
            return !ref.empty() && (op==Op::HasTarget || a.current==ref);
        }
        if(op==Op::Has) return a.read(a.address(name)).has_value();
        if(op==Op::Check) return compare(a.eval(name),comparison,a.eval(rhs));
        return false;
    }
    void apply(Access& a) const {
        if(op==Op::Save || op==Op::Forget){
            Key key{global?"G":a.root,name};
            if(key.first.empty()) fail("missing root for target");
            if(op==Op::Forget) a.state.targets.erase(key);
            else{
                if(!a.live(a.current)) fail("invalid scope");
                a.state.targets[key]=a.current;
            }
            return;
        }
        auto key=a.address(name);
        if(op==Op::Clear){a.write(key,{});return;}
        auto n=a.read(key).value_or(0);
        auto value=rhs.empty()?0:a.eval(rhs);
        switch(op){
        case Op::Set:n=value;break;
        case Op::Add:n=bounded(n+value);break;
        case Op::Subtract:n=bounded(n-value);break;
        case Op::Multiply:n=product(n,value);break;
        case Op::Divide:n=quotient(n,value);break;
        case Op::Modulo:n=mod(n,value);break;
        case Op::Power:n=power(n,value);break;
        case Op::Min:n=(std::min)(n,value);break;
        case Op::Max:n=(std::max)(n,value);break;
        case Op::Clamp:n=between(n,value,a.eval(upper));break;
        case Op::Abs:n=unary("abs",n);break;
        case Op::Floor:n=unary("floor",n);break;
        case Op::Ceil:n=unary("ceil",n);break;
        case Op::Round:n=unary("round",n);break;
        case Op::Sqrt:n=unary("sqrt",n);break;
        default:fail("not an assignment");
        }
        a.write(key,n);
    }
};
inline Spec command(const sg::Node& n){
    Spec c;
    c.keyword=lower(n.key);
    c.op=opcode(c.keyword);
    c.global=c.keyword.find("global_event_target")!=string::npos;
    if(c.op==Op::Invalid || c.op==Op::Branch || c.op==Op::Scope) fail("unexpected command");
    if(c.op>=Op::Save && c.op<=Op::IsTarget){
        if(n.block || !identifier(n.value)) fail("invalid target name");
        c.name=n.value;
    }else if(c.op>=Op::Abs && c.op!=Op::Check){
        if(n.block && (n.children.size()!=1 || n.children[0].key!="var" || n.children[0].op!="=" ||
                       n.children[0].block)) fail("expected one variable");
        c.name=n.block?n.children[0].value:n.value;
    }else{
        if(!n.block || n.children.empty()) fail("expected variable block");
        if(n.children.size()==1 && c.op!=Op::Clamp){
            auto& one=n.children[0];
            if(one.block || one.key.empty()) fail("expected a variable and value");
            c.name=one.key;c.rhs=one.value;c.comparison=one.op;
        }else{
            std::map<string,string> f;
            for(auto& child:n.children){
                string k=lower(child.key);
                if(k=="which" || k=="name") k="var";
                if(k=="expression" || k=="expr") k="value";
                if(k=="op" || k=="compare") k="comparison";
                if(child.block || child.op!="=" || child.value.empty() || !f.emplace(k,child.value).second)
                    fail("duplicate or malformed field "+k);
            }
            if(!f.contains("var")) fail("missing var");
            c.name=f.at("var");
            if(n.find("which")) c.name="native:"+c.name;
            if(c.op==Op::Clamp){
                if(f.size()!=3 || !f.contains("min") || !f.contains("max")) fail("expected min/max");
                c.rhs=f.at("min");c.upper=f.at("max");
            }else{
                if(c.op==Op::Check && f.contains("comparison")){
                    c.comparison=f.at("comparison");f.erase("comparison");
                }
                if(f.size()!=2 || !f.contains("value")) fail("expected value");
                c.rhs=f.at("value");
            }
        }
        if(c.rhs.empty() || (c.op!=Op::Check && c.comparison!="=")) fail("invalid assignment");
        if(c.op==Op::Check) compare(0,c.comparison,0);
    }
    if(c.name.empty()) fail("empty variable name");
    return c;
}
} // namespace v2::flow
