#include "v2.h"
#include "dynamic_names.h"
#include "dynamic_map_labels.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <atomic>

namespace v2 {
namespace {

// Native name getters (all are thiscall: ECX = object, stack = out std::string*,
// ret 4). The province getter is patched at its entry; the region/state getters
// are replaced in their vtables so the untouched originals can still be called
// as the fallback.
constexpr Ptr kProvinceNameAddress = 0x4AAF90;
constexpr Ptr kProvinceVtable = 0xDFD280;
constexpr Ptr kProvinceMapVtable = 0xDFD310;
constexpr Ptr kRegionVtable = 0xDFD5E0;
constexpr Ptr kRegionNameSlot = 0x18;   // slot 6
constexpr Ptr kRegionNameAddress = 0x4CAD30;
constexpr Ptr kStateVtable = 0xDFD78C;
constexpr Ptr kStateNameSlot = 0x20;    // slot 8
constexpr Ptr kStateNameAddress = 0x4CECE0;

constexpr Ptr kStringAssignAddress = 0x409350;
constexpr Ptr kGameStateGlobal = 0x12588E8;
constexpr Ptr kWorldGlobal = 0x12587E4;
constexpr Ptr kLocaliseAddress = 0x9A8EE0;
constexpr Ptr kRenderAddress = 0x9A9880;
constexpr Ptr kSettingsAddress = 0x475500;
constexpr Ptr kLocManagerAddress = 0x9AD510;
constexpr Ptr kLocExistsAddress = 0x9AD9D0;

constexpr Ptr kMapFromGameStateOffset = 0xB24;
constexpr Ptr kMapLabelDataOffset = 0x20BC;
constexpr Ptr kCountryVtable = 0xDFFACC;
constexpr Ptr kCultureVtable = 0xDFFFE4;

constexpr Ptr kCountryCultureOffset = 0xE64;
constexpr Ptr kCultureKeyOffset = 0x18;
constexpr Ptr kProvinceOwnerOffset = 0x12C;
constexpr Ptr kProvinceIdOffset = 0x58;
constexpr Ptr kProvinceTemplateOffset = 0x5C;
constexpr Ptr kProvinceTemplateNameOffset = 0xE4;
constexpr Ptr kProvinceStateOffset = 0x188;
constexpr Ptr kStateOwnerOffset = 0x5C;
constexpr Ptr kStateRegionOffset = 0x250;
constexpr Ptr kRegionKeyOffset = 0x18;
constexpr Ptr kRegionProvinceListOffset = 0x8;

constexpr uint64_t kMissRetryMs = 5000;
constexpr unsigned kMaxProvinceId = 8192;
constexpr uint64_t kMapScanIntervalMs = 500;
constexpr uint64_t kMapScanWarmupMs = 1500;

using GetterFn = void* (__thiscall*)(void*, void*);
using StringAssignFn = void* (__thiscall*)(void*, const char*, size_t);
using LocaliseFn = void* (__stdcall*)(void*, const std::string*);
using SettingsFn = void* (__cdecl*)();
using LocManagerFn = void* (__cdecl*)();

GetterFn g_originalRegionName = nullptr;
GetterFn g_originalStateName = nullptr;
LocaliseFn g_localise = nullptr;
SettingsFn g_settings = nullptr;
LocManagerFn g_locManager = nullptr;
bool g_installed = false;

struct EntityCache {
    Ptr object = 0;
    Ptr culture = 0;
    Ptr region = 0;
    bool checked = false;
    bool dynamic = false;
    uint64_t missTick = 0;
    std::string regionKey;
    std::string name;
};

struct KeyCache {
    bool found = false;
    uint64_t missTick = 0;
    std::string name;
};

std::vector<EntityCache> g_provinceCache;
std::unordered_map<Ptr, EntityCache> g_stateCache;
std::unordered_map<Ptr, EntityCache> g_regionCache;
std::unordered_map<std::string, KeyCache> g_keyCache;
std::vector<EntityCache> g_countryCulture;
Ptr g_world = 0;

using MapBaseFn = Ptr (__thiscall*)(void*);
using RebuildLabelsFn = void (__stdcall*)(Ptr);

// The native template stays authoritative for saves and player renames.
// Only labels that we overrode may ever need a fallback write.
std::vector<map_labels::State> g_dynamicLabels;
Ptr g_mapBase = 0;
uint64_t g_lastMapScan = 0;
uint64_t g_mapWarmupStart = 0;
uint64_t g_languageSignature = 0;
bool g_languageReady = false;


std::string readOldString(Ptr stringObject) {
    if (!stringObject) return {};
    uint32_t size = at<uint32_t>(stringObject + 0x10);
    uint32_t capacity = at<uint32_t>(stringObject + 0x14);
    if (!size || size > 0x1000 || capacity < size) return {};
    Ptr data = capacity >= 0x10 ? at<Ptr>(stringObject) : stringObject;
    if (!data) return {};
    std::string result(size, '\0');
    std::memcpy(result.data(), reinterpret_cast<const void*>(data), size);
    return result;
}

void assignOut(Ptr out, const std::string& text) {
    if (!out) return;
    // Native getters are passed a fresh/uninitialised old-layout std::string
    // and initialise it themselves before copying. Our override path skips the
    // native getter, so produce the same default SSO state first; 0x409350
    // reads the destination's size/capacity fields.
    *reinterpret_cast<uint32_t*>(out + 0x10) = 0;
    *reinterpret_cast<uint32_t*>(out + 0x14) = 0x0F;
    *reinterpret_cast<unsigned char*>(out) = 0;
    if (auto assign = reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress)))
        assign(reinterpret_cast<void*>(out), text.data(), text.size());
}

