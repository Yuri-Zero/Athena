#include "v2.h"
#include "government_flags.h"
#include <wrl/client.h>
#include <cmath>
#include <unordered_map>

namespace v2 {
namespace {
using Microsoft::WRL::ComPtr;
struct CountryFile {
    fs::path folder;
    std::vector<flags::Rule> rules;
};
std::mutex countryLock;
flags::Tags tags;
std::map<string,CountryFile> files;

string pathKey(const fs::path& file){
    auto u=file.filename().u8string();
    return flags::keyPath("countries/"+string((const char*)u.data(),u.size()));
}
string govName(Ptr gov){
    // MSVC 2010 std::string inside CGovernment, not the plugin CRT's string.
    Ptr s=gov+0x24;
    unsigned n=at(s+16), capacity=at(s+20);
    if(!n || n>capacity || n>4096) return {};
    return lower(string_view((const char*)(capacity>=16?at(s):s),n));
}

struct Tile {
    unsigned country;
    string tag;
    fs::path image;
    std::vector<unsigned> governments;
};
using Layer=std::vector<Tile>;
std::vector<Layer> layers;
std::vector<string> governmentNames;
std::vector<std::vector<unsigned>> routes;
std::atomic<bool> published=false;
unsigned installed=0;
std::mutex flagOverrideLock;
std::unordered_map<unsigned,fs::path> flagOverrides;
std::unordered_map<unsigned,std::string> flagOverrideInputs;
std::atomic<bool> dynamicReady{false};
std::atomic<unsigned> dynamicLayerIndex{0};
std::atomic<Ptr> dynamicAtlas{0};

fs::path locate(const fs::path& owner,const string& file){
    auto relative=flags::relativeAsset(wide(file));
    if(relative.empty()) return {};
    std::error_code ec;
    for(const fs::path& baseDir:{owner,root}){
        auto p=baseDir/relative;
        if(fs::is_regular_file(p,ec)) return p;
    }
    return {};
}

bool validImage(const fs::path& image){
    // Reject broken files before allocating a whole additional game atlas.
    using GetInfo=HRESULT(WINAPI*)(LPCWSTR,void*);
    auto getInfo=(GetInfo)GetProcAddress(GetModuleHandleW(L"d3dx9_41.dll"),"D3DXGetImageInfoFromFileW");
    struct ImageInfo {UINT width,height,depth,levels; D3DFORMAT format; D3DRESOURCETYPE type; int container;};
    ImageInfo info{};
    return getInfo && SUCCEEDED(getInfo(image.c_str(),&info)) &&
           info.width && info.height && info.type==D3DRTYPE_TEXTURE;
}

void planLayers(Ptr world,Ptr governments,unsigned count){
    layers.clear();
    routes.clear();
    dynamicReady.store(false,std::memory_order_release);
    dynamicAtlas.store(0,std::memory_order_release);
    {
        std::lock_guard lock(flagOverrideLock);
        flagOverrides.clear();
        flagOverrideInputs.clear();
    }
    resetCountryNameOverrides();
    applyPendingCountryOverrides(world);
    std::lock_guard lock(countryLock);
    installed=0;
    const unsigned size=at(world);
    routes.resize(size);
    if(!files.empty()){
        std::map<string,unsigned> governmentIds;
        governmentNames.assign(count,{});
        for(unsigned i=1;i<count;i++){
            Ptr gov=at(governments+i*4);
            if(!gov || at(gov+0x40)>=count) continue;
            const unsigned id=at(gov+0x40);
            governmentNames[id]=govName(gov);
            governmentIds[governmentNames[id]]=id;
        }
        for(unsigned i=1;i<size;i++){
            Ptr country=at(at(world+4)+i*4);
            if(!country) continue;
            string tag((const char*)(country+0x1c),3);
            auto key=tags.find(lower(tag));
            if(key==tags.end()) continue;
            auto item=files.find(key->second);
            if(item==files.end()) continue;
            auto& def=item->second;
            // Repeated declarations for the same pair: the last one takes precedence.
            std::map<unsigned,fs::path> choices;
            for(auto& r:def.rules){
                auto gov=governmentIds.find(r.government);
                if(gov==governmentIds.end() || gov->second>=count){
                    log("government_flag: %s unknown government '%s', using native flag",tag.c_str(),r.government.c_str());
                    continue;
                }
                auto image=locate(def.folder,r.file);
                if(image.empty() || !validImage(image)){
                    log("government_flag: %s / %s file missing or invalid '%s', using native flag",
                        tag.c_str(),r.government.c_str(),r.file.c_str());
                    image.clear();
                }
                choices[gov->second]=std::move(image);
            }
            std::map<fs::path,std::vector<unsigned>> images;
            for(auto& [id,image]:choices) if(!image.empty()) images[image].push_back(id);
            if(images.empty()) continue;
            routes[i].resize(count);
            // Countries share each layer. One tag using the same image for
            // several governments needs only one tile in that layer.
            size_t level=0;
            for(auto& [image,ids]:images){
                if(level==layers.size()) layers.emplace_back();
                layers[level++].push_back({i,tag,image,std::move(ids)});
            }
        }
    }
    const unsigned staticLayers=static_cast<unsigned>(layers.size());
    // One empty neutral-layout atlas is always appended for change_tag_flag.
    // It gives every country a private tile without overwriting native atlases.
    layers.emplace_back();
    dynamicLayerIndex.store(count+staticLayers,std::memory_order_release);
    log("government_flag: %zu country files, %u extra flag maps (+1 runtime override)",files.size(),staticLayers);
}

// The stock grid uses 1-based country IDs. Its cell width can differ from the
// source TGA width. Read the actual UVs and dimensions, including large mods.
bool tileRect(Ptr atlas,unsigned country,const D3DSURFACE_DESC& desc,RECT& dest){
    const auto rows=at(atlas+0x34),cols=at(atlas+0x38);
    if(!country || !rows || !cols || cols>desc.Width || rows>desc.Height) return false;
    unsigned row=(country-1)/cols, col=(country-1)%cols;
    if(row>=rows || !at(atlas+0x14)) return false;
    auto grid=at(atlas+0x14);
    if(row>=(at(atlas+0x18)-grid)/16) return false;
    Ptr first=at(grid+row*16);
    if(!first || col>=(at(grid+row*16+4)-first)/8) return false;
    auto uv=(const float*)(first+col*8);
    if(!(uv[0]>=0 && uv[0]<1 && uv[1]>=0 && uv[1]<1)) return false;
    LONG x=std::lround(uv[0]*desc.Width),y=std::lround(uv[1]*desc.Height);
    auto w=LONG(desc.Width/cols),h=LONG(desc.Height/rows);
    dest={x,y,x+w,y+h};
    return dest.right<=LONG(desc.Width) && dest.bottom<=LONG(desc.Height);
}

bool loadFlagTile(Ptr atlas,unsigned country,const fs::path& image){
    if(!atlas) return false;
    auto tex=at<IDirect3DTexture9*>(atlas);
    if(!tex) return false;
    using Load=HRESULT(WINAPI*)(IDirect3DSurface9*,const PALETTEENTRY*,const RECT*,LPCWSTR,const RECT*,DWORD,D3DCOLOR,void*);
    auto load=(Load)GetProcAddress(GetModuleHandleW(L"d3dx9_41.dll"),"D3DXLoadSurfaceFromFileW");
    ComPtr<IDirect3DSurface9> surface;
    D3DSURFACE_DESC desc{};
    if(!load || FAILED(tex->GetSurfaceLevel(0,&surface)) || FAILED(surface->GetDesc(&desc))) return false;
    RECT r{};
    if(!tileRect(atlas,country,desc,r)) return false;
    return SUCCEEDED(load(surface.Get(),nullptr,&r,image.c_str(),nullptr,3,0,nullptr));
}

void applyDynamicOverrides(Ptr atlas){
    if(!atlas) return;
    std::lock_guard lock(flagOverrideLock);
    for(auto& [country,image]:flagOverrides){
        if(!loadFlagTile(atlas,country,image))
            log("change_tag_flag: failed to restore flag for country %u from %ls",country,image.c_str());
    }
}

void populate(Ptr renderer,unsigned index,const Layer& layer){
    auto list=at(renderer+0x6bd6c);
    if(!list || (at(renderer+0x6bd70)-list)/4!=index+1) return;
    auto map=at(list+4*index);
    if(!map) return;
    auto tex=at<IDirect3DTexture9*>(map);
    if(!tex) return;
    // Never write to a shared native texture, even if a renderer deduplicates files.
    for(unsigned i=0;i<index;i++){
        auto earlier=at(list+4*i);
        if(earlier && at<IDirect3DTexture9*>(earlier)==tex) return;
    }
    using Load=HRESULT(WINAPI*)(IDirect3DSurface9*,const PALETTEENTRY*,const RECT*,LPCWSTR,const RECT*,DWORD,D3DCOLOR,void*);
    auto load=(Load)GetProcAddress(GetModuleHandleW(L"d3dx9_41.dll"),"D3DXLoadSurfaceFromFileW");
    ComPtr<IDirect3DSurface9> surface;
    D3DSURFACE_DESC desc{};
    if(!load || FAILED(tex->GetSurfaceLevel(0,&surface)) || FAILED(surface->GetDesc(&desc))) return;
    for(auto& tile:layer){
        RECT r{};
        if(!tileRect(map,tile.country,desc,r) ||
           FAILED(load(surface.Get(),nullptr,&r,tile.image.c_str(),nullptr,3,0,nullptr))){
            log("government_flag: %s failed to load %ls, using native flag",tile.tag.c_str(),tile.image.c_str());
            continue;
        }
        for(auto id:tile.governments){
            routes[tile.country][id]=index;
            ++installed;
            log("government_flag: %s / %s map=%u tile=(%ld,%ld) %ls",
                tile.tag.c_str(),governmentNames[id].c_str(),index,r.left,r.top,tile.image.c_str());
        }
    }
}
}

void inspectCountryFile(const fs::path& file,string_view text,Source& filtered){
    if(!_wcsicmp(file.parent_path().filename().c_str(),L"common")){
        auto parsed=flags::readTags(text);
        // Match the game's narrow filenames (UTF-8 or CP936) to the wide file open.
        for(auto& [tag,key]:parsed){
            auto u=wide(key);
            auto bytes=fs::path(u).u8string();
            key=flags::keyPath(string_view((const char*)bytes.data(),bytes.size()));
        }
        std::lock_guard lock(countryLock);
        tags=std::move(parsed);
        return;
    }
    auto data=flags::readCountry(text);
    filtered=std::move(data.cleaned);
    if(data.invalid) log("government_flag: %u malformed entries in %ls",data.invalid,file.c_str());
    auto key=pathKey(file);
    std::lock_guard lock(countryLock);
    if(data.rules.empty()) files.erase(key);
    else files[key]={file.parent_path().parent_path().parent_path(),std::move(data.rules)};
}

Ptr nextFlagLayer(Ptr renderer,unsigned next,unsigned nativeCount) noexcept{
    try{
        auto db=at(addr(0x131bd5c)),world=at(addr(0x12587e4));
        if(!db || !world || !renderer || !nativeCount) return 0;
        Ptr govs=at(db+12);
        if(!govs || nativeCount!=(at(db+16)-govs)/4) return 0;
        unsigned done=next-nativeCount;
        if(!done){
            published.store(false);
            planLayers(world,govs,nativeCount);
            if(layers.empty()) return 0;
        }else if(done<=layers.size()) populate(renderer,next-1,layers[done-1]);
        if(!layers.empty() && done==layers.size()){
            auto list=at(renderer+0x6bd6c);
            if(list && next<=(at(renderer+0x6bd70)-list)/4){
                Ptr atlas=at(list+(next-1)*4);
                dynamicAtlas.store(atlas,std::memory_order_release);
                dynamicReady.store(atlas!=0,std::memory_order_release);
                applyDynamicOverrides(atlas);
                log("change_tag_flag: runtime flag layer %u ready (atlas=%08X tex=%08X)",
                    next-1,static_cast<unsigned>(atlas),
                    atlas?static_cast<unsigned>(at<Ptr>(atlas)):0u);
            }
        }
        if(done<layers.size()){
            Ptr neutral=at(govs);
            if(!neutral || at(neutral+0x40)!=0 || at(neutral+0x70)!=0) return 0;
            return neutral;
        }
        layers.clear();
        published.store(installed>0);
        log("government_flag: %u overrides active",installed);
    }catch(...){log("government_flag: cannot prepare textures, using native flags");}
    return 0;
}

unsigned flagLayer(Ptr country,Ptr government) noexcept{
    if(!country) return 0;
    unsigned c=at(country+0x20);
    {
        std::lock_guard lock(flagOverrideLock);
        if(!flagOverrides.empty() && flagOverrides.find(c)!=flagOverrides.end() &&
           dynamicReady.load(std::memory_order_acquire))
            return dynamicLayerIndex.load(std::memory_order_acquire);
    }
    if(!published.load(std::memory_order_acquire) || !government) return 0;
    if(c>=routes.size() || routes[c].empty()) return 0;
    unsigned id=at(government+0x40);
    return id<routes[c].size()?routes[c][id]:0;
}

namespace flags {

bool setCountryFlagOverride(unsigned country,const std::string& file,
                            const std::vector<fs::path>& roots,std::string& error){
    if(!country){
        error="country index is invalid";
        return false;
    }
    auto relative=flags::relativeAsset(wide(file));
    if(relative.empty()){
        error="invalid flag path '"+file+"'";
        return false;
    }
    fs::path image;
    std::error_code ec;
    for(const auto& baseDir:roots){
        if(baseDir.empty()) continue;
        auto candidate=baseDir/relative;
        if(fs::is_regular_file(candidate,ec)){
            image=candidate;
            break;
        }
    }
    if(image.empty()){
        error="flag file not found '"+file+"'";
        return false;
    }
    if(!validImage(image)){
        error="invalid flag image '"+file+"'";
        return false;
    }
    std::lock_guard lock(flagOverrideLock);
    Ptr atlas=dynamicAtlas.load(std::memory_order_acquire);
    if(dynamicReady.load(std::memory_order_acquire) && atlas &&
       !loadFlagTile(atlas,country,image)){
        error="failed to load flag image '"+file+"'";
        return false;
    }
    flagOverrides[country]=image;
    flagOverrideInputs[country]=file;
    return true;
}

bool clearCountryFlagOverride(unsigned country){
    std::lock_guard lock(flagOverrideLock);
    flagOverrides.erase(country);
    flagOverrideInputs.erase(country);
    return true;
}

std::vector<std::pair<unsigned,std::string>> flagOverrideInputSnapshot(){
    std::lock_guard lock(flagOverrideLock);
    std::vector<std::pair<unsigned,std::string>> result;
    result.reserve(flagOverrides.size());
    for(auto& [country,image]:flagOverrides){
        auto it=flagOverrideInputs.find(country);
        if(it!=flagOverrideInputs.end()) result.emplace_back(country,it->second);
    }
    return result;
}

} // namespace flags
}
