#pragma once
#include "../src/leader_pool.h"
#include <cassert>
#include <cstdio>

inline void testLeaderPool(){
    using namespace v2;
    string text=R"(
personality = {
    no_personality = {}
    ordinary = { attack = 1 # special = yes
                 random = yes nested = { special = yes } }
    champion = { SPECIAL = yes attack = 4 }
    veteran = { special = no defence = 2 }
}
background = {
    no_background = {}
    veteran = { random =
        NO morale = 0.2 }
    champion = { special = "yes" }
}
other = { champion = { special = yes } }
)";
    Source edits;
    auto parsed=leader_pool::parseRules(text,edits);
    assert(!parsed.invalid && edits.edits.size()==5);
    assert(parsed.restricted[0]==leader_pool::Names{"champion"});
    assert((parsed.restricted[1]==leader_pool::Names{"champion","veteran"}));
    string clean=text;
    for(size_t i=0;i<text.size();i+=3)
        edits.apply(clean.data()+i,i,std::min<size_t>(3,clean.size()-i));
    assert(std::count(text.begin(),text.end(),'\n')==std::count(clean.begin(),clean.end(),'\n'));
    assert(clean.find("attack = 4")!=string::npos && clean.find("morale = 0.2")!=string::npos);
    assert(clean.find("nested = { special = yes }")!=string::npos);
    assert(clean.find("other = { champion = { special = yes } }")!=string::npos);
    assert(clean.find("SPECIAL")==string::npos && clean.find("random")==string::npos);

    constexpr uintptr_t personalities[]={1,2,3,4},backgrounds[]={5,3,4};
    auto name=[](uintptr_t i)->string_view{
        const char* names[]={"","no_personality","ordinary","champion","veteran","no_background"};
        return names[i];
    };
    std::vector<uintptr_t> pool;
    leader_pool::candidates(personalities,parsed.restricted[0],pool,name);
    assert((pool==std::vector<uintptr_t>{1,2,4}) && personalities[2]==3);
    leader_pool::candidates(backgrounds,parsed.restricted[1],pool,name);
    assert(pool.size()==1 && pool[0]==5);
    leader_pool::candidates({},parsed.restricted[1],pool,name);
    assert(pool.empty());
    Source invalid;
    auto reserved=leader_pool::parseRules(
        "personality={ no_personality={special=yes} ordinary={random=oops} }",invalid);
    assert(reserved.restricted[0].empty() && reserved.invalid==2 && invalid.edits.size()==2);
    std::puts("OK special leader traits: both pools, default fallback, explicit keys and fragmented reads");

    string baseText="\xef\xbb\xbf# stock }\r\npersonality={ no_personality={} normal={attack=1} }\r\n"
                "background={ no_background={} navy={speed=0.1} }\r\n# after both groups\r\n";
    string error="previous error";
    auto append=leader_pool::appendDefinitions;
    assert(append(baseText,"\xef\xbb\xbf# ignore { braces }\n"
        "background={ school={random=no morale=0.2} }\n"
        "personality={ # } stay in this group\n"
        "  commander = { attack = 2 special = yes }\n"
        "  guard = { defence = 1 }\n}",error));
    assert(error.empty() && baseText.starts_with("\xef\xbb\xbf# stock }\r\n"));
    assert(baseText.find("\xef\xbb\xbf",1)==string::npos && baseText.ends_with("# after both groups\r\n"));
    auto normal=baseText.find("normal={attack=1}");
    auto commander=baseText.find("commander = { attack = 2 special = yes }");
    auto guard=baseText.find("guard = { defence = 1 }");
    auto navy=baseText.find("navy={speed=0.1}");
    auto school=baseText.find("school={random=no morale=0.2}");
    assert(normal<commander && commander<guard && guard<navy && navy<school && school!=baseText.npos);
    assert(append(baseText,"personality={reinforcement={}}",error));
    assert(baseText.find("reinforcement={}")<baseText.find("background="));
    Source combined;
    auto exclusions=leader_pool::parseRules(baseText,combined);
    assert(exclusions.restricted[0].contains("commander") && exclusions.restricted[1].contains("school"));
    assert(combined.edits.size()==2 && !exclusions.invalid);
    for(string_view bad:{"", "# no traits", "personality={}", "unknown={t={}}",
            "personality={normal={}}", "background={Commander={}}",
            "background={school={}}", "personality={t={} t={}}",
            "personality={x={}} background={x={}}", "personality={ok={}} background={navy={}}",
            "personality={x={}} personality={y={}}", "background={x=scalar}",
            "background={x={attack=}}", "background={x={attack=2}",
            "background={x={attack={bad=1}}}", "personality={x={special=foo}}",
            "background={x={}} }", "personality={x={}} country_event={id=23}"}){
        auto before=baseText;
        assert(!append(baseText,bad,error) && !error.empty() && baseText==before);
    }
    string only="background={no_background={}}";
    assert(!append(only,"personality={x={}}",error));
    assert(append(only,"background={x={defence=-1}}",error) && error.empty());
    assert(only.find("no_background={}")<only.find("x={defence=-1}"));
    std::puts("OK additive leader traits: byte order, grouped insertion, exclusions and atomic validation");
}