std::string readProvinceTemplateName(Ptr province) {
    if (!province) return {};
    Ptr tmpl = at<Ptr>(province + kProvinceTemplateOffset);
    if (!tmpl) return {};
    return readOldString(tmpl + kProvinceTemplateNameOffset);
}

// ---- localisation helpers (same ABI as subunit.cpp) -----------------------

__declspec(naked) void* __stdcall renderKeyThunk(void*, void*, const void*, void*) {
    __asm {
        push esi
        mov ecx, dword ptr [esp+8]
        mov esi, dword ptr [esp+12]
        mov edx, dword ptr [esp+16]
        mov eax, dword ptr [esp+20]
        push dword ptr [edx+12]
        push dword ptr [edx+8]
        push dword ptr [edx+4]
        push dword ptr [edx]
        call eax
        pop esi
        ret 16
    }
}

__declspec(naked) const char* __stdcall localisationExistsThunk(void*, const char*, void*) {
    __asm {
        mov edx, dword ptr [esp+8]
        mov eax, dword ptr [esp+12]
        push dword ptr [esp+4]
        call eax
        ret 12
    }
}

bool localisationExists(const std::string& key) {
    if (!g_locManager) return false;
    void* loc = g_locManager();
    if (!loc) return false;
    return localisationExistsThunk(loc, key.c_str(),
                                   reinterpret_cast<void*>(addr(kLocExistsAddress))) != nullptr;
}

bool renderLocalisation(const std::string& key, std::string& out) {
    if (!g_localise || !g_settings || !g_locManager) return false;
    if (!localisationExists(key)) return false;
    alignas(16) unsigned char localised[0x40]{};
    g_localise(localised, &key);
    const uint32_t* entry = reinterpret_cast<const uint32_t*>(localised);
    if (entry[0] < 0x10000) return false;
    void* settings = g_settings();
    if (!settings) return false;
    uint32_t language[4]{};
    std::memcpy(language, static_cast<const char*>(settings) + 0x6c, sizeof(language));
    alignas(8) unsigned char rendered[0x20]{};
    *reinterpret_cast<uint32_t*>(rendered + 0x10) = 0;
    *reinterpret_cast<uint32_t*>(rendered + 0x14) = 0x0F;
    renderKeyThunk(localised, rendered, language, reinterpret_cast<void*>(addr(kRenderAddress)));
    uint32_t size = *reinterpret_cast<const uint32_t*>(rendered + 0x10);
    uint32_t capacity = *reinterpret_cast<const uint32_t*>(rendered + 0x14);
    const char* data = capacity >= 0x10 ? *reinterpret_cast<const char* const*>(rendered)
                                       : reinterpret_cast<const char*>(rendered);
    std::string text;
    if (size > 0x1000) {
        if (capacity >= 0x10 && data) {
            if (auto release = reinterpret_cast<void (__cdecl*)(void*)>(addr(0xAAE91B)))
                release(const_cast<char*>(data));
        }
        return false;
    }
    if (data && size) text.assign(data, size);
    if (capacity >= 0x10 && data) {
        if (auto release = reinterpret_cast<void (__cdecl*)(void*)>(addr(0xAAE91B)))
            release(const_cast<char*>(data));
    }
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    bool blank = true;
    for (char c : text) {
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
            blank = false;
            break;
        }
    }
    if (blank || text == "*") return false;
    out = std::move(text);
    return true;
}

