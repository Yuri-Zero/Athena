#pragma once
#include "../src/sg_ai.h"
#include "../src/sg_store.h"
#include <cassert>
#include <cstdio>

inline void testScriptedAi(){
    using namespace v2::sg;
    using v2::string;
    using v2::string_view;
    Register reg=[](bool,string_view){return 0;};
    Native native=[](bool,int,uintptr_t){return true;};
    auto test=[](Context& c,const Node& n){return c.run(n);};
    auto ready=[](const Node&){return true;};
    auto reject=[](auto verify){
        bool caught=false;
        try{verify();}catch(const std::runtime_error&){caught=true;}
        assert(caught);
    };
    Windows windows;
    auto control=[&](string id,string win="panel",Kind kind=Kind::Button){
        Widget w;w.kind=kind;w.id=id;
        windows[win].widgets.push_back(w);
    };
    control("grant");control("hold");control("manual");control("queue","panel",Kind::Grid);
    control("pick","row");
    auto parse=[&](string options){
        auto root=parseTree(R"(
            rules = {
                window_name = panel
                initially_visible = no
                potential = { tag = PRU }
                visible = { NOT = { has_variable = hidden } }
                triggers = {
                    grant_click_enabled = { check_variable = { budget >= 10 } }
                    hold_visible = { NOT = { has_variable = hide_hold } }
                    pick_click_enabled = { check_variable = { v > 0 } }
                }
                effects = {
                    grant_click = { subtract_from_variable = { budget = 10 } }
                    hold_click = { set_variable = { waiting = 1 } }
                    manual_click = { set_variable = { manual = 1 } }
                    pick_click = { set_variable = { picked = v } }
                }
                dynamic_lists = { queue = { array = items entry_container = row } }
        )"+options+" }");
        auto b=parseBinding(std::move(root.children.at(0)),reg);
        ai::bind(b,windows);
        return b;
    };
    assert(parse("").ai.actions.empty());
    for(string bad:{"","cooldown_days = 3","cooldown_days = 0 grant_click = { weight = 1 }",
            "grant_click = { }","grant_click = { weight = -1 }","grant_click = { weight = 1.2 }",
            "grant_click = { weight = 0 weight = 3 }","unknown_click = { weight = 3 }",
            "on_close = { weight = 1 }","grant_click = { weight = 1 typo = 1 }",
            "grant_click = { weight = 1 trigger = { set_variable = { edit = 2 } } }",
            "pick_click = { weight = 1 }","pick_click = { weight = 1 grid = other }"})
        reject([&]{parse("ai = { "+bad+" }");});
    puts("OK AI policy opt-in, required weights, unknown effects, invalid conditions and row binding");

    auto b=parse(R"(
        ai = {
            trigger = { has_variable = armed }
            grant_click = { weight = 3 trigger = { NOT = { has_variable = stop } } }
            hold_click = { weight = var:preference }
        }
    )");
    Bindings parents;
    Data d;
    auto choose=[&](int day,bool probe=false,string tag="PRU"){
        Context c(d,tag,123,native);
        return ai::select(b,parents,windows,c,day,probe,test,ready);
    };
    assert(choose(1).action.empty());
    d.vars={{"armed",1},{"preference",1}};
    assert(choose(1).action=="hold_click" && choose(1,false,"FRA").action.empty());
    d.vars["hide_hold"]=1;
    assert(choose(1).action.empty());
    d.vars["budget"]=10;
    assert(choose(1).action=="grant_click");
    d.vars["stop"]=1;
    assert(choose(1).action.empty());
    d.vars.erase("stop");
    windows.at("panel").widgets[0].enabled=false;
    assert(choose(1).action.empty());
    windows.at("panel").widgets[0].enabled=true;
    d.vars.erase("hide_hold");
    d.vars["hidden"]=1;
    assert(choose(1).action.empty());
    d.vars.erase("hidden");
    d.vars["preference"]=0;
    assert(choose(1).action=="grant_click");
    d.vars["preference"]=1;
    int grants=0;
    for(int day=1;day<=2000;++day){
        auto choice=choose(day);
        assert(choice.action=="grant_click" || choice.action=="hold_click");
        assert(choice.action==choose(day).action);
        grants+=choice.action=="grant_click";
    }
    assert(grants>1400 && grants<1600);
    assert(!choose(20,true).action.empty() && d.vars.at("budget")==10 && d.aiDays.empty());
    auto unavailable=[](const Node&){return false;};
    Context probe(d,"PRU",123,native);
    probe.indexOf=[](string_view){return 55;};
    assert(ai::weightOf(probe,"var:GDP")==0);
    probe.temp.vars["GDP"]=77;
    assert(ai::weightOf(probe,"var:GDP")==77);
    assert(ai::select(b,parents,windows,probe,20,false,test,unavailable).action.empty());
    printf("OK AI buttons, filtered conditions and reproducible 3:1 weights (%d/%d)\n",grants,2000-grants);

    b=parse("ai = { cooldown_days = 7 pick_click = { grid = queue weight = var:v trigger = { check_variable = { i = 2 } } } }");
    d.arrays["items"]={4,-1,15};
    auto pick=choose(670140);
    assert(pick.row==2 && pick.action=="pick_click");
    Context click(d,"PRU",123,native);
    click.temp=std::move(pick.temp);
    assert(click.run(b.effects.at(pick.action),true) && d.vars.at("picked")==15);
    b.lists.at("queue").changeScope=true;
    reject([&]{ai::bind(b,windows);});
    b.lists.at("queue").changeScope=false;
    ai::bind(b,windows);
    d.aiDays[b.id]=670140;
    assert(choose(670146).action.empty() && choose(670147).row==2);
    Records records{{"PRU",d},{"FRA",Data{}}};
    auto saved=serialize(records);
    auto loaded=readRecords(saved);
    assert(loaded.size()==1 && loaded.at("PRU").aiDays.at(b.id)==670140);
    assert(!ai::due(b,loaded.at("PRU"),670146) && ai::due(b,Data{},670141));
    b.ai.cooldown=0;
    assert(!ai::due(b,loaded.at("PRU"),680000));
    stripRecords(saved);assert(saved.empty());
    assert(readRecords("# athena_sgui_v1 PRU ai_day rules -1\n").empty());
    puts("OK AI rows, cooldown, once-per-country, save round-trip and invalid day isolation");
}
