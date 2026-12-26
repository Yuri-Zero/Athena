// The production catalog, runtime, input path and D3D9 overlay run unchanged.
// Only the game executable's country memory and native decision calls are faked.
std::vector<fs::path> scriptAssetRoots(){
    return {fs::absolute("../scripted-gui-demo/mod/AthenaScriptedGUI")};
}
namespace sg {
namespace fixture {
struct Country {
    alignas(8) BYTE storage[0x1000]{};
    Ptr ptr(){return Ptr(storage);}
    std::set<string> flags;
    int prestige=0;
    Country(const char* tag,unsigned index){
        std::memcpy(storage+0x1c,tag,3);
        at(ptr()+0x20)=index;
        treasury(2400);
    }
    void treasury(int pounds){at<int64_t>(ptr()+0xe78)=int64_t(pounds)*32768;}
};
Country* player=nullptr;
bool available=true;
std::vector<std::pair<bool,Node>> scripts;
}
Ptr playerCountry() noexcept{return fixture::player?fixture::player->ptr():0;}
bool decisionTab() noexcept{return false;}
Ptr countryByIndex(int) noexcept{return 0;}
int countryIndex(string_view) noexcept{return 0;}
bool installNative(){return true;}
int registerNative(bool effect,string_view code){
    fixture::scripts.emplace_back(effect,parseTree(code));
    return int(fixture::scripts.size()-1);
}
bool nativeReady(int id){
    return fixture::available && id>=0 && size_t(id)<fixture::scripts.size();
}
bool nativeCheck(int id,Ptr country){
    const auto& [effect,tree]=fixture::scripts.at(id);
    assert(!effect && country==playerCountry() && tree.children.size()==1);
    assert(tree.children.front().key=="has_country_flag");
    return fixture::player->flags.contains(tree.children.front().value);
}
bool nativeExecute(int id,Ptr country){
    const auto& [effect,tree]=fixture::scripts.at(id);
    assert(effect && country==playerCountry());
    for(auto& n:tree.children){
        if(n.key=="money") at<int64_t>(country+0xe78)+=std::stoll(n.value)*32768;
        else if(n.key=="prestige") fixture::player->prestige+=std::stoi(n.value);
        else if(n.key=="set_country_flag") fixture::player->flags.insert(n.value);
        else assert(false && "unexpected native effect");
    }
    return true;
}
}

