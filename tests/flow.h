#pragma once
#include "../src/flow_script.h"
#include <cassert>
#include <cstdio>

inline void testFlow(){
    using namespace v2::flow;
    using v2::string;
    using v2::string_view;
    auto rejects=[](auto run){
        bool rejected=false;
        try{run();}catch(const std::runtime_error&){rejected=true;}
        assert(rejected);
    };
    auto number=[](string_view s){
        return evaluate(s,[](string_view)->Value{fail("not a constant");});
    };
    assert(number("1 + 2 * 3")==7000 && number("((1+2)*3)")==9000);
    assert(number("-2.5 * -4 + 1/3")==10333);
    assert(number("round(-1.5)+ceil(-1.8)+floor(2.8)")==-1000);
    assert(number("clamp(pow(2,3),3,7) + sqrt(2)")==8414);
    assert(number("max(1,2)+min(5,2)+abs(-1)+10%4")==7000);
    assert(number("1000000000 * 1.0")==maximum);
    assert(number("1 - -2")==3000 && display(-5050)=="-5.05" && display(1)=="0.001");
    for(auto bad:{"","0/0","1%0","1+","1.1111","()","unknown(2)","(3","1.2.3","pow(2,-1)",
                  "clamp(1,3,2)","1000000001","1000000000*1000000000","sqrt(-1)","1 2"})
        rejects([&]{number(bad);});
    puts("OK flow expression precedence, fixed point, overflow, rounding and invalid operands");

    State state;
    v2::sg::Records gui;
    std::map<string,Value> stock;
    Access a{state,gui,"C:AUS","C:AUS",[](string_view s){return scopeId(s) && s!="P:12";},
        [](string_view n){return n=="year"?1836000LL:0;},
        [&](const string& k)->std::optional<Value>{if(stock.contains(k)) return stock[k];return {};},
        [&](const string& k,Value v){stock[k]=v;}};
    auto spec=[](string_view line){return command(v2::sg::parseTree(line).children.at(0));};
    auto run=[&](string_view line){spec(line).apply(a);};
    auto matches=[&](string_view line){return spec(line).matches(a);};
    run("set_variable = { x = 12.75 }");
    run("set_variable = { global:factor = 3 }");
    run(R"-(calculate_variable = { var = budget expression = "(x + 2.25)*global:factor/2" })-");
    assert(matches("check_variable = { budget >= 22.50 }"));
    assert(matches("check_variable = { var = budget op = lt value = 23 }"));
    assert(matches("has_variable = x") && !matches("has_variable = other"));
    assert(a.eval("other")==0 && a.eval("game:year")==1836000);
    run("set_variable = { gui:cost = 100 }");
    assert(gui.at("AUS").vars.at("cost")==100);
    rejects([&]{run("add_to_variable = { gui:cost = 0.001 }");});
    run("set_variable = { native:rate = 5 }");
    run("multiply_variable = { which = rate value = 3 }");
    assert(stock.at("rate")==15000);
    rejects([&]{run("divide_variable = { budget = 0 }");});
    assert(a.eval("var:budget")==22500);
    run("add_to_variable = { x = 7.25 }");
    run("subtract_from_variable = { x = 2 }");
    run("multiply_variable = { x = 3 }");
    run("modulo_variable = { x = 20 }");
    run("clamp_variable = { var = x min = 3 max = 10 }");
    assert(a.eval("x")==10000);
    run("clear_variable = x");
    assert(!matches("has_variable = x"));
    for(auto bad:{"set_variable = { var = a value = 1 value = 2 }","check_variable = { a = 1 b = 1 }",
                  "save_event_target_as = invalid.name","set_variable = { x >= 1 }"})
        rejects([&]{spec(bad);});
    puts("OK flow variables, comparisons, failed writes, GUI and stock bridges");

    a.current="C:PRU";
    run("save_event_target_as = peer");
    run("save_global_event_target_as = ally");
    run("set_variable = { supply = 42 }");
    assert(matches("is_event_target = peer"));
    a.current="P:619";
    run("save_event_target_as = city");
    run("set_variable = { cost = 5.5 }");
    run("set_variable = { root:from_city = cost }");
    a.current="C:AUS";
    assert(matches("has_event_target = peer") && !matches("is_event_target = peer"));
    assert(a.eval("event_target:peer.supply + event_target:city.cost")==47500);
    assert(a.eval("from_city")==5500);
    a.root="C:BEL";
    assert(!matches("has_event_target = peer") && matches("has_global_event_target = ally"));
    assert(a.eval("global_event_target:ally.supply")==42000);
    a.root="C:AUS";
    a.current="P:12";
    rejects([&]{run("save_event_target_as = invalid");});
    a.current="O:619:12345";
    run("save_event_target_as = worker");
    run("set_variable = { local = 0 }");
    assert(!scopeId("O:0:123") && !scopeId("P:99999999") && !scopeId("C:toolong"));
    string original="name=\"a\n# athena_flow_v1 v C:AUS quote 1\nb\"\r\n# athena_flow_v1 v C:AUS wrong xx\n";
    auto bytes=original+state.save();
    auto copy=load(bytes);
    assert(copy.vars==state.vars && copy.targets==state.targets);
    strip(bytes);assert(bytes==original);
    assert(load("date=1836.1.1").vars.empty());
    run("clear_event_target = peer");
    rejects([&]{a.eval("event_target:peer.supply");});
    puts("OK scoped targets, POP identifiers, save round-trip and malformed record isolation");

    std::vector<Spec> specs;
    unsigned warnings=0;
    auto compile=[&](string_view s){
        return preprocess(s,[&](Spec spec){specs.push_back(std::move(spec));return unsigned(specs.size()-1);},
            [&](size_t,const string&){++warnings;});
    };
    assert(compile("# if = { }\n name=\"if = { }\" set_variable={which=stock value=10}").empty());
    auto text=compile(R"(
        country_event = { id = 1 option = {
            name = "A" if = { limit = { AND = { tag = AUS check_variable = { x >= 1 } } }
                if = { limit = { always = no } money = 10 } else = { money = 1 }
            } # branch
            else_if = { limit = { tag = FRA } global_event_target:peer = { money = var:payment } }
            else = { set_variable = { result = 0 } }
            prestige = 3
        } })");
    assert(!warnings && text.find("ath_flow")!=text.npos && text.find("prestige = 3")!=text.npos);
    assert(specs.back().op==Op::Branch && specs.back().groups.size()==5);
    assert(specs.back().groups.front().children.at(0).children.size()==2);
    compile("if={limit={always=no} money=1 else={money=2}}");
    assert(!warnings && specs.back().groups.size()==3);
    compile("if={money=1} else={money=2}");
    compile("else={money=3}");
    compile("if={limit={} prestige=2}");
    assert(warnings==3 && specs.back().op==Op::Invalid);
    puts("OK nested if chains, alternate syntax, comments, vanilla compatibility and invalid branches");
}
