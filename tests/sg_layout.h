#pragma once
#include "../src/sg_layout.h"
#include "../src/sg_tree.h"
#include <cassert>
#include <cstdio>

inline void testScriptedLayouts(){
    using namespace v2::sg;
    using v2::string;
    using v2::string_view;
    Sprites sprites;
    parseSprites(parseTree(R"(
        spriteTypes = {
            spriteType = {
                name = GFX_Recruits
                textureFile = "gfx\interface\军队\recruits.dds"
                noOfFrames = 3
            }
            SpriteType = { name = relief texturefile = "gfx/paper.TGA" }
        }
    )"),sprites);
    assert(sprites.size()==2 && sprites.at("GFX_Recruits").frames==3);
    assert(sprites.at("GFX_Recruits").path=="gfx/interface/军队/recruits.dds");
    assert(sprites.at("relief").frames==1);

    Windows windows;
    parseLayouts(parseTree(R"(
        guiTypes = {
            containerWindowType = {
                name = ArmyRoster
                title = "部队 #1" font = "Microsoft YaHei" orientation = UPPER_LEFT
                position = { x = 25 y = -15 } size = { width = 400 height = 300 }
                modal = yes dim = 180 moveable = no closable = yes shortcut = f7
                background = { name = Background quadTextureSprite = relief color = { 12 34 56 } }
                accent = "#AABBCC" bordercolor = 012345
                buttonType = {
                    name = Increase buttonText = "增员" buttonFont = "hoi_16mbs"
                    position = { x = 20 y = 50 } shortcut = a
                    quadTextureSprite = GFX_roster_button_261x34
                }
                containerWindowType = {
                    name = Table position = { x = 0 y = 100 }
                    size = { width = 400 height = 200 }
                    verticalScrollbar = "scrollbar" scroll_wheel_factor = 40 smooth_scrolling = yes
                    background = { name = Background quadTextureSprite = GFX_transparent }
                    gridBoxType = {
                        name = Companies position = { x = 50 y = 0 }
                        size = { width = 100%% height = 100%% }
                        slotsize = { width = 400 height = 50 }
                        format = UPPER_LEFT max_slots_horizontal = 1
                    }
                    containerWindowType = {
                        position = { x = -5 y = 3 } size = { width = 50% height = 100%%-10 }
                        iconType = {
                            name = Strength orientation = lower_right
                            spriteType = GFX_Recruits frame = 2 position = { x = -1 y = -2 }
                            size = { 48 48 } scale = 0.5 tooltip = "图标" clickable = yes
                        }
                    }
                }
            }
            containerWindowType = {
                name = CompanyLine size = { width = 400 height = 50 } transparent = yes
                buttonType = { name = select position = { x = 4 y = 0 } buttonText = "[?i] / [?v]" }
                instantTextBoxType = {
                    name = title text = label font = hoi_18 format = centre
                    position = { x = 150 y = 0 } maxWidth = 150 maxHeight = 30
                }
                textboxType = { name = description text = "部队" width = 80 height = 50 x = 320 }
            }
        }
    )"),windows,sprites);
    const auto& w=windows.at("ArmyRoster");
    assert(windows.size()==2 && w.widgets.size()==5 && w.title=="部队 #1");
    assert(w.x==25 && w.y==-15 && w.anchor=="top_left" && w.width==400 && w.height==300);
    assert(w.hotkey=="F7" && w.modal && w.dim==180 && w.closable && !w.draggable);
    assert(w.image=="relief" && w.background==0x0c2238 && w.accent==0xaabbcc && w.border==0x012345);
    const auto& button=w.widgets[0];
    assert(button.id=="Increase" && button.kind==Kind::Button && button.hotkey=="A" && button.clickable);
    assert(button.width==261 && button.height==34 && button.bold && button.text=="增员");
    assert(w.widgets[1].kind==Kind::Panel && w.widgets[1].parent==-1);
    const auto& grid=w.widgets[2];
    assert(grid.kind==Kind::Grid && grid.parent==1 && grid.x==50 && grid.y==100);
    assert(grid.width==400 && grid.height==200 && grid.slotWidth==400 && grid.slotHeight==50);
    assert(grid.columns==1 && grid.rows==0);
    const auto& nested=w.widgets[3];
    assert(nested.parent==1 && nested.width==200 && nested.height==190 && nested.x==-5 && nested.y==103);
    const auto& icon=w.widgets[4];
    assert(icon.parent==3 && icon.width==24 && icon.height==24 && icon.x==170 && icon.y==267);
    assert(icon.image=="GFX_Recruits" && icon.frame==2 && icon.tooltip=="图标" && icon.clickable);
    const auto& row=windows.at("CompanyLine");
    assert(row.transparent && row.widgets[0].text=="[?i] / [?v]");
    assert(row.widgets[1].width==150 && row.widgets[1].size==18 && row.widgets[1].align=="center");
    assert(row.widgets[2].wrap && row.widgets[2].x==320);

    parseLayouts(parseTree(R"(
        guiTypes = {
            containerWindowType = {
                name = Secondary Orientation = Centre size = { width = 50% height = 25%% }
                hotkey = F12 background_color = 101820
                gridBoxType = { name = extra slotsize = { 50 30 } max_slots = { x = 5 y = 4 } }
                iconType = { name = unit texturefile = "gfx\map\unit.png" origo = center
                             size = 24 position = { 50% 50% } }
                progressBarType = { name = morale variable = power min = -50 max = 80 value = 12 }
            }
        }
    )"),windows,sprites);
    const auto& other=windows.at("Secondary");
    assert(other.anchor=="center" && other.width==640 && other.height==180);
    assert(other.widgets[0].columns==5 && other.widgets[0].rows==4);
    assert(other.widgets[1].image=="gfx/map/unit.png" && other.widgets[1].x==308 && other.widgets[1].y==78);
    assert(other.widgets[2].bind=="power" && other.widgets[2].min==-50 && other.widgets[2].value==12);

    auto reject=[&](string_view bad,bool gfx=false){
        bool threw=false;
        try{
            auto tree=parseTree(bad);
            if(gfx) parseSprites(tree,sprites);
            else parseLayouts(tree,windows,sprites);
        }catch(const std::runtime_error& e){
            threw=true;
            assert(string_view(e.what()).find("line ")!=string_view::npos);
        }
        assert(threw && windows.size()==3 && windows.at("ArmyRoster").widgets.size()==5);
        assert(sprites.size()==2 && sprites.at("GFX_Recruits").frames==3);
    };
    reject("guiTypes={containerWindowType={name=ArmyRoster} containerWindowType={name=ArmyRoster}}");
    reject("guiTypes={containerWindowType={name=Partial} containerWindowType={name=Bad width=0}}");
    reject("guiTypes={containerWindowType={name={abc}}}");
    reject("guiTypes={containerWindowType={name=\"bad id\"}}");
    reject("guiTypes={containerWindowType={name=a} unexpectedType={}}");
    reject("spriteTypes={spriteType={name=GFX_Recruits texturefile=old.png} spriteType={name=x}}",true);
    reject("spriteTypes={spriteType={name=t texturefile=x.dds noOfFrames=0}}",true);
    reject("spriteTypes={spriteType={name=t texturefile=x.dds} spriteType={name=t texturefile=y.dds}}",true);
    for(auto path:{"gfx/../bad.bmp","gfx\\..\\bad.png","c:/picture.dds","\\\\share\\x.tga",
                   "gfx/aux.png","/root.jpg","gfx//card.jpeg","gfx/foo.exe","foo.png:ads"})
        reject("spriteTypes={spriteType={name=x texturefile=\""+string(path)+"\"}}",true);
    for(auto field:{"name=two","width>200","hotkey=F5","shortcut=F13","hotkey=AA","modal=maybe","color=ABC",
                    "background={1 2 256}","orientation=somewhere","buttonType=1","x=1 position={x=2}",
                    "size={width=5000}","width=0","height=999999999999999999","width=50%%%",
                    "size={width=abc%}","size={1 2 3}","size={width=90 width=80}","size={height=0%}",
                    "iconType={texturefile=../outside.png}","iconType={frame=0}","iconType={scale=nan}",
                    "buttonType={name=btn} containerWindowType={iconType={name=btn}}","unknownType={}",
                    "gridBoxType={name=test slotsize={width=0}}","gridBoxType={name=test max_slots_horizontal=0}",
                    "progressBarType={min=3 max=3}"})
        reject("guiTypes={containerWindowType={name=New "+string(field)+"}}");
    std::puts("OK scripted GUI layouts: nested windows, sprites, dynamic grids, anchors and validation");
}