bool lookupDynamicKey(const std::string& key, std::string& out) {
    uint64_t now = GetTickCount64();
    auto it = g_keyCache.find(key);
    if (it != g_keyCache.end()) {
        if (it->second.found) {
            out = it->second.name;
            return true;
        }
        if (now - it->second.missTick < kMissRetryMs) return false;
    }
    std::string name;
    bool ok = renderLocalisation(key, name);
    KeyCache& entry = g_keyCache[key];
    entry.found = ok;
    if (ok) {
        entry.name = name;
        entry.missTick = 0;
        out = std::move(name);
        return true;
    }
    entry.name.clear();
    entry.missTick = now;
    return false;
}

// ---- owner / primary culture ---------------------------------------------

bool countryCulture(uint32_t countryIndex, Ptr& culturePtr, std::string& cultureKey) {
    Ptr world = at<Ptr>(addr(kWorldGlobal));
    if (!world) return false;
    if (world != g_world) {
        g_world = world;
        g_countryCulture.clear();
    }
    Ptr countries = at<Ptr>(world + 4);
    uint32_t count = at<uint32_t>(world);
    if (!countries || countryIndex == 0 || countryIndex >= count || countryIndex >= 4096) return false;
    if (g_countryCulture.size() != count) g_countryCulture.resize(count);
    Ptr country = at<Ptr>(countries + countryIndex * 4);
    if (!country || at<Ptr>(country) != addr(kCountryVtable)) return false;
    Ptr culture = at<Ptr>(country + kCountryCultureOffset);
    EntityCache& cache = g_countryCulture[countryIndex];
    if (cache.object == country && cache.culture == culture && cache.checked) {
        if (!culture || cache.name.empty()) return false;
        culturePtr = culture;
        cultureKey = cache.name;
        return true;
    }
    cache = EntityCache{};
    cache.object = country;
    cache.culture = culture;
    cache.checked = true;
    if (!culture || at<Ptr>(culture) != addr(kCultureVtable)) return false;
    char tag[4]{0, 0, 0, 0};
    for (int i = 0; i < 3; ++i) tag[i] = static_cast<char>(at<uint8_t>(country + 0x1C + i));
    if (std::memcmp(tag, "REB", 3) == 0 || std::memcmp(tag, "---", 3) == 0 ||
        std::memcmp(tag, "\0\0\0", 3) == 0) {
        return false;
    }
    std::string key = readOldString(culture + kCultureKeyOffset);
    if (key.empty() || key.size() > 64 || key == "noculture") return false;
    for (char c : key) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    cache.name = std::move(key);
    culturePtr = culture;
    cultureKey = cache.name;
    return true;
}

Ptr provinceByPid(uint32_t pid) {
    Ptr gameState = at<Ptr>(addr(kGameStateGlobal));
    if (!gameState) return 0;
    Ptr provinces = at<Ptr>(gameState + 0xACC);
    Ptr end = at<Ptr>(gameState + 0xAD0);
    if (!provinces || !end || end <= provinces) return 0;
    uint32_t count = static_cast<uint32_t>((end - provinces) / 4);
    if (pid >= count) return 0;
    return at<Ptr>(provinces + pid * 4);
}

bool regionOwnerCulture(Ptr region, Ptr& culturePtr, std::string& cultureKey) {
    if (!region) return false;
    Ptr list = at<Ptr>(region + kRegionProvinceListOffset);
    if (!list) return false;
    uint32_t pid = at<uint32_t>(list);
    Ptr province = provinceByPid(pid);
    if (!province) return false;
    Ptr state = at<Ptr>(province + kProvinceStateOffset);
    if (state && at<Ptr>(state) == addr(0xDFD78C)) {
        uint32_t owner = at<uint32_t>(state + kStateOwnerOffset);
        if (countryCulture(owner, culturePtr, cultureKey)) return true;
    }
    uint32_t owner = at<uint32_t>(province + kProvinceOwnerOffset);
    return countryCulture(owner, culturePtr, cultureKey);
}

// ---- per-entity resolution ------------------------------------------------

