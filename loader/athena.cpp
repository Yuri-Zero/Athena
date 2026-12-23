#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "game.h"
#include "config.h"
#include "../sdk/AthenaPlugin.h"
#include <set>
#include <fstream>
#include <mutex>
#include <memory>

static_assert(sizeof(void*)==4 && sizeof(AthenaPluginV1)==20 && sizeof(AthenaHostV1)==28);

namespace athena {
namespace {
fs::path root,plugins,ini,logFile;
AthenaHostV1 host{};
std::mutex logGuard;
void ATHENA_CALL logUtf8(const char* text) noexcept {
    if(!text || logFile.empty()) return;
    try{
        std::lock_guard lock(logGuard);
        FILE* file=nullptr;
        if(!_wfopen_s(&file,logFile.c_str(),L"ab")){
            fprintf(file,"%10lu  %.*s\r\n",GetTickCount(),4096,text);
            fclose(file);
        }
    }catch(...){}
}
void report(const string& text){logUtf8(text.c_str());}

bool directory(const fs::path& p){
    DWORD attr=GetFileAttributesW(p.c_str());
    return attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY) &&
           !(attr&FILE_ATTRIBUTE_REPARSE_POINT);
}
bool loadOne(const Entry& e,std::set<string>& started){
    auto path=plugins/e.name;
    auto attr=GetFileAttributesW(path.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES || (attr&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))){
        report("skip "+e.name+": missing or non-regular DLL");
        return false;
    }
    auto mod=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!mod){
        auto err=GetLastError();
        report("skip "+e.name+": LoadLibrary error "+std::to_string(err));
        return false;
    }
    // Reject non-plugins before calling start(). Activated plugins are deliberately
    // resident until process exit: game callbacks may still point into their code.
    std::unique_ptr<std::remove_pointer_t<HMODULE>,decltype(&FreeLibrary)> library(mod,FreeLibrary);
    auto query=(AthenaQueryFn)GetProcAddress(mod,"AthenaPluginQuery");
    if(!query){
        report("skip "+e.name+": no AthenaPluginQuery");
        return false;
    }
    auto info=query();
    if(!info || info->size<sizeof(AthenaPluginV1) || info->abi!=ATHENA_ABI_V1 ||
       !info->id || !validId(info->id) || !info->version || !info->start){
        report("skip "+e.name+": invalid descriptor or incompatible ABI");
        return false;
    }
    auto key=lower(info->id);
    if(started.contains(key)){
        report("skip "+e.name+": duplicate id "+key);return false;
    }
    started.insert(key);
    library.release();
    if(info->start(&host)!=1){
        report("inactive "+e.name+": initialization declined");
        return false;
    }
    report("active "+e.name+" id="+info->id+" version="+info->version);
    return true;
}

int initialize(){
    wchar_t path[32768]{};
    DWORD count=GetModuleFileNameW(nullptr,path,32768);
    if(!count || count>=32768) return 0;
    fs::path exe(path);
    if(_wcsicmp(exe.filename().c_str(),L"v2game.exe")!=0) return 0;
    root=exe.parent_path();
    logFile=root/L"Athena.log";
    ini=root/L"Athena.ini";
    plugins=root/L"Athena"/L"plugins";
    report("Athena 1.0.0 / x86 / ABI 1");
    if(!supported(exe)){
        report("unsupported v2game.exe, no plugins started");return 0;
    }
    std::ifstream stream(ini,std::ios::binary);
    if(!stream){report("Athena.ini unavailable, no plugins started");return 0;}
    auto config=readConfig(stream);
    for(const auto& error:config.errors) report(error);
    if(!config.enabled){report("loader disabled");return 0;}
    if(!directory(plugins.parent_path()) || !directory(plugins)){
        report("Athena/plugins missing or redirected");return 0;
    }
    host={sizeof(AthenaHostV1),ATHENA_ABI_V1,ATHENA_VICTORIA2_CN_304,
          root.c_str(),plugins.c_str(),ini.c_str(),logUtf8};
    std::set<string> ids;
    unsigned active=0;
    for(auto& entry:config.plugins){
        if(!entry.enabled){report("disabled "+entry.name);continue;}
        try{
            if(loadOne(entry,ids)) ++active;
        }catch(...){
            report("skip "+entry.name+": exception during initialization");
        }
    }
    report("ready, active plugins="+std::to_string(active));
    return 1;
}
}
}
#pragma comment(linker,"/EXPORT:AthenaStart=_AthenaStart@0")
extern "C" int WINAPI AthenaStart() noexcept {
    static const int result=[](){
        try{return athena::initialize();}
        catch(...){athena::logUtf8("startup failed, see Athena.ini");return 0;}
    }();
    return result;
}