using SaveSurface=HRESULT(WINAPI*)(LPCWSTR,int,IDirect3DSurface9*,const PALETTEENTRY*,const RECT*);
void testScriptedGUI(HWND hwnd,IDirect3DDevice9* dev,SaveSurface saveSurface,const std::function<void()>& draw){
    // Keep the user's actual pointer outside the hidden window so screenshots
    // and hover state do not depend on where the mouse happens to be.
    SetWindowPos(hwnd,nullptr,-8000,-8000,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    alignas(8) BYTE state[0x1000]{};
    Ptr current=Ptr(state);
    base=Ptr(&current)-(0x12588e8-0x400000);
    at<int>(current+0xb0c)=history::epoch+1836*365*24;
    sg::fixture::Country france("FRA",1),russia("RUS",2),other("GER",3);
    auto& rt=sg::runtime();
    auto top=[&]() -> const sg::Placement& {
        assert(rt.stack.size()==1);
        return rt.stack.back();
    };
    auto item=[&](string_view id,int index=-1) -> const sg::Widget* {
        for(auto& w:top().view.widgets) if(w.id==id && w.index==index) return &w;
        return nullptr;
    };
    auto send=[&](UINT msg,WPARAM wp,LPARAM lp=0){input(hwnd,msg,wp,lp,1,0);};
    auto key=[&](UINT vk){send(WM_KEYDOWN,vk);send(WM_KEYUP,vk);draw();};
    auto click=[&](int x,int y){
        auto r=top().client;
        auto pos=MAKELPARAM(r.left+x,r.top+y);
        send(WM_LBUTTONDOWN,MK_LBUTTON,pos);
        assert(rt.mouseHeld && GetCapture()==hwnd);
        send(WM_LBUTTONUP,0,pos);
        assert(!rt.mouseHeld && GetCapture()!=hwnd);
        draw();
    };
    auto snapshot=[&](const wchar_t* file){
        ComPtr<IDirect3DSurface9> back;
        assert(SUCCEEDED(dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)));
        assert(SUCCEEDED(saveSurface(file,3,back.Get(),nullptr,&top().screen)));
    };

    sg::fixture::player=&other;draw();
    assert(rt.live && rt.bindings.size()==4 && rt.windows.size()==5 && rt.sprites.size()==2);
    assert(rt.stack.empty() && !rt.input(hwnd,WM_KEYDOWN,VK_F7,0));
    sg::fixture::player=&france;draw();
    assert(top().id=="fra_tab" && !rt.input(hwnd,WM_LBUTTONDOWN,0,MAKELPARAM(500,400)));
    key(VK_F7);
    assert(top().id=="fra_council" && top().view.title.starts_with("法国") && rt.date=="1836.1.1");
    assert(item("empty_roster") && !item("submit")->enabled);
    click(656,427);
    assert(france.prestige==0 && rt.cash==2400);
    click(110,334);
    assert(!item("empty_roster") && item("infantry_text",0) && !item("staff_text",0));
    assert(!item("submit")->enabled);
    auto generation=rt.generation;
    key(VK_F5);
    assert(rt.generation==generation+1 && item("exercise_meter")->value==1);
    click(297,334);
    assert(item("staff_text",1) && item("submit")->enabled && item("combined_bonus"));
    assert(item("exercise_art",0)->frame==1 && item("exercise_art",1)->frame==2);
    assert(scripted::cache.imagePixels>=360*140+2*54*42);
    {
        // Reuse the two French rows without editing the mod. Each evaluation
        // must append exactly two entries and compute each row's own score once.
        auto code=sg::parseTree(R"(
            fra_council = {
                window_name = fra_council
                dynamic_lists = { project_grid = { array = copied entry_container = project_row } }
                triggers = {
                    project_grid_visible = {
                        all_of = { array = projects value = src add_to_temp_array = { copied = src } }
                    }
                    remove_project_visible = {
                        add_to_temp_variable = { score = v }
                        add_to_temp_variable = { score = i }
                    }
                    remove_project_right_click_enabled = { check_variable = { v = 1 } }
                    remove_project_ctrl_right_click_enabled = { check_variable = { v = 2 } }
                    remove_project_click_enabled = { check_variable = { i = 0 } }
                }
                properties = { exercise_meter = { value = copied^num } remove_project = { text = "[?score]" } }
                effects = {
                    remove_project_click = { set_variable = { plain = score } }
                    remove_project_right_click = { set_variable = { right_only = score } }
                    remove_project_ctrl_right_click = { set_variable = { chord = score } }
                }
            }
        )");
        auto probe=sg::parseBinding(code.children.front(),sg::registerNative);
        auto common=probe.triggers.extract("remove_project_click_enabled");
        auto& binding=rt.bindings.at("fra_council");
        auto& record=rt.records.at("FRA");
        auto original=record;
        std::swap(binding,probe);
        draw();
        assert(item("exercise_meter")->value==2 && !item("remove_project",2));
        assert(item("remove_project",0)->text=="1" && item("remove_project",1)->text=="3");
        auto secondary=[&](int row,bool ctrl){
            auto r=top().client;
            auto p=MAKELPARAM(r.left+704,r.top+138+60*row);
            auto modifiers=ctrl?MK_CONTROL:0;
            send(WM_RBUTTONDOWN,MK_RBUTTON|modifiers,p);
            send(WM_RBUTTONUP,modifiers,p);
            draw();
        };
        click(704,198);
        assert(record.vars.at("plain")==3);
        secondary(1,false);secondary(0,true);
        assert(!record.vars.contains("right_only") && !record.vars.contains("chord"));
        secondary(0,false);secondary(1,true);
        assert(record.vars.at("right_only")==1 && record.vars.at("chord")==3);
        assert(!record.vars.contains("score") && !record.arrays.contains("copied"));
        // A common _click_enabled condition overrides all per-action checks.
        binding.triggers.insert(std::move(common));
        draw();
        assert(item("remove_project",0)->enabled && !item("remove_project",1)->enabled);
        secondary(0,true);secondary(1,true);
        assert(record.vars.at("chord")==1 && item("exercise_meter")->value==2);
        record=std::move(original);
        std::swap(binding,probe);
        draw();
    }
    click(110,334);click(297,334);
    assert(item("scroll_hint") && item("project_grid")->scrollMax==1);
    snapshot(L"preview-fra.png");
    POINT wheel{top().client.left+500,top().client.top+130};
    ClientToScreen(hwnd,&wheel);
    send(WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),MAKELPARAM(wheel.x,wheel.y));
    draw();
    assert(item("project_grid")->scroll==1 && !item("remove_project",0) && item("remove_project",3));
    click(704,258);
    assert((rt.records.at("FRA").arrays.at("projects")==std::vector<int>{1,2,1}));
    assert(!item("scroll_hint") && item("project_grid")->scroll==0);
    click(297,334);click(110,334);click(297,334);
    assert(!item("add_staff")->enabled && item("full_bonus") && item("exercise_meter")->value==6);
    click(297,334);
    assert(rt.records.at("FRA").arrays.at("projects").size()==6);
    france.treasury(999);draw();
    assert(!item("submit")->enabled);
    france.treasury(2400);sg::fixture::available=false;draw();
    assert(!item("submit")->enabled);
    sg::fixture::available=true;france.flags.insert("athena_fra_manoeuvres");draw();
    assert(!item("submit")->enabled);
    france.flags.clear();draw();
    assert(item("submit")->enabled);
    click(656,427);click(656,427);
    assert(item("approved") && !item("budget") && !item("submit")->enabled);
    assert(france.flags.contains("athena_fra_manoeuvres") && rt.cash==1400 && france.prestige==4);
    key(VK_ESCAPE);
    assert(top().id=="fra_tab");

    // Switching countries between key input and the next frame must drop
    // the queued French action, not apply it to either country.
    send(WM_KEYDOWN,VK_F7);send(WM_KEYUP,VK_F7);
    assert(!rt.pending.empty());
    sg::fixture::player=&russia;draw();
    assert(top().id=="rus_tab" && rt.pending.empty() && !rt.records.at("FRA").vars.at("fra_open"));
    key(VK_F7);
    assert(top().id=="rus_council" && item("near_mark") && !item("station_middle"));
    assert(!rt.records.at("RUS").arrays.contains("projects") && item("route")->value==1);
    click(390,275);
    assert(item("middle_mark") && item("station_middle") && !item("station_far"));
    assert(item("route")->value==2 && item("budget")->text.find("1000")!=string::npos);
    snapshot(L"preview-rus.png");
    click(641,275);
    assert(item("far_mark") && item("route")->value==3 && item("station_far"));
    click(656,427);click(139,275);
    assert(item("approved") && item("route")->value==3 && rt.cash==600 && russia.prestige==4);
    assert(russia.flags.contains("athena_rus_survey"));
    click(760,20);
    assert(top().id=="rus_tab");
    auto saved=sg::save();
    sg::restore({});
    assert(sg::save().empty());
    sg::restore(sg::readRecords(saved));
    sg::fixture::player=&france;draw();
    assert(top().id=="fra_tab");
    click(98,23);
    assert(top().id=="fra_council" && item("approved") && item("exercise_meter")->value==6);
    click(475,427);
    assert(top().id=="fra_tab");
    sg::fixture::player=nullptr;draw();
    assert(!rt.live && rt.stack.empty() && scripted::cache.tiles.empty() && !scripted::cache.imagePixels);
    sg::restore({});
    base=0;
    SetWindowPos(hwnd,nullptr,0,0,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
    puts("PASS Scripted GUI: F7, row clicks, scrolling, guards, country scope, save/restore and D3D9 previews.");
}