bool resolveProvinceDynamic(Ptr province, std::string& out) {
    if (!g_installed || !province) return false;
    uint32_t pid = at<uint32_t>(province + kProvinceIdOffset);
    if (pid == 0 || pid >= kMaxProvinceId) return false;
    uint32_t owner = at<uint32_t>(province + kProvinceOwnerOffset);
    Ptr culture = 0;
    std::string cultureKey;
    bool hasCulture = countryCulture(owner, culture, cultureKey);
    Ptr cultureId = hasCulture ? culture : 0;
    if (g_provinceCache.size() <= pid) g_provinceCache.resize(pid + 1);
    EntityCache& cache = g_provinceCache[pid];
    if (cache.object != province) cache = EntityCache{};
    cache.object = province;
    uint64_t now = GetTickCount64();
    if (cache.checked && cache.culture == cultureId) {
        if (cache.dynamic) {
            out = cache.name;
            return true;
        }
        if (!hasCulture || now - cache.missTick < kMissRetryMs) return false;
    }
    cache.checked = true;
    cache.culture = cultureId;
    cache.dynamic = false;
    cache.name.clear();
    cache.missTick = 0;
    if (!hasCulture) return false;
    std::string key = cultureKey + "_" + std::to_string(pid);
    std::string name;
    if (!lookupDynamicKey(key, name)) {
        cache.missTick = now;
        return false;
    }
    cache.dynamic = true;
    cache.name = name;
    out = std::move(name);
    static std::atomic<unsigned> logs{0};
    if (logs.fetch_add(1) < 256)
        log("dynamic_names: province %u -> '%s' (owner culture %s)", pid, out.c_str(),
            cultureKey.c_str());
    return true;
}

bool resolveStateDynamic(Ptr state, std::string& out) {
    if (!g_installed || !state) return false;
    Ptr region = at<Ptr>(state + kStateRegionOffset);
    if (!region) return false;
    uint32_t owner = at<uint32_t>(state + kStateOwnerOffset);
    Ptr culture = 0;
    std::string cultureKey;
    bool hasCulture = countryCulture(owner, culture, cultureKey);
    Ptr cultureId = hasCulture ? culture : 0;
    EntityCache& cache = g_stateCache[state];
    if (cache.object != state) cache = EntityCache{};
    cache.object = state;
    if (cache.region != region || cache.regionKey.empty()) {
        cache.checked = false;
        cache.region = region;
        cache.regionKey = readOldString(region + kRegionKeyOffset);
    }
    uint64_t now = GetTickCount64();
    if (cache.checked && cache.culture == cultureId) {
        if (cache.dynamic) {
            out = cache.name;
            return true;
        }
        if (!hasCulture || now - cache.missTick < kMissRetryMs) return false;
    }
    cache.checked = true;
    cache.culture = cultureId;
    cache.dynamic = false;
    cache.name.clear();
    cache.missTick = 0;
    if (!hasCulture || cache.regionKey.empty()) return false;
    std::string key = cultureKey + "_" + cache.regionKey;
    std::string name;
    if (!lookupDynamicKey(key, name)) {
        cache.missTick = now;
        return false;
    }
    cache.dynamic = true;
    cache.name = name;
    out = std::move(name);
    static std::atomic<unsigned> logs{0};
    if (logs.fetch_add(1) < 256)
        log("dynamic_names: state '%s' -> '%s' (owner culture %s)", cache.regionKey.c_str(),
            out.c_str(), cultureKey.c_str());
    return true;
}

bool resolveRegionDynamic(Ptr region, std::string& out) {
    if (!g_installed || !region) return false;
    Ptr culture = 0;
    std::string cultureKey;
    bool hasCulture = regionOwnerCulture(region, culture, cultureKey);
    Ptr cultureId = hasCulture ? culture : 0;
    EntityCache& cache = g_regionCache[region];
    if (cache.object != region) cache = EntityCache{};
    cache.object = region;
    if (cache.regionKey.empty()) cache.regionKey = readOldString(region + kRegionKeyOffset);
    uint64_t now = GetTickCount64();
    if (cache.checked && cache.culture == cultureId) {
        if (cache.dynamic) {
            out = cache.name;
            return true;
        }
        if (!hasCulture || now - cache.missTick < kMissRetryMs) return false;
    }
    cache.checked = true;
    cache.culture = cultureId;
    cache.dynamic = false;
    cache.name.clear();
    cache.missTick = 0;
    if (!hasCulture || cache.regionKey.empty()) return false;
    std::string key = cultureKey + "_" + cache.regionKey;
    std::string name;
    if (!lookupDynamicKey(key, name)) {
        cache.missTick = now;
        return false;
    }
    cache.dynamic = true;
    cache.name = name;
    out = std::move(name);
    static std::atomic<unsigned> logs{0};
    if (logs.fetch_add(1) < 128)
        log("dynamic_names: region '%s' -> '%s' (owner culture %s)", cache.regionKey.c_str(),
            out.c_str(), cultureKey.c_str());
    return true;
}

