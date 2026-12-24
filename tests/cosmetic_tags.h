#pragma once
#include "../src/cosmetic_tags.h"
#include <cassert>
#include <cstdio>

inline void testCosmeticTags(){
    using namespace v2::cosmetic;
    Catalog defs;
    int warnings=0;
    auto report=[&](size_t,std::string_view,const char*) {++warnings;};
    parseDefinitions("\xef\xbb\xbf" R"(
        # Comments and quoted punctuation
        RUS_SOVIET = {
            name = "苏维埃联盟 #1"
            adjective = "苏联"
            flag = "special/new.tga"
            color = { 180 20 20 }
        }
        NEUTRAL = { COLOR = { 0 0 0 } }
        WHITE = { color = { 255 255 255 } }
        PARTIAL = { flag = FRA }
    )",defs,report);
    assert(!warnings && defs.size()==4);
    auto& rus=defs.at("RUS_SOVIET");
    assert(rus.name=="苏维埃联盟 #1" && rus.adjective=="苏联" &&
           rus.flag=="special/new.tga" && rus.color==0xb41414u);
    assert(defs.at("NEUTRAL").color==0u && defs.at("WHITE").color==0xffffffu);
    assert(!defs.at("PARTIAL").color && defs.at("PARTIAL").name.empty());
    parseDefinitions(R"(
        RUS_SOVIET = { color = { -1 2 3 } }
        BAD = { color = { 9 9 256 } }
        BAD = { color = { 9 9 0 0 } }
        BAD = { color = { 9 9 } }
        BAD = { flag = "" }
        BAD = { name = "  " }
        BAD = { flag = FRA flag = ITA }
        BAD = { bad = { nested = { name = oops } } }
        BAD = {}
        OK = { name = "Name only" }
    )",defs,report);
    assert(warnings==9 && !defs.contains("BAD") && rus.color==0xb41414u);
    parseDefinitions(R"(PARTIAL = { name = "Name only" })",defs,report);
    assert(warnings==10 && defs.at("PARTIAL").flag.empty() && defs.at("PARTIAL").name=="Name only");
    assert(!validId("") && !validId("My Tag") && !validId("X\nRUS=X") && !validId(std::string(97,'x')));
    puts("OK Cosmetic Tag definitions: UTF-8, RGB bounds, overrides and malformed blocks");

    Appearance native;
    Appearance onlyName=defs.at("PARTIAL");
    Appearance onlyAdjective;
    onlyAdjective.adjective="Federal";
    assert(labelChanged(native,rus) && labelChanged(rus,onlyName));
    assert(labelChanged(onlyName,native) && labelChanged(native,onlyAdjective));
    assert(!labelChanged(native,defs.at("WHITE")) && !labelChanged(rus,rus));
    unsigned char dirty[]={0,0,0,1,0};
    auto start=reinterpret_cast<uintptr_t>(dirty),end=start+sizeof(dirty);
    assert(!markCountryLabel(0,0,2) && !markCountryLabel(end,start,2));
    assert(!markCountryLabel(start,end,0) && !markCountryLabel(start,end,5));
    assert(markCountryLabel(start,end,2) && markCountryLabel(start,end,2));
    assert(!dirty[0] && !dirty[1] && dirty[2]==1 && dirty[3]==1 && !dirty[4]);
    puts("OK country map labels: name, adjective, drop, dirty range and neighbouring entries");

    Records records{
        {"RUS",{"RUS_SOVIET",{}, {}}},
        {"AUS",{"PARTIAL",{}, {}}},
        {"D02",{{},"Old Name","gfx/flags/old.tga"}}
    };
    SaveTransition loading;
    auto first=loading.reset();
    assert(loading.stage(first,records));
    loading.reset(); // click a historical bookmark
    assert(!loading.stage(first,records) && loading.take().empty());
    auto pending=loading.reset(),current=loading.reset();
    assert(!loading.stage(pending,records));
    assert(loading.stage(current,records) && loading.take().at("RUS").id=="RUS_SOVIET");
    assert(!loading.stage(current,records) && loading.take().empty());
    assert(loading.stage(loading.reset(),records));
    loading.reset(); // a subsequent read with no overrides
    assert(loading.take().empty());
    puts("OK scenario transitions: bookmark, stale read, reload, consume once and clean save");
    auto block=buildSaveBlock(records);
    assert(block.find("RUS=RUS_SOVIET")!=block.npos && block.find("苏维埃")==block.npos);
    std::string data="date=1836.1.1\r\n"+block+"other={\n\tRUS=BAD\n}\r\n";
    auto loaded=parseSaveBlock(data);
    assert(loaded.size()==3 && loaded.at("RUS").id=="RUS_SOVIET" && loaded.at("AUS").id=="PARTIAL");
    assert(loaded.at("D02").legacyName=="Old Name" && loaded.at("D02").legacyFlag=="gfx/flags/old.tga");
    assert(stripSaveBlock(data) && data=="date=1836.1.1\r\nother={\n\tRUS=BAD\n}\r\n");
    assert(parseSaveBlock(data).empty() && buildSaveBlock({}).empty());
    const std::string legacy="athena_v2extend_country_customization=\n{\nnames=\n{\nRUS=54657374\n}\nflags=\n{\nRUS=465241\n}\n}\n";
    auto old=parseSaveBlock(legacy);
    assert(old.size()==1 && old.at("RUS").legacyName=="Test" && old.at("RUS").legacyFlag=="FRA");
    auto broken=legacy.substr(0,legacy.size()-2),copy=broken;
    assert(parseSaveBlock(broken).empty() && !stripSaveBlock(broken) && broken==copy);
    assert(parseSaveBlock("athena_v2extend_country_customization=\n{ names={ RUS=7Q } }").empty());
    puts("OK Cosmetic Tag save IDs, legacy 0.15 records, clean saves and unrelated trailing data");
}
