#pragma once
#include "../src/leader_save.h"
#include <cassert>
#include <cstdio>

inline void testHistoricalLeaders(){
    using namespace v2::history;
    using v2::string;
    using v2::string_view;

    const int today=date("1836.3.1");
    assert(epoch==43800000 && date("1.1.1")==365 && date("9999.12.31")==lastDay);
    assert(today==1836*365+59 && today-date("1836.2.28")==1);
    assert(date("1837.1.1")-date("1836.1.1")==365);
    for(int day=date("1836.1.1");day<=date("1836.12.31");++day)
        assert(date(formatDate(day))==day);
    for(auto s:{"0.1.1","1836.0.1","1836.2.29","1836.4.31","1836.12.0","1836.13.1",
                "10000.1.1","1836.1","1836.1.1.1","","1836.1.x"})
        assert(!date(s));
    assert(prestigeValue("0.005")==5 && prestigeValue("0.45")==450 && prestigeValue("1.0")==1000);
    for(auto s:{"1.1","0.0001","1.","x","-1","-0.5","0.+1","++0.1"}) assert(prestigeValue(s)<0);

    Catalog defs;
    unsigned warnings=0;
    auto report=[&](size_t,string_view msg){assert(!msg.empty());++warnings;};
    parseDefinitions("\xef\xbb\xbf" R"(
        # Quoted punctuation must not terminate the definition.
        RUS_ONE = {
            name = "历史将领 #1"
            type = general country = RUS
            birth_date = 1800.3.2 death_date = 1850.7.1
            portrait = "russian_general_5"
            personality = historic_custom background = officer prestige = 0.4
        }
        SEA = { NAME = "An Admiral" type = admiral age = 45 }
        BAD1 = { name = A type = 6 }
        BAD2 = { name = A name = B }
        BAD3 = { name = A age = 42 birth_date = 1794.1.1 }
        BAD4 = { name = A bogus = 1 }
        BAD5 = { name = A personality = { nested = 1 } }
        BAD6 = { type = general }
        OTHER = { name = "Another General" }
    )",defs,report);
    assert(warnings==6 && defs.size()==3 && defs.at("RUS_ONE").at("name")=="历史将领 #1");
    parseDefinitions("OTHER = {name = Replacement} OTHER = {name = Invalid age = -1}",defs,report);
    assert(defs.size()==3 && defs.at("OTHER").at("name")=="Replacement");
    parseDefinitions("UNFINISHED = { name = A",defs,report);
    assert(!defs.contains("UNFINISHED"));
    parseDefinitions("BAD_QUOTE = { name = \"unterminated\n }",defs,report);
    assert(!defs.contains("BAD_QUOTE"));
    assert(!action("has_historical_leader",false) && !action("rebel_leader",true));
    for(const auto& a:actions) assert(action(a.name,a.op>=Op::Has)==&a);
    auto valid=[](string_view key,Fields fields){
        string error;
        auto a=action(key,false);
        if(!a) a=action(key,true);
        assert(a);
        auto ok=validate(*a,fields,error);
        assert(ok || !error.empty());
        return ok;
    };
    assert(valid("has_leader_named",{{"name"," Ivan Paskevich"}}));
    assert(!valid("has_leader_named",{{"id","A"}}));
    assert(!valid("has_leader_named",{{"name"," \t"}}));
    for(auto selector:{Fields{{"name","Ivan Paskevich"}},Fields{{"leader_id","73"}},Fields{{"id","RUS_ONE"}}}){
        assert(valid("rebel_leader",selector));
        auto diplomat=selector;
        diplomat["target"]="FRA";
        assert(valid("defect_leader",diplomat));
        assert(!valid("defect_leader",selector));
        auto scheduled=selector;
        scheduled["death_date"]="1862.1.1";
        assert(valid("set_leader_death_date",scheduled));
        auto face=selector;
        face["portrait"]="russian_general_0";
        assert(valid("set_leader_portrait",face));
    }
    assert(!valid("defect_leader",{{"name","A"},{"id","A"},{"target","FRA"}}));
    assert(!valid("rebel_leader",{{"leader_id","2"},{"name","A"}}));
    assert(!valid("rebel_leader",{}));
    assert(!valid("rebel_leader",{{"id","bad id"}}));
    assert(valid("set_leader_traits",{{"name","Officer One"},{"personality","steady"}}));
    assert(valid("set_leader_traits",{{"leader_id","534"},{"background","war_college"}}));
    assert(!valid("set_leader_traits",{{"id","HERO"},{"name","Officer One"},{"personality","steady"}}));
    assert(!valid("set_leader_traits",{{"leader_id","0"},{"background","war_college"}}));
    assert(!valid("set_leader_traits",{{"leader_id","1"},{"name","A"},{"background","war_college"}}));
    assert(!valid("set_leader_traits",{{"id","A"}}));
    assert(!valid("set_leader_death_date",{{"id","A"},{"death_date","1840.2.29"}}));
    assert(!valid("set_leader_portrait",{{"id","A"},{"portrait",""}}));
    assert(!valid("defect_leader",{{"id","A"},{"target","REB"}}));
    assert(!valid("defect_leader",{{"id","A"},{"target","Fr"}}));
    assert(!valid("defect_leader",{{"id","A"}}));
    assert(!valid("has_historical_leader",{{"id","A"},{"defected","maybe"}}));
    assert(valid("defect_leader",{{"id","A"},{"target","D02"}}));
    assert(valid("set_leader_traits",{{"id","A"},{"personality","custom_1"}}));
    puts("OK historical leaders: calendar, definitions, invalid fields and action scopes");

    Leader general,admiral,fallback,invalid;
    string error;
    Fields native{{"name","Ivan Paskevich"},{"personality","brilliant"}};
    assert(extendDefinition(native,defs,"RUS",false,error) && native.size()==2);
    Fields link{{"name"," 历史将领 #1 "},{"personality","brilliant"},{"age","26"}};
    assert(extendDefinition(link,defs,"RUS",false,error));
    assert(get(link,"id")=="RUS_ONE" && get(link,"personality")=="brilliant" &&
           get(link,"age")=="26" && !link.contains("birth_date") && get(link,"background")=="officer");
    Fields admiralLink{{"id","SEA"}};
    assert(!extendDefinition(admiralLink,defs,"RUS",false,error));
    assert(extendDefinition(admiralLink,defs,"RUS",true,error) && get(admiralLink,"name")=="An Admiral");
    Fields explicitFields{{"name","Max"},{"age","29"}};
    assert(extendDefinition(explicitFields,defs,"RUS",true,error));
    Leader noId;
    assert(makeLeader(noId,explicitFields,"RUS",today,error) && noId.admiral && noId.id.empty());
    auto ambiguous=defs;
    ambiguous["ALSO"]=defs.at("RUS_ONE");
    for(auto& tag:{"FRA","RUS"}){
        Fields same{{"name","历史将领 #1"}};
        assert(extendDefinition(same,ambiguous,tag,false,error) && same.size()==1);
        assert(extendDefinition(same,defs,tag,true,error) && same.size()==1);
    }
    assert(!makeLeader(invalid,defs.at("RUS_ONE"),"FRA",today,error));
    assert(!makeLeader(invalid,defs.at("RUS_ONE"),"RUS",date("1850.7.1"),error));
    assert(!makeLeader(invalid,defs.at("RUS_ONE"),"RUS",date("1799.1.1"),error));
    assert(!makeLeader(invalid,{{"id","MISSING"}},"RUS",today,error));
    assert(makeLeader(general,defs.at("RUS_ONE"),"RUS",today,error));
    assert(makeLeader(admiral,defs.at("SEA"),"ENG",today,error));
    assert(makeLeader(fallback,defs.at("OTHER"),"RUS",today,error));
    assert(fallback.age(today)==30 && !fallback.due(lastDay));
    assert(!general.admiral && general.age(today)==35 && general.age(today+1)==36);
    assert(admiral.admiral && admiral.age(today)==45 && admiral.age(today+365)==46);
    assert(matches(general,{{"age","35"},{"max_age","35"}},today));
    assert(!matches(general,{{"max_age","34"}},today));
    assert(!matches(admiral,{{"type","general"}},today));
    assert(!general.due(general.death-1) && general.due(general.death) && general.due(general.death+1));
    assert(!change(general,Op::Death,{{"death_date","1799.12.31"}},today));
    assert(!general.dead && general.death==date("1850.7.1"));
    general.nativeId=11;
    admiral.nativeId=12;
    assert(change(general,Op::Portrait,{{"portrait","custom_general"}},today));
    assert(change(general,Op::Traits,{{"background","strategist"}},today));
    assert(general.personality=="historic_custom" && general.background=="strategist");
    assert(!change(general,Op::Defect,{{"target","RUS"}},today) && !general.defected);
    assert(change(general,Op::Rebel,{},today) && general.owner=="REB" && general.rebelled);
    assert(!change(general,Op::Rebel,{},today));
    assert(change(general,Op::Defect,{{"target","FRA"}},today));
    assert(!matches(general,{{"country","RUS"}},today));
    assert(matches(general,{{"country","FRA"},{"rebelled","yes"},{"defected","yes"},
                            {"background","strategist"},{"personality","historic_custom"}},today));
    assert(general.nativeId==11 && general.portrait=="custom_general");
    auto killed=general;
    assert(change(killed,Op::Death,{{"death_date","1836.3.1"}},today) && killed.dead && killed.death==today);
    assert(!matches(killed,{},today) && !change(killed,Op::Defect,{{"target","ENG"}},today));
    assert(change(admiral,Op::Death,{{"death_date","1836.3.2"}},today) && admiral.due(today+1));
    assert(change(admiral,Op::Death,{{"death_date","none"}},today) && !admiral.due(lastDay));
    assert(change(admiral,Op::Death,{{"death_date","1836.3.1"}},today) && admiral.dead);
    assert(!admiral.due(today+1) && !matches(admiral,{},today));
    puts("OK historical leaders: birthday, traits, portrait, rebellion, defection and death");

    const Roster roster{{general.id,general},{admiral.id,admiral}};
    auto originalOfficer=general;
    originalOfficer.birth=0;
    auto scheduled=serialize({{originalOfficer.id,originalOfficer}});
    assert(serialize(parseRoster(scheduled))==scheduled && !matches(originalOfficer,{{"age","1"}},today));
    auto randomOfficer=originalOfficer;
    randomOfficer.id=nativeKey(randomOfficer.nativeId);
    randomOfficer.name=string(190,'X');
    randomOfficer.personality="性格";
    assert(!valid("rebel_leader",{{"id",randomOfficer.id}}));
    auto nativeSave=serialize({{randomOfficer.id,randomOfficer}});
    assert(serialize(parseRoster(nativeSave))==nativeSave);
    assert(parseRoster(string(marker)+"@12 RUS 11 0 0 0 41 - 50 42").empty());
    const auto data=serialize(roster);
    const string original="date=1836.3.1\r\nleader={ name=Vanilla }\r\n";
    const string rest="other=1\ncomment="+string(marker)+"preserve\n";
    string save=original+data+rest;
    auto loaded=parseRoster(save);
    assert(loaded.size()==2 && serialize(loaded)==data);
    assert(loaded.at("RUS_ONE").name==general.name && loaded.at("RUS_ONE").owner=="FRA");
    assert(loaded.at("SEA").dead && loaded.at("SEA").nativeId==12);
    stripRoster(save);
    assert(save==original+rest && parseRoster(save).empty() && serialize({}).empty());
    auto duplicate=general;
    duplicate.nativeId=42;
    auto sameNative=general;
    sameNative.id="OTHER";
    auto conflicts=data+serialize({{duplicate.id,duplicate},{sameNative.id,sameNative}});
    assert(serialize(parseRoster(conflicts))==data);
    const string good="OK RUS 77 0 650000 0 41 - 50 42";
    for(auto malformed:{"BAD RUS 0 0 650000 0 41 - 50 42",
                        "BAD RUS 1 16 650000 0 41 - 50 42",
                        "BAD RUS 1 0 650000 649999 41 - 50 42",
                        "BAD RUS 1 0 650000 0 6 41 - 50 42",
                        "BAD RUS 1 0 650000 0 0A - 50 42",
                        "BAD RUS 1 0 650000 0 4Z - 50 42",
                        "BAD RUS 1 0 650000 0 41 - 50",
                        "BAD RUS 1 0 650000 0 41 - 50 42 extra"}){
        auto mixed=string(marker)+malformed+"\n"+string(marker)+good;
        auto recovered=parseRoster(mixed);
        assert(recovered.size()==1 && recovered.at("OK").name=="A");
        stripRoster(mixed);
        assert(mixed.empty());
    }
    puts("OK historical leader persistence: round-trip, tombstones, conflicting IDs and malformed records");
}
