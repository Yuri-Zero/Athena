#pragma once
#include "../src/sg_store.h"
#include <cassert>
#include <cstdio>

inline void testScriptedStore(){
    using namespace v2::sg;
    using v2::string;
    Records source;
    auto& rus=source["RUS"];
    rus.vars={{"reports",0},{"high",valueLimit},{"low",-valueLimit}};
    rus.arrays={{"reports",{}},{"units.v1",{0,1,-9,1,-valueLimit,valueLimit}}};
    auto longest=string(96,'a');
    source["D02"].arrays[longest]=std::vector<int>(arrayLimit,-valueLimit);
    source["FRA"].vars["reports"]=2;
    auto encoded=serialize(source);
    assert(encoded.find("# athena_sgui_v1 RUS var reports 0\r\n")!=string::npos);
    assert(encoded.find("# athena_sgui_v1 RUS array reports 0\r\n")!=string::npos);
    auto restored=readRecords(encoded);
    assert(restored.size()==source.size());
    for(auto& [tag,data]:source){
        assert(restored.at(tag).vars==data.vars);
        assert(restored.at(tag).arrays==data.arrays);
    }
    assert(serialize(restored)==encoded);
    auto only=encoded;
    stripRecords(only);
    assert(only.empty() && readRecords(only).empty() && serialize({}).empty());

    const string prefix="# athena_sgui_v1 ";
    string untouched="date=1836.1.1\r\n# athena_leader_v2 RUS values\n"
        "# athena_sgui_v2 RUS var reports 3\n# athena_sgui_v1x RUS var reports 3\n"
        "\t# athena_sgui_v1 RUS var reports 3\nfield = 42 # athena_sgui_v1 RUS var reports 1\n"
        "message=\"line one\n# athena_sgui_v1 RUS var reports 6\nline three\"\r\n"
        "# Comment containing a quote \"\n";
    for(auto wrong:{"", "AB var n 1", "rus var n 1", "RUS load n 1", "RUS var ! 1",
                    "RUS var n", "RUS var n 1 2", "RUS  var n 1", "RUS var n  2", "RUS var n 2 ",
                    "RUS var n 2.5", "RUS var n +2", "RUS var n -0", "RUS var n 00", "RUS var n 3\t",
                    "RUS var n 1000000001", "RUS var n -1000000001", "RUS var n 99999999999",
                    "RUS array a", "RUS array a -1", "RUS array a 0 1", "RUS array a 4097",
                    "RUS array a 2 1", "RUS array a 1 1 2", "RUS array a 1 2000000000",
                    "RUS array a 2 1 ?", "RUS array a 2 1 2 # note", "RUS array a 1 1x"})
        untouched+=prefix+wrong+"\r\n";
    untouched+=prefix+"RUS var "+longest+"a 2\n";
    untouched+=prefix+"RUS array data 4097"+string(50000,'0')+"\r\n";
    untouched+=prefix+"RUS var reports 0"+'\0'+"stuff\n";
    assert(readRecords(untouched).empty());
    auto copy=untouched;
    stripRecords(copy);
    assert(copy==untouched);

    // Duplicate records replace only after a complete validated line.
    string badArray=prefix+"RUS array units 3 1 x 3\r";
    string mixed=untouched+prefix+"RUS array units 2 -1 0\n"+badArray+
        "treasury = 3\r\n"+prefix+"RUS var score 5\r"+prefix+"RUS var score 0\n"+
        "leader = {}\n"+prefix+"FRA array units 0";
    auto loaded=readRecords(mixed);
    assert(loaded.size()==2 && loaded.at("RUS").vars.at("score")==0);
    assert(loaded.at("RUS").arrays.at("units")==std::vector<int>({-1,0}));
    assert(loaded.at("FRA").arrays.at("units").empty());
    stripRecords(mixed);
    assert(mixed==untouched+badArray+"treasury = 3\r\nleader = {}\n");
    copy=mixed;
    stripRecords(copy);
    assert(copy==mixed);

    Records invalid;
    invalid["Bad"].vars["inject"]=1;
    invalid["D02"].vars["bad\nkey"]=2;
    invalid["D02"].vars["huge"]=valueLimit+1;
    invalid["D02"].arrays["bad key"]={};
    invalid["D02"].arrays["overflow"]={1,-valueLimit-1,2};
    invalid["D02"].arrays["tooLong"]=std::vector<int>(arrayLimit+1,1);
    assert(serialize(invalid).empty());
    std::puts("OK scripted GUI persistence: zero, empty arrays, limits and byte-preserving removal");
}
