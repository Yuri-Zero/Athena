#pragma once
#include "../src/sg_logic.h"
#include <cassert>
#include <cstdio>

inline void testScriptedLogic(){
    using namespace v2::sg;
    using v2::string;
    using v2::string_view;
    struct Script {bool effect;string code;};
    struct Call {int id;uintptr_t country;};
    std::vector<Script> scripts;
    std::vector<Call> calls;
    Register registrar=[&](bool effect,string_view code){
        scripts.push_back({effect,string(code)});
        return int(scripts.size()-1);
    };
    Native native=[&](bool effect,int id,uintptr_t country){
        assert(id>=0 && size_t(id)<scripts.size() && scripts[id].effect==effect);
        calls.push_back({id,country});
        return scripts[id].code.find("denied")==string::npos;
    };
    Data data;
    Context ctx(data,"RUS",10,native);
    auto run=[&](string_view script,bool effect=false){
        auto block=parseTree(script);
        compileBlock(block,effect,registrar);
        return ctx.run(block,effect);
    };

    // Both compact assignments and explicit operands; temporary variables
    // shadow the country variable until cleared or the context is discarded.
    assert(run(R"(
        set_variable = { score = 5 }
        add_to_variable = { var = score value = +4 }
        subtract_from_variable = { score = 2 }
        multiply_variable = { score = 3 }
        divide_variable = { score = 2 }
        modulo_variable = { score = 7 }
        set_variable = { copied = var:score }
        clamp_variable = { var = score min = 4 max = 8 }
        set_variable = { zero = 0 }
    )",true));
    assert(data.vars.at("copied")==3 && ctx.number("?score")==4);
    assert(run("has_variable=zero check_variable={zero=0} not={has_variable=missing}"));
    assert(run(R"(
        set_temp_variable = { score = 10 }
        add_to_temp_variable = { score = 4 }
        subtract_from_temp_variable = { score = 2 }
        multiply_temp_variable = { score = 5 }
        divide_temp_variable = { score = 3 }
        has_temp_variable = score
        check_variable = { score = 20 }
    )"));
    assert(data.vars.at("score")==4 && ctx.number("score")==20);
    assert(Context(data,"RUS",10,native).number("score")==4);
    assert(run("clear_temp_variable=score clear_variable=zero",true));
    assert(ctx.number("score")==4 && !data.vars.contains("zero") && !ctx.temp.vars.contains("score"));
    assert(run(R"(
        set_variable = { maxed = 1000000000 }
        multiply_variable = { maxed = 1000000000 }
        set_variable = { low = -1000000000 }
        subtract_from_variable = { low = 5 }
    )",true));
    assert(ctx.number("maxed")==valueLimit && ctx.number("low")==-valueLimit);

    // Exercise both the AST operator and named comparator forms.
    for(auto item:{"score = 4","score == 4","score != 8","score >= 4","score <= 4",
                   "score > copied","score < 5","var=score compare=greater_than_or_equals value=4",
                   "var=score compare=lt value=6","which=score compare=not_equals value=3"})
        assert(run("check_variable={"+string(item)+"}"));
    assert(!run("check_variable={score>4}"));
    assert(run(R"(
        AND = {
            tag = RUS
            OR = { tag = FRA check_variable = { copied < score } }
            NOT = { check_variable = { score = 1 } }
            NOR = { tag = FRA always = no }
        }
    )"));
    assert(!run("NOR={always=no always=yes}"));
    assert(run(R"(
        if = {
            limit = { or = { tag = FRA tag = RUS } }
            if = { limit = { check_variable = { score > 10 } } set_variable = { branch = 1 } }
            else = { set_variable = { branch = 2 } }
        }
        else = { set_variable = { branch = 3 } }
        if = { limit = { always = no } set_variable = { branch = 4 } }
        else = { add_to_variable = { branch = 10 } }
    )",true));
    assert(ctx.number("branch")==12);
    assert(scripts.empty() && calls.empty());

    // Dynamic grid with a separate entry window, mutable source array,
    // temporary properties, two kinds of click and an availability test.
    auto definition=parseTree(R"(
        scripted_gui = {
            roster_panel = {
                context_type = player_context
                window_name = ArmyRoster
                initially_visible = no
                parent_window_token = top_bar
                dirty = revision
                potential = { tag = RUS }
                visible = { NOT = { has_variable = closed } }
                dynamic_lists = {
                    Companies = { array = companies entry_container = CompanyLine }
                    Reserves = {
                        array = waiting entry_container = ReserveLine
                        index = slot value = strength change_scope = yes
                    }
                }
                effects = {
                    recruit_click = {
                        add_to_array = { companies = 11 }
                        add_to_variable = { revision = 1 }
                    }
                    dismiss_click = { remove_from_array = { companies = 11 } }
                    select_right_shift_control_alt_click = { set_variable = { selected = v } }
                    on_close = { set_variable = { closed = 1 } }
                }
                triggers = {
                    select_visible = { check_variable = { companies^num > 0 } }
                    select_control_alt_shift_right_click_enabled = {
                        set_temp_variable = { frame = 2 }
                        check_variable = { i >= 0 }
                    }
                }
                properties = {
                    emblem = { frame = frame image = GFX_strength }
                    caption = { text = "[?i] / [?v]" x = i y = 0 }
                }
            }
        }
    )");
    auto b=parseBinding(definition.children.at(0).children.at(0),registrar);
    assert(b.id=="roster_panel" && b.window=="ArmyRoster" && b.dirty=="revision");
    assert(!b.initiallyVisible && b.token=="top_bar" && ctx.run(b.potential) && ctx.run(b.visible));
    auto& grid=b.lists.at("Companies");
    assert(grid.array=="companies" && grid.container=="CompanyLine" && !grid.changeScope);
    assert(grid.index=="i" && grid.value=="v");
    auto& reserves=b.lists.at("Reserves");
    assert(reserves.changeScope && reserves.index=="slot" && reserves.value=="strength");
    assert(!ctx.run(b.triggers.at("select_visible")));
    assert(ctx.run(b.effects.at("recruit_click"),true));
    assert(ctx.run(b.triggers.at("select_visible")) && ctx.number("revision")==1);
    assert(run("has_array=companies is_in_array={companies=11}"));
    assert(run(R"(
        add_to_array = { companies = 33 }
        add_to_array = { array = companies index = 1 value = 22 }
        set_temp_variable = { i = 1 }
        set_array_element = { array = companies index = i value = 24 }
        set_temp_variable = { v = companies^i }
    )",true));
    assert(ctx.number("companies^num")==3 && ctx.number("companies^0")==11 && ctx.number("v")==24);
    assert(run("check_variable={var:companies^?i=24} check_variable={?companies^num=3}"));
    assert(ctx.number("companies^-1")==0 && ctx.number("companies^3")==0);
    assert(ctx.run(b.triggers.at("select_alt_ctrl_shift_right_click_enabled")));
    assert(ctx.number(b.properties.at("emblem").get("frame"))==2);
    assert(b.properties.at("caption").get("text")=="[?i] / [?v]");
    assert(ctx.run(b.effects.at("select_alt_ctrl_shift_right_click"),true));
    assert(data.vars.at("selected")==24);
    assert(ctx.run(b.effects.at("dismiss_click"),true));
    assert(ctx.array("companies")==std::vector<int>({24,33}));
    assert(run("remove_from_array={array=companies index=0}",true));
    assert(ctx.number("companies^0")==33);
    assert(run(R"(
        add_to_temp_array = { companies = 90 }
        set_temp_array_element = { array = companies index = 0 value = 91 }
        check_variable = { companies^0 = 91 }
        remove_from_temp_array = { companies = 91 }
        check_variable = { companies^num = 0 }
        clear_temp_array = companies
        check_variable = { companies^0 = 33 }
    )"));
    assert(run("clear_array=companies",true) && !data.arrays.contains("companies"));
    ctx.indexOf=[](string_view tag){return tag=="RUS"?10:tag=="FRA"?20:0;};
    assert(run("add_to_array={waiting=RUS} add_to_array={waiting=FRA}",true));
    assert(ctx.number("waiting^0")==10 && ctx.number("waiting^1")==20);
    assert(run("is_in_array={waiting=FRA} check_variable={waiting^0=RUS}"));
    assert(ctx.run(b.effects.at("on_close"),true) && !ctx.run(b.visible));
    assert(scripts.empty() && calls.empty());

    // A trigger can build a temporary list for another widget. The entry
    // being rendered already has v and i; a nested loop must restore them.
    auto predicate=[&](Context& scope,string_view code){
        auto tree=parseTree(code);
        compileBlock(tree,false,registrar);
        return scope.run(tree);
    };
    Data roster;
    roster.arrays={{"soldiers",{4,0,-3,4}},{"reserve",{9,8}},{"empty",{}}};
    Context row(roster,"RUS",10,native);
    row.temp.vars={{"v",71},{"i",9}};
    auto filter=R"(
        clear_temp_array = active
        all_of = {
            array = soldiers
            add_to_temp_array = { active = v }
            check_variable = { soldiers^i = v }
        }
    )";
    assert(predicate(row,filter) && predicate(row,filter));
    assert(row.array("active")==roster.arrays.at("soldiers") && !roster.arrays.contains("active"));
    assert(row.number("v")==71 && row.number("i")==9);
    assert(predicate(row,R"(
        any_of = {
            array = active index = pos value = count
            add_to_temp_array = { visited = pos }
            check_variable = { count = 0 }
        }
    )"));
    assert(row.array("visited")==std::vector<int>({0,1}));
    assert(!row.temp.vars.contains("pos") && !row.temp.vars.contains("count"));
    assert(!predicate(row,"all_of={array=active add_to_temp_array={until_negative=v} check_variable={v>=0}}"));
    assert(row.array("until_negative")==std::vector<int>({4,0,-3}));
    assert(!row.failed && row.number("v")==71 && row.number("i")==9);
    assert(predicate(row,"all_of={array=empty always=no} all_of={array=missing always=no}"));
    assert(!predicate(row,"any_of={array=empty always=yes}"));
    assert(!predicate(row,"any_of={array=missing always=yes}"));
    assert(predicate(row,R"(
        all_of = {
            array = reserve
            any_of = { array = active check_variable = { v < 0 } }
            check_variable = { v = reserve^i }
            add_to_temp_array = { nested = v }
        }
        all_of = {
            array = active
            clear_temp_array = active
            add_to_temp_array = { rebuilt = v }
            clear_temp_variable = i
        }
    )"));
    assert(row.array("nested")==roster.arrays.at("reserve"));
    assert(row.array("rebuilt")==roster.arrays.at("soldiers") && row.array("active").empty());
    assert(row.number("v")==71 && row.number("i")==9);
    Context broken=row;
    assert(!predicate(broken,"not={any_of={array=reserve divide_temp_variable={v=0}}}"));
    assert(broken.failed && broken.number("v")==71 && broken.number("i")==9);
    Context unchecked=row;
    assert(!unchecked.run(parseTree("all_of={array=reserve set_variable={forbidden=v}}")));
    assert(unchecked.failed && !roster.vars.contains("forbidden"));
    roster.arrays["large"].resize(arrayLimit,1);
    Context many=row;
    assert(predicate(many,"all_of={array=large check_variable={v=1}}"));
    assert(!predicate(many,"all_of={array=large all_of={array=large always=yes}}"));
    assert(many.failed && many.number("v")==71 && many.number("i")==9);

    // change_scope selected a foreign country. ROOT must temporarily use
    // the player's built-in values without discarding the entry variables.
    row.country=20;row.tag="FRA";
    row.refreshScope=[](Context& scope){
        scope.temp.vars["money"]=int(scope.country)*100;
        scope.temp.vars["leaders"]=int(scope.country)*2;
        scope.temp.vars["country_index"]=int(scope.country);
    };
    row.refreshScope(row);
    assert(predicate(row,R"(
        tag = FRA
        ROOT = {
            tag = RUS
            check_variable = { money = 1000 }
            check_variable = { leaders = 20 }
            check_variable = { country_index = 10 }
            check_variable = { i = 9 }
            set_temp_variable = { root_money = money }
        }
        check_variable = { money = 2000 }
        check_variable = { leaders = 40 }
        check_variable = { country_index = 20 }
        check_variable = { root_money = 1000 }
    )"));
    assert(row.tag=="FRA" && row.country==20);
    assert(!predicate(row,"ROOT={check_variable={money=2000}}"));
    assert(row.number("money")==2000 && row.number("leaders")==40);
    row.temp.vars.erase("country_index");
    assert(!predicate(row,"ROOT={divide_temp_variable={money=0}}") && row.failed);
    assert(!row.temp.vars.contains("country_index") && row.number("money")==2000 && row.tag=="FRA");
    assert(scripts.empty() && calls.empty());

    // Register once per native block, then verify runtime dispatch, scope
    // switching and short-circuiting without a game process.
    auto bridge=parseTree(R"(
        approval = {
            window_name = meeting
            parent_window_name = staff
            visible = {
                ROOT = { tag = RUS has_country_flag = ready }
                THIS = { tag = FRA }
                OR = { always = yes has_country_flag = denied }
            }
            effects = {
                sign_click = {
                    if = {
                        limit = { has_country_flag = eligible }
                        native = { prestige = 2 set_country_flag = "signed" }
                    }
                    else = { prestige = -1 }
                }
            }
        }
    )");
    auto approval=parseBinding(bridge.children.at(0),registrar);
    assert(approval.parent=="staff" && scripts.size()==5 && calls.empty());
    assert(!scripts[0].effect && scripts[0].code=="has_country_flag = ready");
    assert(scripts[3].effect && scripts[3].code.find("prestige = 2")!=string::npos);
    assert(scripts[3].code.find("set_country_flag = \"signed\"")!=string::npos);
    ctx.country=20;ctx.tag="FRA";
    assert(ctx.run(approval.visible));
    assert(calls.size()==1 && calls[0].country==10 && calls[0].id==0);
    assert(ctx.country==20 && ctx.tag=="FRA");
    assert(ctx.run(approval.effects.at("sign_click"),true));
    assert(calls.size()==3 && calls[1].id==2 && calls[2].id==3 && calls[2].country==20);
    assert(!run("has_country_flag=denied") && !run("set_country_flag=denied",true));

    auto failRun=[&](string_view code){
        Data scratch;
        scratch.vars["a"]=25;
        scratch.arrays["full"].resize(arrayLimit,7);
        auto before=calls.size();
        Context bad(scratch,"RUS",10,native);
        auto block=parseTree(code);
        compileBlock(block,true,registrar);
        assert(!bad.run(block,true) && bad.failed);
        assert(scratch.vars.size()==1 && scratch.arrays.size()==1);
        assert(bad.temp.vars.empty() && bad.temp.arrays.empty());
        assert(scratch.vars.at("a")==25 && scratch.arrays.at("full").size()==arrayLimit);
        assert(scratch.arrays.at("full").front()==7);
        assert(!bad.run(approval.effects.at("sign_click"),true));
        assert(calls.size()==before);
    };
    for(auto invalid:{"divide_variable={a=0}","modulo_variable={a=0}","clamp_variable={var=a min=5 max=2}",
                      "divide_variable={missing=0}","modulo_variable={missing=0}",
                      "clamp_variable={var=missing min=5 max=2}",
                      "add_to_array={array=missing index=1 value=3}",
                      "set_array_element={array=missing index=0 value=3}",
                      "remove_from_array={array=missing index=0}",
                      "if={limit={divide_temp_variable={t=0}} prestige=1}",
                      "if={limit={NOT={divide_temp_variable={t=0}}} prestige=1} else={prestige=2}",
                      "if={limit={if={limit={set_temp_array_element={array=t index=0 value=9}} always=yes}} prestige=1} prestige=3",
                      "add_to_array={full=1}","set_array_element={array=full index=-1 value=8}",
                      "remove_from_array={array=full index=4096}"})
        failRun(invalid);
    Data empty;
    Context fresh(empty,"RUS",10,native);
    auto noOp=parseTree("remove_from_array={missing=5}");
    compileBlock(noOp,true,registrar);
    assert(fresh.run(noOp,true) && !empty.arrays.contains("missing"));

    auto reject=[](string_view body){
        bool threw=false;
        try{
            auto tree=parseTree("test = { window_name = win "+string(body)+" }");
            parseBinding(tree.children.at(0),[](bool,string_view){return -1;});
        }catch(const std::runtime_error& e){
            threw=true;
            assert(string_view(e.what()).find("line ")!=string_view::npos);
        }
        assert(threw);
    };
    for(auto bad:{"context_type=selected_country_context","window_name=second",
                  "parent_window_token=top_bar parent_window_name=other",
                  "dynamic_lists={grid={array=a}}","dynamic_lists={grid={array=a entry_container=z index=v}}",
                  "visible={tag=XX}","visible={always=maybe}","visible={set_variable={x=1}}",
                  "visible={check_variable={var=x compare=unknown value=1}}","visible={else={always=yes}}",
                  "visible={limit={tag=RUS}}","effects={bad={}}","effects={x_click={if={}}}",
                  "visible={if={limit={} limit={}}}","visible={check_variable={arr^=4}}",
                  "visible={all_of={always=yes}}","visible={any_of={array=a value=i}}",
                  "visible={all_of={array=a array=b}}","visible={any_of={array=a index={}}}",
                  "visible={all_of={array=a add_to_array={b=v}}}",
                  "visible={any_of={array=a if={limit={} set_variable={bad=1}}}}",
                  "effects={x_click={all_of={array=a always=yes}}}",
                  "visible={check_variable={arr^i^k=0}}","visible={check_variable={arr^1000000001=0}}",
                  "effects={x_click={set_variable={score > 4}}}","effects={x_click={set_variable={score=-1000000001}}}",
                  "effects={x_click={remove_from_array={array=a index=1000000001}}}",
                  "effects={x_click={remove_from_array={array=a index=var:1000000001}}}",
                  "effects={x_click={remove_from_array={array=a index=1.5}}}",
                  "effects={x_click={remove_from_array={array=a index=0 index=2}}}",
                  "effects={x_click={remove_from_array={array=a index=+-2}}}",
                  "effects={x_click={set_array_element={array=a value=2}}}",
                  "effects={x_control_click={} x_ctrl_click={}}","triggers={x_click={}}",
                  "properties={flag={unexpected=2}}","effects={x_click={native={prestige=2}}}"})
        reject(bad);
    std::puts("OK scripted GUI logic: conditions, arrays, dynamic bindings, modifier clicks and native dispatch");
}