// ---- hooks ----------------------------------------------------------------

// Province getter: ECX=province, out old std::string* on stack, ret 4.
// Installed at the function entry, so direct callers and both province vtables
// (CProvince / CMapProvince) are covered, including the +8 secondary thunk.
Ptr __fastcall provinceNameHook(Ptr self, Ptr /*unused*/, Ptr out) {
    try {
        if (!self || !out) return out;
        std::string name;
        if (resolveProvinceDynamic(self, name)) {
            assignOut(out, name);
            return out;
        }
        assignOut(out, readProvinceTemplateName(self));
    } catch (...) {}
    return out;
}

// Region/state getters are virtual; the wrapper calls the untouched original
// and overrides only when a culture-specific key resolves.
Ptr __fastcall regionNameHook(Ptr self, Ptr /*unused*/, Ptr out) {
    try {
        if (!self || !out) return out;
        std::string name;
        if (resolveRegionDynamic(self, name)) {
            assignOut(out, name);
            return out;
        }
        if (g_originalRegionName) g_originalRegionName(reinterpret_cast<void*>(self),
                                                       reinterpret_cast<void*>(out));
    } catch (...) {}
    return out;
}

Ptr __fastcall stateNameHook(Ptr self, Ptr /*unused*/, Ptr out) {
    try {
        if (!self || !out) return out;
        std::string name;
        if (resolveStateDynamic(self, name)) {
            assignOut(out, name);
            return out;
        }
        if (g_originalStateName) g_originalStateName(reinterpret_cast<void*>(self),
                                                     reinterpret_cast<void*>(out));
    } catch (...) {}
    return out;
}

bool validPrologue(Ptr address) {
    const unsigned char expected[3] = {0x55, 0x8B, 0xEC};
    for (size_t i = 0; i < sizeof(expected); ++i) {
        if (at<uint8_t>(address + i) != expected[i]) return false;
    }
    return true;
}

uint64_t currentLanguageSignature() {
    uint64_t signature = 0;
    if (g_settings) {
        if (void* settings = g_settings()) {
            for (int i = 0; i < 4; ++i) {
                signature = signature * 1315423911ULL ^ at<uint32_t>(reinterpret_cast<Ptr>(settings) + 0x6C + i * 4);
            }
        }
    }
    if (g_locManager) signature ^= static_cast<uint64_t>(reinterpret_cast<Ptr>(g_locManager()));
    return signature;
}

void ensureLocaleFresh() {
    if (!g_installed || !g_settings || !g_locManager) return;
    uint64_t signature = currentLanguageSignature();
    if (g_languageReady && signature != g_languageSignature) {
        log("dynamic_names: localisation/language changed; clearing name caches");
        g_provinceCache.clear();
        g_stateCache.clear();
        g_regionCache.clear();
        g_keyCache.clear();
        g_countryCulture.clear();
    }
    g_languageSignature = signature;
    g_languageReady = true;
}

} // namespace

Ptr currentMapBase() {
    const Ptr gs = at<Ptr>(addr(kGameStateGlobal));
    const Ptr map = gs ? at<Ptr>(gs + kMapFromGameStateOffset) : 0;
    if (!map) return 0;
    Ptr vtable = at<Ptr>(map);
    if (!vtable) return 0;
    Ptr getBase = at<Ptr>(vtable + 0x38);
    if (!getBase) return 0;
    auto call = reinterpret_cast<MapBaseFn>(getBase);
    return call(reinterpret_cast<void*>(map));
}

namespace {
void scanMapLabels() {
    const Ptr gs = at<Ptr>(addr(kGameStateGlobal));
    const Ptr mapBase = currentMapBase();
    if (mapBase != g_mapBase) {
        g_mapBase = mapBase;
        g_dynamicLabels.clear();
        g_mapWarmupStart = GetTickCount64();
    }
    if (!mapBase || GetTickCount64() - g_mapWarmupStart < kMapScanWarmupMs) return;
    const Ptr provinces = at<Ptr>(gs + 0xACC);
    const Ptr end = at<Ptr>(gs + 0xAD0);
    if (!provinces || end <= provinces || (end - provinces) % sizeof(Ptr)) return;
    const unsigned count = (end - provinces) / sizeof(Ptr);
    if (count > 16384) return;

    const Ptr labels = mapBase + kMapLabelDataOffset;
    if (!at<Ptr>(labels + 0x18)) return; // native label font still loading
    auto provinceFor = [provinces](unsigned pid) -> Ptr {
        const Ptr province = at<Ptr>(provinces + pid * sizeof(Ptr));
        return province && at<unsigned>(province + kProvinceIdOffset) == pid ? province : 0;
    };
    const unsigned refreshed = map_labels::refresh(labels, count, g_dynamicLabels,
        [&](unsigned pid, std::string& name) { return resolveProvinceDynamic(provinceFor(pid), name); },
        [&](unsigned pid) { return readProvinceTemplateName(provinceFor(pid)); },
        reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress)),
        reinterpret_cast<RebuildLabelsFn>(addr(map_labels::kRebuildVisible)));
    if (refreshed) log("dynamic_names: map labels refreshed=%u (base=%08X)", refreshed, mapBase);
}

} // namespace

