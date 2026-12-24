// Run from build/ with a local 3.04 copy in qa/. No game window or save is used.
#include "../src/government_flags.cpp"
#include <cassert>
#include <cstdio>
#include <cstdarg>

namespace v2 {
void log(const char* fmt,...){
    va_list ap;
    va_start(ap,fmt);
    vprintf(fmt,ap);
    va_end(ap);
    puts("");
}
wstring wide(string_view s){return {s.begin(),s.end()};}
struct TestCountry {
    Ptr words[16]{};
    TestCountry(const char* tag,unsigned id){
        memcpy(words+7,tag,3);
        words[8]=id;
    }
};
struct TestGov {
    Ptr words[32]{};
    TestGov(const char* key,unsigned id){
        assert(strlen(key)<16);
        memcpy(words+9,key,strlen(key));
        words[13]=(Ptr)strlen(key); words[14]=15;
        words[16]=id;
    }
};
struct TestMap {
    Ptr words[17]{},grid[4]{};
    float uv[8]={0,0,.25f,0,.5f,0,.75f,0};
    ComPtr<IDirect3DTexture9> texture;
    void init(IDirect3DDevice9* device){
        assert(SUCCEEDED(device->CreateTexture(512,64,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&texture,nullptr)));
        words[0]=(Ptr)texture.Get();
        words[5]=(Ptr)grid;words[6]=(Ptr)(grid+4);
        grid[0]=(Ptr)uv;grid[1]=(Ptr)(uv+8);
        words[13]=1; words[14]=4;
        D3DLOCKED_RECT r{};
        assert(SUCCEEDED(texture->LockRect(0,&r,nullptr,0)));
        memset(r.pBits,0,r.Pitch*64);
        texture->UnlockRect(0);
    }
    unsigned sample(unsigned country){
        D3DLOCKED_RECT r{};
        assert(SUCCEEDED(texture->LockRect(0,&r,nullptr,D3DLOCK_READONLY)));
        auto result=((unsigned*)((char*)r.pBits+r.Pitch*32))[128*(country-1)+64];
        texture->UnlockRect(0);
        return result;
    }
};
int run(){
    root=fs::absolute("qa");
    assert(fs::is_regular_file(root/"gfx/flags/JAP.tga") && fs::is_regular_file(root/"gfx/flags/FRA.tga"));
    auto dx=LoadLibraryW(L"d3dx9_41.dll");
    assert(dx);
    auto hwnd=CreateWindowW(L"STATIC",L"Athena flag test",WS_POPUP,0,0,32,32,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(hwnd);
    ComPtr<IDirect3D9> api;
    api.Attach(Direct3DCreate9(D3D_SDK_VERSION));
    D3DPRESENT_PARAMETERS pp{};
    pp.BackBufferWidth=32;pp.BackBufferHeight=32;pp.Windowed=TRUE;
    pp.SwapEffect=D3DSWAPEFFECT_DISCARD;pp.hDeviceWindow=hwnd;
    ComPtr<IDirect3DDevice9> dev;
    assert(api && SUCCEEDED(api->CreateDevice(0,D3DDEVTYPE_HAL,hwnd,
        D3DCREATE_SOFTWARE_VERTEXPROCESSING|D3DCREATE_FPU_PRESERVE,&pp,&dev)));
    TestCountry rus("RUS",1),eng("ENG",2),fra("FRA",3);
    TestGov neutral("nogovernment",0),mon("monarchy",1),custom("new_gov",2),missing("missing",3);
    Ptr countries[]={0,(Ptr)&rus,(Ptr)&eng,(Ptr)&fra}, world[]={4,(Ptr)countries};
    Ptr govs[]={(Ptr)&neutral,(Ptr)&mon,(Ptr)&custom,(Ptr)&missing};
    Source edits;
    inspectCountryFile(root/"common/countries.txt",R"(
        ENG="countries/United Kingdom.txt" RUS="countries/Russia.txt" FRA="countries/France.txt"
    )",edits);
    planLayers((Ptr)world,(Ptr)govs,4);
    assert(layers.size()==1 && layers[0].empty() && dynamicLayerIndex==4);
    assert(!flagLayer((Ptr)&eng,(Ptr)&mon));
    inspectCountryFile(root/"common/countries/Russia.txt",R"(
        government_flag={ government_type=monarchy flag_file=FRA }
        government_flag={ government_type=monarchy flag_file=JAP }
        government_flag={ government_type=new_gov flag_file="gfx/flags/FRA.tga" }
        government_flag={ government_type=missing flag_file=not_a_real_flag.tga }
    )",edits);
    assert(edits.edits.size()==4);
    inspectCountryFile(root/"common/countries/United Kingdom.txt",R"(
        government_flag={ government_type=new_gov flag_file=JAP }
        government_flag={ government_type=monarchy flag_file=JAP }
    )",edits);
    planLayers((Ptr)world,(Ptr)govs,4);
    assert(layers.size()==3 && layers[2].empty() && dynamicLayerIndex==6);
    TestMap original,one,two;
    for(auto m:{&original,&one,&two}) m->init(dev.Get());
    Ptr maps[]={(Ptr)&original,(Ptr)&original,(Ptr)&original,(Ptr)&original,(Ptr)&one,(Ptr)&two};
    std::vector<Ptr> renderer(0x6bd74/4);
    renderer[0x6bd6c/4]=(Ptr)maps;
    for(unsigned n=0;n<2;n++){
        renderer[0x6bd70/4]=(Ptr)(maps+5+n);
        populate((Ptr)renderer.data(),4+n,layers[n]);
    }
    assert(installed==4);
    published=true;
    auto resolve=[](TestCountry& c,TestGov& g){return flagLayer((Ptr)&c,(Ptr)&g);};
    assert(resolve(rus,mon)==5 && resolve(rus,custom)==4);
    assert(resolve(rus,missing)==0 && resolve(rus,neutral)==0 && resolve(rus,mon)==5);
    assert(resolve(eng,custom)==4 && resolve(eng,mon)==4 && resolve(fra,custom)==0);
    assert(!flagLayer((Ptr)&rus,0));
    assert(one.sample(1)!=two.sample(1) && two.sample(1)==one.sample(2));
    assert(one.sample(3)==0 && two.sample(2)==0 && original.sample(1)==0);
    TestMap dynamic;
    dynamic.init(dev.Get());
    dynamicAtlas=(Ptr)&dynamic;
    dynamicReady=true;
    string error;
    assert(flags::setCountryFlagOverride(1,"FRA",{root},error));
    assert(resolve(rus,mon)==6 && resolve(rus,neutral)==6 && resolve(eng,mon)==4);
    assert(dynamic.sample(1)==one.sample(1) && dynamic.sample(2)==0);
    assert(!flags::setCountryFlagOverride(1,"../outside.tga",{root},error));
    assert(!flags::setCountryFlagOverride(1,"not_a_real_flag.tga",{root},error));
    assert(resolve(rus,mon)==6 && dynamic.sample(1)==one.sample(1));
    assert(flags::setCountryFlagOverride(1,"JAP",{root},error));
    assert(dynamic.sample(1)==two.sample(1));
    planLayers((Ptr)world,(Ptr)govs,4);
    TestMap rebuilt;
    rebuilt.init(dev.Get());
    applyDynamicOverrides((Ptr)&rebuilt);
    assert(rebuilt.sample(1)==two.sample(1) && rebuilt.sample(2)==0);
    dynamicAtlas=(Ptr)&rebuilt;
    dynamicReady=true;
    assert(resolve(rus,mon)==6);
    for(unsigned n=0;n<2;n++){
        renderer[0x6bd70/4]=(Ptr)(maps+5+n);
        populate((Ptr)renderer.data(),4+n,layers[n]);
    }
    flags::clearCountryFlagOverride(1);
    assert(resolve(rus,mon)==5 && resolve(rus,neutral)==0);
    assert(original.sample(1)==0);
    puts("PASS: Cosmetic Tag flag switch, rollback on invalid image, drop and government fallback.");
    DestroyWindow(hwnd);
    puts("PASS: government switch, native fallback, country isolation, duplicate precedence, shared layers and D3D9 pixels.");
    return 0;
}
}
int main(){return v2::run();}
