#include "v2.h"
#include "leader_pool.h"
#include <cstring>
#include <fstream>

namespace v2 {
namespace {
constexpr Ptr kTraits=0x1258828;
constexpr Ptr kRandomSelection=0x5B808B;
constexpr unsigned kFirst[2]={0x0C,0x1C};
std::mutex rulesLock;
leader_pool::Rules rules;

std::span<const Ptr> groupEntries(Ptr database,bool background) noexcept{
    if(!database) return {};
    Ptr group=database+kFirst[background];
    auto first=at(group),last=at(group+4);
    if(!first || last<=first || (last-first)%sizeof(Ptr)) return {};
    return {reinterpret_cast<const Ptr*>(first),(last-first)/sizeof(Ptr)};
}

struct RandomView {
    Ptr fields[9]{};
    std::vector<Ptr> groups[2];
};

// The two initial draws and both naval reroll loops only read the begin/end
// pairs through ESI. Give this invocation a filtered view; the native trait
// vectors and name dictionary remain intact for events, saves and history.
Ptr __stdcall randomDatabase(Ptr database) noexcept{
    static const Ptr defaults[9]{};
    try{
        std::lock_guard lock(rulesLock);
        if(rules.restricted[0].empty() && rules.restricted[1].empty()) return database;
        thread_local RandomView view;
        for(unsigned g=0;g<2;++g){
            auto offset=kFirst[g];
            auto& pool=view.groups[g];
            leader_pool::candidates(groupEntries(database,g!=0),rules.restricted[g],pool,leaderTraitKey);
            auto first=reinterpret_cast<Ptr>(pool.data());
            view.fields[offset/4]=first;
            view.fields[offset/4+1]=first+pool.size()*sizeof(Ptr);
        }
        return reinterpret_cast<Ptr>(view.fields);
    }catch(...){
        // Preserve the neutral traits instead of drawing from the full pool.
        return reinterpret_cast<Ptr>(defaults);
    }
}

__declspec(naked) void randomPoolHook(){
    __asm {
        push eax
        push ecx
        push edx
        push esi
        call randomDatabase
        mov esi,eax
        pop edx
        pop ecx
        pop eax
        mov ebx,[esi+20h]
        sub ebx,[esi+1Ch]
        ret
    }
}
} // namespace

string_view leaderTraitKey(Ptr trait) noexcept{
    if(!trait) return {};
    // CTrait stores its internal script key as a native small string at +2C.
    auto key=trait+0x2C;
    auto length=at(key+0x10),capacity=at(key+0x14);
    if(!length || length>capacity || length>4096) return {};
    auto bytes=capacity>=16?at(key):key;
    return bytes?string_view(reinterpret_cast<const char*>(bytes),length):string_view{};
}

Ptr leaderTrait(string_view key,bool background) noexcept{
    auto entries=groupEntries(at(addr(kTraits)),background);
    if(key.empty()) return entries.empty()?0:entries.front();
    for(auto trait:entries)
        if(leaderTraitKey(trait)==key) return trait;
    return 0;
}

bool isSpecialLeaderTrait(string_view key,bool background){
    std::lock_guard lock(rulesLock);
    return rules.restricted[background].contains(key);
}

bool extendLeaderTraits(string& baseText){
    // The first match for a trait key wins. Follow the same mod-first
    // search order as portraits, then sort files within each directory.
    bool changed=false;
    for(const auto& rootDir:scriptAssetRoots()){
        auto folder=rootDir/L"common"/L"leader_traits";
        std::vector<fs::path> files;
        std::error_code ec;
        for(fs::directory_iterator d(folder,ec),end;!ec && d!=end;d.increment(ec)){
            if(!_wcsicmp(d->path().extension().c_str(),L".txt") && d->is_regular_file(ec))
                files.push_back(d->path());
        }
        std::sort(files.begin(),files.end());
        for(const auto& file:files){
            auto size=fs::file_size(file,ec);
            if(ec || !size || size>4*1024*1024 || baseText.size()+size>16*1024*1024){
                log("leader_pool: invalid addition size, skipping %ls",file.c_str());
                continue;
            }
            std::ifstream in(file,std::ios::binary);
            string addition(static_cast<size_t>(size),'\0'),error;
            if(!in.read(addition.data(),static_cast<std::streamsize>(size))){
                log("leader_pool: cannot read %ls",file.c_str());
                continue;
            }
            if(!leader_pool::appendDefinitions(baseText,addition,error)){
                log("leader_pool: skipping %ls (%s)",file.c_str(),error.c_str());
                continue;
            }
            log("leader_pool: appended %ls",file.c_str());
            changed=true;
        }
    }
    return changed;
}

void inspectLeaderTraits(string_view text,Source& filtered){
    auto parsed=leader_pool::parseRules(text,filtered);
    // A mod may restrict existing traits without replacing common/traits.txt.
    // These files supply extra exclusions, never new native trait definitions.
    for(const auto& rootDir:scriptAssetRoots()){
        auto folder=rootDir/L"common"/L"leader_trait_rules";
        std::error_code ec;
        for(fs::directory_iterator d(folder,ec),end;!ec && d!=end;d.increment(ec)){
            if(_wcsicmp(d->path().extension().c_str(),L".txt") || !d->is_regular_file(ec) ||
               d->file_size(ec)>4*1024*1024 || ec) continue;
            std::ifstream in(d->path(),std::ios::binary);
            if(!in) continue;
            string data((std::istreambuf_iterator<char>(in)),{});
            Source ignored;
            auto extra=leader_pool::parseRules(data,ignored);
            for(int i=0;i<2;++i) parsed.restricted[i].merge(extra.restricted[i]);
            parsed.invalid+=extra.invalid;
        }
    }
    log("leader_pool: %zu special personalities, %zu special backgrounds, %u invalid annotations",
        parsed.restricted[0].size(),parsed.restricted[1].size(),parsed.invalid);
    std::lock_guard lock(rulesLock);
    rules=std::move(parsed);
}

void installLeaderPool(){
    auto site=addr(kRandomSelection);
    constexpr BYTE expected[]={0x8B,0x5E,0x20,0x2B,0x5E,0x1C};
    BYTE code[]={0xE8,0,0,0,0,0x90};
    auto distance=reinterpret_cast<Ptr>(&randomPoolHook)-site-5;
    std::memcpy(code+1,&distance,sizeof(distance));
    if(std::memcmp(reinterpret_cast<void*>(site),expected,sizeof(expected)) ||
       !patch(reinterpret_cast<void*>(site),code,sizeof(code))){
        log("leader_pool: native random selection hook unavailable");
        return;
    }
    log("leader_pool: random trait filter ready");
}
} // namespace v2