void installDynamicNames() {
    Ptr provinceGetter = addr(kProvinceNameAddress);
    Ptr regionGetterSlot = addr(kRegionVtable) + kRegionNameSlot;
    Ptr stateGetterSlot = addr(kStateVtable) + kStateNameSlot;
    if (!validPrologue(provinceGetter) || !validPrologue(addr(kLocaliseAddress)) ||
        !validPrologue(addr(map_labels::kRebuildVisible)) ||
        !validPrologue(addr(kRenderAddress)) || !validPrologue(addr(kSettingsAddress)) ||
        !validPrologue(addr(kLocManagerAddress)) || !validPrologue(addr(kLocExistsAddress))) {
        log("dynamic_names: helper validation failed; dynamic names disabled");
        return;
    }
    if (at<Ptr>(regionGetterSlot) != addr(kRegionNameAddress) ||
        at<Ptr>(stateGetterSlot) != addr(kStateNameAddress)) {
        log("dynamic_names: name getter layout mismatch; dynamic names disabled");
        return;
    }
    g_localise = reinterpret_cast<LocaliseFn>(addr(kLocaliseAddress));
    g_settings = reinterpret_cast<SettingsFn>(addr(kSettingsAddress));
    g_locManager = reinterpret_cast<LocManagerFn>(addr(kLocManagerAddress));
    g_originalRegionName = reinterpret_cast<GetterFn>(at<Ptr>(regionGetterSlot));
    g_originalStateName = reinterpret_cast<GetterFn>(at<Ptr>(stateGetterSlot));

    Ptr regionHook = reinterpret_cast<Ptr>(&regionNameHook);
    Ptr stateHook = reinterpret_cast<Ptr>(&stateNameHook);
    if (!patch(reinterpret_cast<void*>(regionGetterSlot), &regionHook, sizeof(regionHook)) ||
        !patch(reinterpret_cast<void*>(stateGetterSlot), &stateHook, sizeof(stateHook))) {
        log("dynamic_names: failed to install region/state name hooks");
        return;
    }

    unsigned char code[5]{0xE9, 0, 0, 0, 0};
    int32_t rel = static_cast<int32_t>(reinterpret_cast<Ptr>(&provinceNameHook) - provinceGetter - 5);
    std::memcpy(code + 1, &rel, sizeof(rel));
    if (!patch(reinterpret_cast<void*>(provinceGetter), code, sizeof(code))) {
        log("dynamic_names: failed to install province name hook");
        return;
    }

    g_provinceCache.reserve(kMaxProvinceId);
    g_stateCache.reserve(1024);
    g_regionCache.reserve(1024);
    g_keyCache.reserve(512);
    g_installed = true;
    log("dynamic_names: hooks ready (province getter, region slot6, state slot8; map label refresh; keys <culture>_<provinceID>/<culture>_<regionKey>; CSV keys start on line 2)");
}

void dynamicNamesFrame() {
    if (!g_installed) return;
    uint64_t now = GetTickCount64();
    if (now - g_lastMapScan < kMapScanIntervalMs) return;
    g_lastMapScan = now;
    ensureLocaleFresh();
    scanMapLabels();
}

std::string dynamicRegionNameForState(void* state) {
    std::string name;
    if (!state) return name;
    if (resolveStateDynamic(reinterpret_cast<Ptr>(state), name)) return name;
    return {};
}

std::string dynamicProvinceNameForPid(unsigned provinceId) {
    std::string name;
    if (!g_installed) return name;
    Ptr province = provinceByPid(provinceId);
    if (!province) return name;
    if (resolveProvinceDynamic(province, name)) return name;
    return {};
}

} // namespace v2
