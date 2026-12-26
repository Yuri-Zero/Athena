#include "v2.h"
#include "sg_runtime.h"
#include "sg_native.h"
#include "flow_native.h"
#include "leader_runtime.h"
#include "leader_pool.h"
#include "leader_portrait.h"
#include <shellapi.h>
#include <fstream>
#include <cstdio>
#include <cstdarg>
#include "../loader/game.h"
#define ATHENA_BUILD_PLUGIN
#include "../sdk/AthenaPlugin.h"
#include <memory>
#pragma comment(lib, "shell32.lib")
namespace v2 {
void log(const char* fmt,...){
    char buf[1600];
    va_list args;
    va_start(args,fmt);
    vsnprintf(buf,sizeof(buf),fmt,args);
    va_end(args);
    FILE* f=nullptr;
    if(!_wfopen_s(&f,(root/L"V2Extend.log").c_str(),L"ab")){
        fprintf(f,"%10lu  %s\r\n",GetTickCount(),buf);
        fclose(f);
    }
}
wstring wide(string_view s){
    if(s.empty()) return {};
    auto convert=[&](UINT cp,DWORD flags){
        int n=MultiByteToWideChar(cp,flags,s.data(),(int)s.size(),nullptr,0);
        wstring value(n,L'\0');
        if(n) MultiByteToWideChar(cp,flags,s.data(),(int)s.size(),value.data(),n);
        return value;
    };
    auto t=convert(CP_UTF8,MB_ERR_INVALID_CHARS);
    return t.empty()?convert(936,0):t;
}
bool patch(void* location,const void* data,size_t bytes){
    DWORD old=0;
    if(!VirtualProtect(location,bytes,PAGE_EXECUTE_READWRITE,&old)) return false;
    memcpy(location,data,bytes);
    DWORD temp;
    VirtualProtect(location,bytes,old,&temp);
    FlushInstructionCache(GetCurrentProcess(),location,bytes);
    return true;
}
static std::mutex filesLock;
static std::map<int,Config> configs;
static std::map<HANDLE,Source> watched;
struct SaveReadState {
    fs::path path;
    unsigned long long size=0;
    unsigned long long maxEnd=0;
    bool announced=false;
};
static std::map<HANDLE,SaveReadState> saveReads;
static std::map<HANDLE,fs::path> saveWrites;
static std::mutex assetRootsLock;
static std::vector<fs::path> assetRoots;
Config config(int id){
    std::lock_guard lock(filesLock);
    auto it=configs.find(id);
    return it==configs.end()?Config{}:it->second;
}
fs::path asset(const Config& cfg,string_view path){
    if(path.empty()) return {};
    fs::path name=wide(path);
    if(name.has_root_path() || name.native().find_first_of(L":\"<>|*?")!=wstring::npos) return {};
    for(auto& part:name) if(part==L"..") return {};
    for(auto& dir:{cfg.folder,root}){
        std::error_code ec;
        if(!dir.empty() && fs::is_regular_file(dir/name,ec)) return dir/name;
    }
    log("media missing: %.*s",(int)path.size(),path.data());
    return {};
}
static void rememberAssetRoot(const fs::path& path){
    if(path.empty()) return;
    std::lock_guard lock(assetRootsLock);
    if(std::find(assetRoots.begin(),assetRoots.end(),path)==assetRoots.end())
        assetRoots.push_back(path);
}
// Data-only mods may never open a file that the normal script watcher sees.
// Resolve only the descriptors passed to this game process, before the first
// trait or historical leader catalog is built.
static void rememberEnabledMods(){
    int count=0;
    auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    if(!args) return;
    std::unique_ptr<void,decltype(&LocalFree)> cleanup(args,LocalFree);
    for(int i=1;i<count;++i){
        if(_wcsnicmp(args[i],L"-mod=",5) || !args[i][5]) continue;
        try{
            auto descriptor=(root/(args[i]+5)).lexically_normal();
            if(_wcsicmp(descriptor.extension().c_str(),L".mod")) continue;
            std::error_code ec;
            auto size=fs::file_size(descriptor,ec);
            if(ec || !size || size>1024*1024) continue;
            std::ifstream in(descriptor,std::ios::binary);
            string data(static_cast<size_t>(size),'\0');
            if(!in.read(data.data(),static_cast<std::streamsize>(data.size()))) continue;
            auto tokens=tokenize(data,false);
            unsigned depth=0;
            for(size_t n=0;n+2<tokens.size();++n){
                const auto& key=tokens[n];
                if(key.quoted) continue;
                if(key.value=="{"){++depth;continue;}
                if(key.value=="}"){if(depth) --depth;continue;}
                if(depth || lower(key.value)!="path" || !flags::symbol(tokens[n+1],"=")) continue;
                const auto& value=tokens[n+2];
                if(!flags::scalar(value) || value.value.find('\0')!=string_view::npos) break;
                auto folder=(root/wide(value.value)).lexically_normal();
                if(!folder.has_filename()) folder=folder.parent_path();
                if(fs::is_directory(folder,ec)) rememberAssetRoot(folder);
                break;
            }
        }catch(...){log("mod descriptor ignored: %ls",args[i]+5);}
    }
}
std::vector<fs::path> scriptAssetRoots(){
    std::vector<fs::path> result;
    auto add=[&](const fs::path& path){
        if(path.empty() || std::find(result.begin(),result.end(),path)!=result.end()) return;
        result.push_back(path);
    };
    {
        std::lock_guard lock(assetRootsLock);
        for(auto& path:assetRoots) if(path!=root) add(path);
    }
    {
        std::lock_guard lock(filesLock);
        for(auto& [id,cfg]:configs) if(cfg.folder!=root) add(cfg.folder);
    }
    add(root);
    return result;
}
static HANDLE tempFile(const std::string& data);
static void inspect(HANDLE& h,const wchar_t* path){
    auto ext=wcsrchr(path,L'.');
    if(!ext) return;
    bool txt=!_wcsicmp(ext,L".txt"),csv=!_wcsicmp(ext,L".csv");
    bool font=!_wcsicmp(ext,L".dds") || !_wcsicmp(ext,L".fnt");
    if(font){
        const auto name=fs::path(path).stem();
        if(_wcsicmp(name.c_str(),L"Arial56chi") && _wcsicmp(name.c_str(),L"Arial22chi")) return;
    }else if(!txt && !csv) return;
    fs::path file=fs::absolute(fs::path(path)).lexically_normal();
    auto dir=file.parent_path();
    bool events=!_wcsicmp(dir.filename().c_str(),L"events");
    bool decisions=!_wcsicmp(dir.filename().c_str(),L"decisions");
    bool onActions=txt && !_wcsicmp(file.filename().c_str(),L"on_actions.txt");
    bool traits=txt && !_wcsicmp(file.filename().c_str(),L"traits.txt") && !_wcsicmp(dir.filename().c_str(),L"common");
    bool country=txt && ((!_wcsicmp(dir.filename().c_str(),L"countries") &&
                          !_wcsicmp(dir.parent_path().filename().c_str(),L"common")) ||
                         (!_wcsicmp(file.filename().c_str(),L"countries.txt") &&
                          !_wcsicmp(dir.filename().c_str(),L"common")));
    if(csv){
        if(_wcsicmp(dir.filename().c_str(),L"localisation")) return;
    }else if(font){
        if(_wcsicmp(dir.c_str(),(root/L"gfx"/L"fonts").c_str())) return;
    }else if(!events && !decisions && !onActions && !country && !traits) return;
    // common/countries.txt sits one directory above common/countries/*.txt.
    auto assetRoot=dir.parent_path();
    if(country && !_wcsicmp(dir.filename().c_str(),L"countries")) assetRoot=assetRoot.parent_path();
    if(!font) rememberAssetRoot(assetRoot);
    LARGE_INTEGER size;
    if(!GetFileSizeEx(h,&size)||size.QuadPart<=0||size.QuadPart>64*1024*1024) return;
    HANDLE mapping=CreateFileMappingW(h,nullptr,PAGE_READONLY,0,0,nullptr);
    if(!mapping) return;
    auto view=static_cast<const char*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,0));
    CloseHandle(mapping);
    if(!view) return;
    std::unique_ptr<const void,decltype(&UnmapViewOfFile)> cleanup(view,UnmapViewOfFile);
    string_view data(view,size.LowPart);
    string merged;
    Source src;
    if(font) inspectMapFont(file,data,src);
    else if(traits){
        // The engine sizes its input from this handle. A longer trait file
        // needs a new handle before the first read, including annotation edits.
        merged.assign(data);
        if(extendLeaderTraits(merged)){
            auto replacement=tempFile(merged);
            if(replacement!=INVALID_HANDLE_VALUE){
                CloseHandle(h);
                h=replacement;
                data=merged;
            }else log("leader_pool: cannot open merged traits, using original");
        }
        inspectLeaderTraits(data,src);
    }
    else if(country) inspectCountryFile(file,data,src);
    else if(txt){
        if(decisions && data.find("political_decisions")!=string_view::npos){
            // Let the engine compile the bindings with its own decision reader.
            // It can reopen a file, so substitute on every open of this path.
            static std::mutex decisionLock;
            static fs::path host;
            std::lock_guard lock(decisionLock);
            if(host.empty() || !_wcsicmp(host.c_str(),file.c_str())){
                auto definitions=sg::nativeDecisions();
                definitions+=flow::aiDecision();
                if(!definitions.empty()){
                    merged.assign(data);merged+=definitions;
                    auto replacement=tempFile(merged);
                    if(replacement!=INVALID_HANDLE_VALUE){
                        CloseHandle(h);h=replacement;data=merged;
                        host=file;
                        log("scripted_gui: native scripts attached to %ls",path);
                    }
                }
            }
        }
        auto rewritten=flow::compile(data,path);
        if(!rewritten.empty()){
            auto replacement=tempFile(rewritten);
            if(replacement!=INVALID_HANDLE_VALUE){
                CloseHandle(h);h=replacement;
                merged=std::move(rewritten);
                data=merged;
                log("flow: compiled %ls",path);
            }else log("flow: cannot prepare script %ls",path);
        }
        src=parse(data);
    }
    if(events || csv) src.normalize(data);
    std::sort(src.edits.begin(),src.edits.end(),[](auto& a,auto& b){return a.at<b.at;});
    std::lock_guard lock(filesLock);
    for(auto& [id,ev]:src.events){
        log("event %d super=%d options=%zu (%ls)",id,ev.super,ev.options.size(),path);
        configs[id]={std::move(ev),dir.parent_path()};
    }
    if(src.killNames) log("kill_leader_name x%u: %ls",src.killNames,path);
    if(!src.edits.empty()){
        log("filtered %zu fields/markers: %ls",src.edits.size(),path);
        watched[h]=std::move(src);
    }
}
static bool frontendUI(const wchar_t* path){
    if(!path) return false;
    const wchar_t* name=wcsrchr(path,L'\\');
    const wchar_t* slash=wcsrchr(path,L'/');
    if(slash && (!name || slash>name)) name=slash;
    name=name?name+1:path;
    if(_wcsicmp(name,L"temp_frontend.gui")) return false;
    fs::path file=fs::absolute(fs::path(path)).lexically_normal();
    return _wcsicmp(file.parent_path().filename().c_str(),L"interface")==0;
}
static bool readWhole(HANDLE h,std::string& data){
    LARGE_INTEGER size;
    if(!GetFileSizeEx(h,&size)||size.QuadPart<=0||size.QuadPart>16*1024*1024) return false;
    HANDLE mapping=CreateFileMappingW(h,nullptr,PAGE_READONLY,0,0,nullptr);
    if(!mapping) return false;
    auto view=static_cast<const char*>(MapViewOfFile(mapping,FILE_MAP_READ,0,0,0));
    CloseHandle(mapping);
    if(!view) return false;
    data.assign(view,static_cast<size_t>(size.QuadPart));
    UnmapViewOfFile(view);
    return true;
}
static HANDLE tempFile(const std::string& data){
    wchar_t dir[MAX_PATH]{}, path[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,dir)||!GetTempFileNameW(dir,L"ath",0,path)) return INVALID_HANDLE_VALUE;
    HANDLE h=CreateFileW(path,GENERIC_READ|GENERIC_WRITE|DELETE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,
                         CREATE_ALWAYS,FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(h==INVALID_HANDLE_VALUE){DeleteFileW(path);return h;}
    DWORD written=0;
    if(!WriteFile(h,data.data(),static_cast<DWORD>(data.size()),&written,nullptr)||written!=data.size()){
        CloseHandle(h);return INVALID_HANDLE_VALUE;
    }
    LARGE_INTEGER zero{};
    if(!SetFilePointerEx(h,zero,nullptr,FILE_BEGIN)){CloseHandle(h);return INVALID_HANDLE_VALUE;}
    return h;
}
using CreateFileWFn=HANDLE(WINAPI*)(LPCWSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE);
using CreateFileAFn=HANDLE(WINAPI*)(LPCSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE);
static CreateFileWFn originalGameCreateFileW=nullptr;
static CreateFileAFn originalGameCreateFileA=nullptr;
static void noteSaveHandle(HANDLE h,const wchar_t* path,DWORD access){
    if(h==INVALID_HANDLE_VALUE || !path) return;
    try{
        if(wcsstr(path,L"save games")) log("save_io: open %ls access=%08lX",path,access);
        std::error_code ec;
        fs::path file=fs::absolute(fs::path(path),ec).lexically_normal();
        if(ec || _wcsicmp(file.extension().c_str(),L".v2")) return;
        bool writable=(access&(GENERIC_WRITE|GENERIC_ALL))!=0;
        bool readable=(access&GENERIC_READ)!=0;
        if(!writable && !readable) return;
        std::lock_guard lock(filesLock);
        if(writable){
            saveWrites[h]=file;
            saveReads.erase(h);
        }else{
            LARGE_INTEGER size{};
            unsigned long long bytes=0;
            if(GetFileSizeEx(h,&size)) bytes=static_cast<unsigned long long>(size.QuadPart);
            saveReads[h]={file,bytes,0};
        }
    }catch(...){}
}
static HANDLE WINAPI observedCreateFileW(LPCWSTR path,DWORD access,DWORD share,LPSECURITY_ATTRIBUTES sa,
                                         DWORD disposition,DWORD attrs,HANDLE tmpl){
    auto h=originalGameCreateFileW(path,access,share,sa,disposition,attrs,tmpl);
    if(h!=INVALID_HANDLE_VALUE) noteSaveHandle(h,path,access);
    return h;
}
static HANDLE WINAPI observedCreateFileA(LPCSTR path,DWORD access,DWORD share,LPSECURITY_ATTRIBUTES sa,
                                         DWORD disposition,DWORD attrs,HANDLE tmpl){
    auto h=originalGameCreateFileA(path,access,share,sa,disposition,attrs,tmpl);
    if(h!=INVALID_HANDLE_VALUE && path){
        wstring file=wide(path);
        noteSaveHandle(h,file.c_str(),access);
    }
    return h;
}
// Serve a modified temp_frontend.gui without touching the file on disk. The
// native main menu keeps its original widgets and renders our one text label.
static bool replaceWatermark(HANDLE& h,const wchar_t* path){
    if(!frontendUI(path)) return false;
    std::string original;
    if(!readWhole(h,original)) return false;
    std::string modified=athenaWatermarkUI(original);
    if(modified.empty()) return false;
    HANDLE temp=tempFile(modified);
    if(temp==INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    h=temp;
    static std::atomic<bool> logged{false};
    if(!logged.exchange(true)) log("watermark injected: interface/temp_frontend.gui");
    return true;
}
static HANDLE WINAPI openGameFile(LPCWSTR path,DWORD access,DWORD share,LPSECURITY_ATTRIBUTES sa,
                                  DWORD disposition,DWORD attrs,HANDLE tmpl){
    auto h=CreateFileW(path,access,share,sa,disposition,attrs,tmpl);
    auto err=GetLastError();
    if(h!=INVALID_HANDLE_VALUE) noteSaveHandle(h,path,access);
    if(h!=INVALID_HANDLE_VALUE && path && disposition==OPEN_EXISTING && (access&GENERIC_READ) && !(attrs&FILE_FLAG_OVERLAPPED)){
        try{
            auto ext=wcsrchr(path,L'.');
            bool layout=ext && !_wcsicmp(ext,L".gui");
            if((layout || (ext && !_wcsicmp(ext,L".gfx"))) &&
               sg::privateFile(fs::absolute(fs::path(path)).lexically_normal())){
                auto replacement=tempFile(layout?"guiTypes = { }\r\n":"spriteTypes = { }\r\n");
                if(replacement!=INVALID_HANDLE_VALUE){CloseHandle(h);h=replacement;}
            }else if(!replaceWatermark(h,path)) inspect(h,path);
        }catch(...){log("scan failed: %ls",path);}
    }
    SetLastError(err);
    return h;
}
static BOOL WINAPI readGameFile(HANDLE h,LPVOID buf,DWORD n,LPDWORD got,LPOVERLAPPED ov){
    BOOL ok=ReadFile(h,buf,n,got,ov);
    auto err=GetLastError();
    fs::path loadedSave;
    if(ok && !ov && got && *got){
        std::lock_guard lock(filesLock);
        auto it=watched.find(h);
        auto save=saveReads.find(h);
        if((it!=watched.end() || save!=saveReads.end())){
            LARGE_INTEGER zero{}, end{};
            if(SetFilePointerEx(h,zero,&end,FILE_CURRENT)){
                if(it!=watched.end() && end.QuadPart>=*got)
                    it->second.apply((char*)buf,end.LowPart-*got,*got);
                if(save!=saveReads.end()){
                    if(static_cast<unsigned long long>(end.QuadPart)>save->second.maxEnd)
                        save->second.maxEnd=static_cast<unsigned long long>(end.QuadPart);
                    if(!save->second.announced && save->second.size &&
                       save->second.maxEnd+64>=save->second.size){
                        save->second.announced=true;
                        loadedSave=save->second.path;
                    }
                }
            }
        }
    }
    if(!loadedSave.empty()) loadCountryOverridesFromFile(loadedSave);
    SetLastError(err);
    return ok;
}
static BOOL WINAPI closeGameFile(HANDLE h){
    fs::path savePath;
    {
        std::lock_guard lock(filesLock);
        watched.erase(h);
        auto sr=saveReads.find(h);
        if(sr!=saveReads.end()) saveReads.erase(sr);
        auto sw=saveWrites.find(h);
        if(sw!=saveWrites.end()){
            savePath=sw->second;
            saveWrites.erase(sw);
        }
    }
    BOOL ok=CloseHandle(h);
    if(ok){
        if(!savePath.empty()) saveCountryOverridesToFile(savePath);
    }
    return ok;
}
void watchFiles(){
    auto link=[](Ptr va,auto fn){return patch((void*)addr(va),&fn,sizeof(fn));};
    // PhysicsFS resolves its wide file opener dynamically. Intercept its single call site.
    Ptr call=addr(0xb2a11d);
    if(at<WORD>(call)!=0x15ff || at(call+2)!=addr(0xf20bd8)){
        log("file callbacks unavailable");
        return;
    }
    originalGameCreateFileW=reinterpret_cast<CreateFileWFn>(at<Ptr>(addr(0xc8a144)));
    originalGameCreateFileA=reinterpret_cast<CreateFileAFn>(at<Ptr>(addr(0xc8a200)));
    BYTE instruction[]={0xe8,0,0,0,0,0x90};
    Ptr rel=(Ptr)openGameFile-call-5;
    memcpy(instruction+1,&rel,4);
    if(!link(0xc8a208,closeGameFile)||!link(0xc8a1e4,readGameFile)||
       !link(0xc8a144,observedCreateFileW)||!link(0xc8a200,observedCreateFileA)||
       !patch((void*)call,instruction,6))
        log("file callbacks unavailable");
}
static bool init(){
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr,path,MAX_PATH);
    root=fs::path(path).parent_path();
    if(_wcsicmp(fs::path(path).filename().c_str(),L"v2game.exe")) return false;
    if(!athena::supported(path)){log("unsupported v2game.exe");return false;}
    base=(Ptr)GetModuleHandleW(nullptr);
    if(!install()) return false;
    rememberEnabledMods();
    sg::startup();
    watchFiles();
    installLeaderNameEffect();
    installLeaderPool();
    installLeaderPortrait();
    installHistoricalLeaders();
    installSubUnitEffect();
    flow::install();
    installRulingParty();
    installBuildFactoryState();
    installCountryCustomization();
    installDynamicNames();
    log("V2Extend 0.22.0 / 3.04 CN active (Athena, all features on)");
    return true;
}
}
static int ATHENA_CALL activate(const AthenaHostV1* host){
    if(!host || host->size<sizeof(AthenaHostV1) || host->abi!=ATHENA_ABI_V1 ||
       host->gameBuild!=ATHENA_VICTORIA2_CN_304) return 0;
    static const bool active=v2::init();
    return active?1:0;
}
extern "C" const AthenaPluginV1* ATHENA_CALL AthenaPluginQuery(){
    static const AthenaPluginV1 plugin{
        sizeof(AthenaPluginV1),ATHENA_ABI_V1,"V2Extend","0.22.0",activate
    };
    return &plugin;
}
