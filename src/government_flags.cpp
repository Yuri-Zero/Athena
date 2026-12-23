#include "v2.h"
#include "government_flags.h"
#include <wrl/client.h>
#include <cmath>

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
    std::map<string,unsigned> governmentIds;
    installed=0;
    std::lock_guard lock(countryLock);
    if(files.empty()) return;
    governmentNames.assign(count,{});
    for(unsigned i=1;i<count;i++){
        Ptr gov=at(governments+i*4);
        if(!gov || at(gov+0x40)>=count) continue;
        const unsigned id=at(gov+0x40);
        governmentNames[id]=govName(gov);
        governmentIds[governmentNames[id]]=id;
    }
    const unsigned size=at(world);
    routes.resize(size);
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
    log("government_flag: %zu country files, %zu extra flag maps",files.size(),layers.size());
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
    if(!published.load(std::memory_order_acquire) || !government) return 0;
    unsigned c=at(country+0x20);
    if(c>=routes.size() || routes[c].empty()) return 0;
    unsigned id=at(government+0x40);
    return id<routes[c].size()?routes[c][id]:0;
}
}
