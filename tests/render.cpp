// Off-screen exercise of the real D3D9 painter. This test does not launch the game.
#include "../src/sg_native.h"
#include "../src/sg_player.h"
#include "../src/sg_store.h"
#include "../src/sg_runtime.h"
#include "../src/historical_leaders.h"
#include "../src/overlay.cpp"
#include <cassert>
#include <sstream>
#include <iostream>

namespace v2 {
void log(const char* fmt,...){
    va_list v;
    va_start(v,fmt);vprintf(fmt,v);va_end(v);
    puts("");
}
wstring wide(string_view s){
    if(s.empty()) return {};
    wstring out(s.size(),L'\0');
    out.resize(MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),out.data(),(int)out.size()));
    return out;
}
fs::path asset(const Config& cfg,string_view path){
    if(path.empty()) return {};
    auto item=cfg.folder/wide(path);
    if(!fs::exists(item)) item=root/wide(path);
    assert(fs::is_regular_file(item));
    return item;
}
#include "sg_render.inl"
int run(bool scriptedOnly){
    root=fs::absolute("qa");
    auto dx=LoadLibraryW(L"d3dx9_41.dll");
    auto save=(SaveSurface)GetProcAddress(dx,"D3DXSaveSurfaceToFileW");
    assert(save);
    HWND hwnd=CreateWindowW(L"STATIC",L"V2Extend test",WS_POPUP,0,0,1280,800,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(hwnd);
    ComPtr<IDirect3D9> api;
    api.Attach(Direct3DCreate9(D3D_SDK_VERSION));
    D3DPRESENT_PARAMETERS pp{};
    pp.BackBufferWidth=1280;pp.BackBufferHeight=800;
    pp.BackBufferFormat=D3DFMT_X8R8G8B8;pp.SwapEffect=D3DSWAPEFFECT_DISCARD;
    pp.Windowed=TRUE;pp.hDeviceWindow=hwnd;
    ComPtr<IDirect3DDevice9> dev;
    assert(SUCCEEDED(api->CreateDevice(0,D3DDEVTYPE_HAL,hwnd,D3DCREATE_SOFTWARE_VERTEXPROCESSING|D3DCREATE_FPU_PRESERVE,&pp,&dev)));
    auto draw=[&]{
        assert(SUCCEEDED(dev->BeginScene()));
        dev->Clear(0,nullptr,D3DCLEAR_TARGET,0xff253641,1,0);
        finishFrame(dev.Get());
        assert(SUCCEEDED(dev->EndScene()));
    };
    draw();
    assert(ready);
    testScriptedGUI(hwnd,dev.Get(),save,draw);
    if(scriptedOnly){DestroyWindow(hwnd);return 0;}
    fs::path mod=fs::absolute("../dist/mod/V2ExtendDemo");
    std::ifstream events(mod/"events/v2extend.txt");
    std::ostringstream source;
    source<<events.rdbuf();
    auto data=parse(source.str());
    assert(data.events.size()==3);
    for(int id:{998872,998873}){
        Dialog d;
        d.owner=id;d.id=id;d.cfg={data.events.at(id),mod};
        d.cfg.voice.clear();
        if(id==998872){
            d.title=L"穿越北海";d.desc=L"“海面上的灯火已经远了。\n现在，罗盘上的指针正向北偏转。”\n——飞艇航行日志";
            d.options={L"继续向北。",L"立即返航。"};
        }else{
            d.title=L"午夜的§EC(255,192,203)极光§!";d.desc=L"“整个天空都亮了。没有人愿意回到舱里。”\n——值夜的报务员";
            d.options={L"把这一刻记进航海日志。"};
        }
        assert(show(d));
        draw();
        assert(drawn && maxScroll==0);
        if(id==998872) assert(ui.buttons.size()==2 && ui.buttons[0].top==ui.buttons[1].top && ui.caption.top==ui.media.bottom);
        else assert(style.overlayTitle && ui.buttons.size()==1);
        input(hwnd,WM_KEYDOWN,VK_F5,0,1,0);
        assert(reload);
        draw();
        assert(!reload && drawn);
        if(id==998873){Sleep(1100);draw();}
        ComPtr<IDirect3DSurface9> back;
        assert(SUCCEEDED(dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)));
        auto name=wide(d.cfg.style)+L".png";
        assert(SUCCEEDED(save(name.c_str(),3,back.Get(),nullptr,&box)));
        for(unsigned i=0;i<ui.buttons.size();i++){
            auto r=ui.buttons[i];
            POINT p={box.left+(r.left+r.right)/2,box.top+(r.top+r.bottom)/2};
            assert(hit(p)==(int)i);
        }
        assert(hit({box.left-1,box.top})==-1);
        close(d.owner);
        assert(!active && queue.empty());
    }
    // Change a live INI, change the button grid and read a custom PNG through D3DX.
    auto themeRoot=fs::absolute("style-test");
    fs::create_directories(themeRoot/"interface");
    auto ini=themeRoot/"interface"/"v2super.ini";
    std::ofstream(ini)<<"[SuperEvent]\nWidth=740\n";
    Dialog d;
    d.owner=123;d.id=123;d.title=L"Theme";d.desc=L"§EC(1,2,3)Caption§!\nMore";d.options={L"§RA§!",L"B"};
    d.cfg.folder=themeRoot;d.cfg.style="Live";
    assert(show(d));draw();
    assert(drawn && ui.width==740 && ui.buttons[1].top>ui.buttons[0].top);
    fs::copy_file("Aurora.png",themeRoot/"button.png",fs::copy_options::overwrite_existing);
    std::ofstream(ini)<<"[SuperEvent]\nWidth=740\n[Style.Live]\nWidth=1400\nButtonColumns=2\nButtonImage=button.png\n";
    input(hwnd,WM_KEYDOWN,VK_F5,0,1,0);
    draw();
    assert(drawn && ui.width==1400 && ui.buttons[1].top==ui.buttons[0].top && !buttonImage.pixels.empty());
    for(int i=0;i<2;i++){
        auto r=ui.buttons[i];
        POINT p={box.left+(r.left+r.right)*(box.right-box.left)/(2*ui.width),
                 box.top+(r.top+r.bottom)*(box.bottom-box.top)/(2*ui.height)};
        assert(hit(p)==i);
    }
    close(d.owner);
    DestroyWindow(hwnd);
    puts("PASS: panel snapshots, media, F5 layout reload and button coordinates.");
    return 0;
}
}
int main(int argc,char** argv){return v2::run(argc>1 && std::string_view(argv[1])=="--scripted");}
