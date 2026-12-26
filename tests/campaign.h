#pragma once
#include "../src/campaign.h"
#include "../src/leader_save.h"
#include <cassert>
#include <cstdio>

inline void testCampaign(){
    using namespace v2::history;
    using namespace v2::campaign;
    v2::string error;
    auto accepts=[&](Op op,Fields fields){
        error.clear();
        bool result=v2::campaign::validate(op,fields,error);
        assert(result==error.empty());
        return result;
    };
    assert(accepts(Op::CreateArmy,{{"units.infantry","3"},{"units.artillery","2"},{"strength","1500"},{"province","capital"}}));
    assert(!accepts(Op::CreateArmy,{{"units.infantry","0"}}));
    assert(!accepts(Op::CreateArmy,{{"units.infantry","100"},{"units.artillery","1"}}));
    assert(!accepts(Op::CreateArmy,{{"leader","officer"}}));
    assert(accepts(Op::TransferArmy,{{"target","PRU"},{"leader_loyalty","socialist"},{"percentage","0.40"}}));
    assert(!accepts(Op::TransferArmy,{{"target","PRU"},{"percentage","40"}}));
    assert(!accepts(Op::TransferArmy,{{"target","REB"}}));
    assert(!accepts(Op::TransferArmy,{{"target","PRU"},{"leader_loyality","socialist"}}));
    assert(share({{"percentage","0.40"}},6)==2);
    assert(share({{"percentage","0.50"}},5)==3);
    assert(share({{"percentage","0"}},10)==0);
    assert(share({{"percentage","1.000"}},INT_MAX)==INT_MAX);
    for(auto op:{Op::MovePop,Op::ConvertType,Op::ConvertCulture,Op::ConvertReligion}){
        auto target=op==Op::MovePop?"612":"custom_type";
        assert(accepts(op,{{"target",target},{"amount","2345"},{"culture","french"}}));
        assert(accepts(op,{{"target",target},{"percentage","0.125"}}));
        assert(!accepts(op,{{"target",target},{"percentage","0.125"},{"amount","34"}}));
        assert(!accepts(op,{{"target",target},{"amount","-1"}}));
        assert(!accepts(op,{{"target",target}}));
    }
    assert(!accepts(Op::MovePop,{{"target","no_province"},{"amount","1"}}));
    assert(share({{"amount","400"}},23)==23 && share({{"amount","20"}},23)==20);
    assert(v2::campaign::field(Op::CreateArmy,"","location")=="province");
    assert(v2::campaign::field(Op::CreateArmy,"","infantry")=="units.infantry");
    assert(v2::campaign::field(Op::MovePop,"","to")=="target");
    assert(splitBalance(555,1,2)==277 && splitBalance(INT64_MAX,2000000,2000000)==INT64_MAX);
    Leader leader;
    int today=date("1836.1.1");
    assert(makeLeader(leader,{{"id","red"},{"name","Commander"},{"loyalty","socialist"}},"AUS",today,error));
    leader.nativeId=195;
    assert(matches(leader,{{"loyalty","socialist"}},today));
    auto set=action("set_leader_loyalty",false);
    assert(set && validate(*set,{{"id","red"},{"loyalty","republic"}},error));
    assert(change(leader,set->op,{{"loyalty","republic"}},today));
    assert(change(leader,Op::Defect,{{"target","PRU"}},today));
    auto restored=parseRoster(serialize({{"red",leader}})).at("red");
    assert(restored.defected && restored.loyalty=="republic" && restored.owner=="PRU");
    leader.loyalty.clear();
    assert(parseRoster(serialize({{"red",leader}})).at("red").loyalty.empty());
    v2::string script="move_pop = 619\n# move_pop={ }\n\"move_pop\"={}\nMOVE_POP =\n { amount=10 target=619 }";
    auto edits=v2::parse(script);
    assert(edits.edits.size()==1 && edits.edits[0].length==8);
    for(size_t i=0;i<script.size();++i) edits.apply(script.data()+i,i,1);
    assert(script.starts_with("move_pop = 619") && script.ends_with("v2e_move =\n { amount=10 target=619 }"));
    puts("OK army composition, loyalty, POP budgets and vanilla move_pop compatibility");
}
