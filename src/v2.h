#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <filesystem>
#include <mutex>
#include <atomic>
#include "script.h"
namespace v2 {
using std::wstring;
namespace fs=std::filesystem;
using Ptr=uintptr_t;
static_assert(sizeof(Ptr)==4);
inline Ptr base;
inline Ptr addr(Ptr va){return base+(va-0x400000);}
template<class T=Ptr> T& at(Ptr p){return *reinterpret_cast<T*>(p);}
inline fs::path root;
void log(const char* fmt,...);
wstring wide(string_view s);
bool patch(void* location,const void* data,size_t bytes);
bool install();
void watchFiles();
void installLeaderNameEffect();
void installSubUnitEffect();
void installRulingParty();
void installBuildFactoryState();
void installDynamicNames();
void installCountryCustomization();
void beginHistoricalScenario();
void refreshHistoricalLobby(Ptr lobby);
void applyCosmeticColor(Ptr country,Ptr output);
Ptr currentMapBase();
void refreshCosmeticColors();
bool createCosmeticTrigger(void* parent,void* node);
void finishCountrySaveLoad();
void loadCountryOverridesFromFile(const fs::path& path);
void saveCountryOverridesToFile(const fs::path& path);
std::vector<fs::path> scriptAssetRoots();
string cosmeticMapText();
void inspectMapFont(const fs::path& file,string_view data,Source& filtered);
void inspectCountryFile(const fs::path& path,string_view text,Source& filtered);
Ptr nextFlagLayer(Ptr renderer, unsigned next, unsigned nativeCount) noexcept;
unsigned flagLayer(Ptr country,Ptr government) noexcept;
std::string athenaWatermarkUI(string_view source);
struct Config:Event {fs::path folder;};
Config config(int id);
fs::path asset(const Config& cfg,string_view path);
struct Dialog {
    Ptr owner=0;
    int id=0;
    Config cfg;
    wstring title,desc;
    std::vector<wstring> options;
};
bool show(Dialog dlg);
void close(Ptr owner);
int takeChoice(Ptr owner);
void playOption(const Config&,size_t index);
void playVoice(const fs::path& path);
void finishFrame(IDirect3DDevice9* device);
void videoStart(const fs::path& file);
void videoFrame(HDC dc,const RECT& target);
void videoStop();
}
