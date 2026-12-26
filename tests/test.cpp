#include "../src/style.h"
#include "../src/markup.h"
#include "../src/watermark.h"
#include "../src/government_flags.h"
#include "map_labels.h"
#include "cosmetic_tags.h"
#include "leader_pool.h"
#include "historical_leaders.h"
#include "campaign.h"
#include "flow.h"
#include "../loader/config.h"
#include "sg_layout.h"
#include "sg_logic.h"
#include "sg_ai.h"
#include "sg_store.h"
#include <sstream>
#include <cassert>
#include <cstdio>
using namespace v2;
int main(){
    testCampaign();
    testFlow();
    testScriptedLayouts();
    testScriptedLogic();
    testScriptedAi();
    testScriptedStore();
    testMapLabels();
    testCosmeticTags();
    testLeaderPool();
    testHistoricalLeaders();
    {
        auto tags=flags::readTags("# ENG=\"countries/old.txt\"\nENG = \"countries/United Kingdom.txt\"\n"
                                 "RUS = \"countries\\Russia.txt\"\ndynamic_tags=yes\nD02=countries/D02.txt");
        assert(tags.size()==3 && tags.at("eng")=="countries/united kingdom.txt" &&
               tags.at("rus")=="countries/russia.txt" && tags.at("d02")=="countries/d02.txt");
        string text=R"(color = { 1 2 3 }
# government_flag = { government_type=x flag_file=bad }
party = { name = "government_flag = { }" }
government_flag={flag_file="My Flag.tga" # ignored }
                  government_type = "hms_government" }
GOVERNMENT_FLAG = { government_type=new_council flag_file=gfx/flags/eng_council.png }
government_flag = { government_type=broken }
graphical_culture = BritishGC
)";
        auto def=flags::readCountry(text);
        assert(def.rules.size()==2 && def.invalid==1);
        assert(def.rules[0].government=="hms_government" && def.rules[0].file=="My Flag.tga");
        assert(def.rules[1].government=="new_council" && def.rules[1].file=="gfx/flags/eng_council.png");
        auto clean=text;
        for(size_t i=0;i<clean.size();i+=11) def.cleaned.apply(clean.data()+i,i,(std::min)(size_t(11),clean.size()-i));
        assert(clean.find("My Flag")==string::npos && clean.find("broken")==string::npos);
        assert(clean.find("color = { 1 2 3 }")!=string::npos && clean.find("party = { name = \"government_flag = { }\" }")!=string::npos);
        assert(clean.find("BritishGC")==text.find("BritishGC") && clean.find("# government_flag")==text.find("# government_flag"));
        assert(flags::readCountry("party={ government_flag={government_type=x flag_file=a} }").cleaned.edits.empty());
        assert(flags::readCountry("government_flag = { flag_file=bad\nparty = { name=x }").cleaned.edits.empty());
        assert(flags::relativeAsset(L"RUS_test")==fs::path("gfx/flags/RUS_test.tga"));
        assert(flags::relativeAsset(L"gfx\\flags\\test.png")==fs::path("gfx/flags/test.png"));
        for(auto s:{L"../x.tga",L"..\\x.tga",L"/etc/x.png",L"c:/x.bmp",L"flag.tga:ads",L"x.txt",L""})
            assert(flags::relativeAsset(s).empty());
        puts("OK government flags: tags, named paths, block filtering, comments, invalid entries and asset bounds");
    }
    {
        std::istringstream ini("\xef\xbb\xbf[Athena]\nEnabled = YES\n[Plugins]\nBeta.dll=1\nAlpha.dll=true\n"
            "Old.dll=no\n../Escape.dll=yes\nSub\\Bar.dll=1\nC:\\mod.dll=yes\nBeta2.dll=1\nbeta2.DLL=yes\n"
            "Bad.dll=maybe\nNotDll.exe=1\nnul.dll=1\nd3d9.dll=yes\n[Other]\nIgnored.dll=1\n");
        auto cfg=athena::readConfig(ini);
        assert(cfg.enabled && cfg.plugins.size()==5);
        assert(cfg.plugins[0].name=="Beta.dll" && cfg.plugins[0].enabled && cfg.plugins[1].name=="Alpha.dll");
        assert(!cfg.plugins[2].enabled && !cfg.plugins[3].enabled && !cfg.plugins[4].enabled);
        std::istringstream disabled("[Plugins]\nFoo.dll=yes\n");
        assert(!athena::readConfig(disabled).enabled);
        std::istringstream duplicate("[Athena]\nEnabled=yes\nEnabled=yes\n");
        assert(!athena::readConfig(duplicate).enabled);
        puts("OK Athena allowlist, load order, duplicates, switches and local filenames");
    }
    auto decoder=[](string_view bytes){
        if(bytes=="\xcd\xa7") return std::wstring(L"艇");
        return std::wstring(bytes.begin(),bytes.end());
    };
    RichText rich(dialogText("\xcd\xa7\xa7" "EC(255,192,203)Light\xa7!.",decoder),0x123456);
    assert(rich.plain==L"艇Light." && rich.colors[0]==0x123456 && rich.colors[1]==0xffc0cb && rich.colors.back()==0x123456);
    assert(RichText(L"§R1§G2§Y3§!",0).plain==L"123");
    assert(color("\xa7" "EC(0, 255, 16)a").rgb==0x00ff10);
    assert(color("\xa7" "EC(0,0,0)").length==10);
    for(auto s:{"\xa7G","\xa7!","\xa7" "EC(500,0,0)","\xa7" "EC(-1,255,0)","\xa7" "EC(1,2,3","\xa7" "EC(,0,0)"} ) assert(!color(s).length);
    string data=R"(country_event={ id=23 title="a#{}" Superevent=yes SuperEventVidoe="movies/a b.mp4"
    SuperEventStyle = "Night"
    trigger={ OR={ id=1 } } option={ name="a" } option={ name="b" EventOptionvoice = "x.mp3" prestige=1 }
    # SuperEventpicture="a.tga"
    }
    province_event = { # SuperEvent = yes
    # superEventSTYLE = "War"
    id = 22 option = { name = A
    # EventOptionVoice = "hi.mp3"
    } SuperEventVideo="b.mp4" }
    country_event = { id=45 option={name="EventOptionvoice"} }
    )";
    auto src=parse(data);
    assert(src.events.size()==2 && src.events.at(23).options.size()==2);
    assert(src.events.at(23).style=="Night" && src.events.at(22).style=="War");
    assert(src.events.at(23).options[1]=="x.mp3" && src.events.at(23).picture=="a.tga");
    assert(src.events.at(23).video=="movies/a b.mp4" && src.events.at(22).video=="b.mp4");
    assert(src.events.at(22).options.front()=="hi.mp3" && src.events.at(22).super);
    auto copy=data;
    for(size_t i=0;i<data.size();++i) src.apply(&data[i],i,1);
    src.apply(copy.data(),0,copy.size());
    assert(data==copy && data.find("x.mp3")==data.npos && data.find("prestige=1")!=data.npos);
    assert(data.find("Night")==data.npos && data.find("# superEventSTYLE")!=data.npos);
    string gbk="\xa1\xec" "EC(1,2,3)";
    Source norm;
    norm.normalize(gbk);
    norm.apply(gbk.data(),0,gbk.size());
    assert(color(gbk).rgb==0x10203);
    puts("OK RGB, CP936, event scopes, aliases, option order and fragmented reads");
    {
        string data2=R"(country_event = {
    id = 991
    option = {
        name = "OK"
        Kill_leader_name = "Baldomero Espartero"
        # Kill_leader_name = "Van Halen"
    }
    # Kill_leader_name="Narvaez"
}
)";
        auto killSrc=parse(data2);
        assert(killSrc.killNames==3);
        auto rewritten=data2;
        killSrc.apply(rewritten.data(),0,rewritten.size());
        assert(rewritten.find("Kill_leader_name")==rewritten.npos);
        assert(rewritten.find("Baldomero")==rewritten.npos && rewritten.find("Van Halen")==rewritten.npos);
        assert(rewritten.find("Narvaez")==rewritten.npos);
        auto first=rewritten.find("kill_leader=");
        assert(first!=rewritten.npos && rewritten.find("kill_leader=",first+1)!=rewritten.npos);
        assert(rewritten.find("# Kill_leader_name")==rewritten.npos);
        puts("OK kill_leader_name parser rewrites");
    }
    {
        string ui=R"(guiTypes = {
    windowType = {
        name = "country_selection_panel"
        position = { x = 0 y = 0 }
        guiButtonType = {
            name = "nudge_button"
            buttonText = "Nudge"
        }
        windowType = {
            name = "mainmenu_panel"
            position = { x = -276 y = -202 }
        }
    }
}
)";
        string text="Athena is active. Developed by Yuri 0 (";
        text+="\xb8\xeb\xcd\xf5\xd3\xc8\xc0\xef\xc1\xe3";
        text+=").";
        auto patched=injectWatermark(ui,text);
        assert(!patched.empty());
        assert(patched.find("athena_watermark")!=patched.npos);
        assert(patched.find("nudge_button")!=patched.npos);
        assert(patched.find("Arial12")!=patched.npos);
        assert(patched.find("LOWER_RIGHT")!=patched.npos);
        assert(patched.find(text)!=patched.npos);
        assert(injectWatermark(patched,text).empty());
        assert(injectWatermark("windowType = { name = \"other\" }",text).empty());
        assert(injectWatermark("foo = { name = \"mainmenu_panel\" }",text).empty());
        assert(injectWatermark("# name = \"mainmenu_panel\"\nwindowType = { name = \"other\" }",text).empty());
        puts("OK hardcoded main-menu watermark injection");
    }
    {
        string ui =
            "country_event = {\n"
            "  id = 990099\n"
            "  is_triggered_only = yes\n"
            "  immediate = {\n"
            "    387 = {\n"
            "      sub_unit = {\n"
            "        type = infantry\n"
            "        value = current\n"
            "        unit_value = 2000\n"
            "        # unit_value = 3000\n"
            "      }\n"
            "    }\n"
            "  }\n"
            "}\n";
        auto patched = parse(ui);
        string out = ui;
        patched.apply(out.data(), 0, out.size());
        assert(out.size() == ui.size());
        assert(out.find("unit_value") == out.npos);
        assert(out.find("progress") != out.npos);
        assert(out.find("2000") != out.npos);
        assert(out.find("progress=3000") != out.npos);
        string untouched =
            "country_event = {\n"
            "  id = 1\n"
            "  immediate = { unit_value = 5 }\n"
            "}\n";
        auto noChange = parse(untouched);
        string same = untouched;
        noChange.apply(same.data(), 0, same.size());
        assert(same == untouched);
        string decision =
            "political_decisions = {\n"
            "  demo_decision = {\n"
            "    effect = {\n"
            "      387 = {\n"
            "        sub_unit = {\n"
            "          type = infantry\n"
            "          value = current\n"
            "          unit_value = 2500\n"
            "        }\n"
            "      }\n"
            "    }\n"
            "  }\n"
            "}\n";
        auto decisionEdits = parse(decision);
        string decisionOut = decision;
        decisionEdits.apply(decisionOut.data(), 0, decisionOut.size());
        assert(decisionOut.size() == decision.size());
        assert(decisionOut.find("unit_value") == decisionOut.npos);
        assert(decisionOut.find("progress") != decisionOut.npos);
        assert(decisionOut.find("2500") != decisionOut.npos);
        puts("OK sub_unit unit_value parser transport");
    }
    {
        string fx =
            "country_event = {\n"
            "  id = 990098\n"
            "  immediate = {\n"
            "    hidden_effect = {\n"
            "      set_country_flag = test_flag\n"
            "      custom_effect_tooltip = V2E_NAME2\n"
            "    }\n"
            "    custom_effect_tooltip = V2E_NAME1\n"
            "    custom_effect_tooltip = \"V2E_OPT1\"\n"
            "  }\n"
            "}\n";
        auto fxEdits = parse(fx);
        string fxOut = fx;
        fxEdits.apply(fxOut.data(), 0, fxOut.size());
        assert(fxOut.size() == fx.size());
        assert(fxOut.find("hidden_effect") == fxOut.npos);
        assert(fxOut.find("hidden_tooltip=") != fxOut.npos);
        assert(fxOut.find("custom_effect_tooltip") == fxOut.npos);
        assert(fxOut.find("clear_news_flag=\"@K:V2E_NAME1\"") != fxOut.npos);
        assert(fxOut.find("clear_news_flag=\"@K:V2E_OPT1\"") != fxOut.npos);
        assert(fxOut.find("clear_news_flag=\"@K:V2E_NAME2\"") != fxOut.npos);
        string tight = "country_event = { immediate = { hidden_effect={ set_country_flag = x } } }\n";
        auto tightEdits = parse(tight);
        string tightOut = tight;
        tightEdits.apply(tightOut.data(), 0, tightOut.size());
        assert(tightOut == tight);
        string ordinary = "country_event = { immediate = { clear_news_flag = test_flag } }\n";
        auto ordinaryEdits = parse(ordinary);
        string ordinaryOut = ordinary;
        ordinaryEdits.apply(ordinaryOut.data(), 0, ordinaryOut.size());
        assert(ordinaryOut == ordinary);
        puts("OK hidden_effect and custom_effect_tooltip parser rewrites");
    }
    std::istringstream sample("[Style.WAR]\nWidth=710\nCaptionAlign=left\nFrame=no\nButtonColumns=2\n"
                              "[SuperEvent]\nWidth=600\nFontSize=24\nAccent=#AA7711\n");
    auto war=theme::Ini(sample,"War").read();
    assert(war.width==710 && war.font==24 && war.accent==0xaa7711 && !war.frame && war.captionAlign==DT_LEFT);
    sample.clear();sample.seekg(0);
    auto def=theme::Ini(sample,"unknown").read();
    assert(def.width==600 && def.frame && def.columns==1);
    std::istringstream extreme("[SuperEvent]\nWidth=1\nMargin=60\nCaptionInset=120\nCaptionPosition=center\n"
        "MediaHeight=240\nCaptionPadding=64\nTitleHeight=100\nOverlayTitle=yes\nSpacing=48\n"
        "ButtonGap=32\nButtonColumns=3\nFontSize=36\nButtonHeight=-2\nAccent=xyzxyz");
    auto compact=theme::Ini(extreme,"").read();
    assert(compact.accent==0xc7ad77 && compact.width==480);
    for(auto s:{compact,war,def}) for(int n=1;n<=12;n++){
        auto ui=layout(s,n);
        auto check=[&](RECT r){
            assert(0<=r.left && r.left<r.right && r.right<=ui.width);
            assert(0<=r.top && r.top<r.bottom && r.bottom<=ui.height);
        };
        check(ui.title);check(ui.caption);check(ui.media);
        assert(ui.caption.bottom-ui.caption.top-2*ui.pad>=s.font);
        assert(int(ui.buttons.size())==n);
        for(int i=0;i<n;i++){
            auto a=ui.buttons[i];check(a);
            for(int j=0;j<i;j++){
                auto b=ui.buttons[j];assert(a.left>=b.right || a.top>=b.bottom);
            }
        }
    }
    puts("OK named styles, inheritance, invalid settings, layout bounds, button columns and hit regions");
}
