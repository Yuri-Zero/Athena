#include "v2.h"
#include "build_factory_state.h"
#include "ruling_party.h"
#include "dynamic_names.h"
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>
#include <unordered_map>
#include <atomic>

// Globals referenced from the small naked assembly hooks below.
extern "C" {
uintptr_t g_bf_lookup_building = 0;
uintptr_t g_bf_format_description = 0;
uintptr_t g_bf_desc_template = 0;
uintptr_t g_bf_desc_bld_key = 0;
uintptr_t g_bf_desc_provs_key = 0;
uintptr_t g_pb_check_fn = 0;
uintptr_t g_pb_level_fn = 0;
uintptr_t g_pb_check_country = 0;
uintptr_t g_pb_check_province = 0;
uintptr_t g_pb_check_building = 0;
uint32_t g_pb_check_tech = 0;
uint32_t g_pb_check_cap = 0;
uintptr_t g_pb_level_building = 0;
uintptr_t g_pb_level_province = 0;
uint32_t g_pb_level_value = 0;
uint32_t g_pb_level_update = 1;
void* g_build_effect_creator = nullptr;
}

namespace v2 {
namespace {
using Ptr = uintptr_t;

constexpr Ptr kCNewsVtable = 0xE2C79C;
constexpr Ptr kCNewsDescribeAddress = 0x88FC70;
constexpr Ptr kBlockReaderAddress = 0x9A2A90;
constexpr Ptr kProxyKeywordId = 0x9DF;       // clear_news_flag carrier
constexpr Ptr kBuildFactoryKeywordId = 0x988; // build_factory_in_capital_state
constexpr Ptr kBuildingManagerGlobal = 0x125CE80;
constexpr Ptr kGameStateGlobal = 0x12588E8;
constexpr Ptr kWorldGlobal = 0x12587E4;
constexpr Ptr kRegionManagerGlobal = 0x125870C;
constexpr Ptr kLookupBuildingAddress = 0x4DC420;
constexpr Ptr kProductionCheckAddress = 0x4DD3A0;
constexpr Ptr kBuildHelperAddress = 0x52C6B0;
constexpr Ptr kProvinceBuildCheckAddress = 0x511EF0;
constexpr Ptr kProvinceLevelSetAddress = 0x4B6120;
constexpr Ptr kFormatDescriptionAddress = 0x43EC10;
constexpr Ptr kStringAssignAddress = 0x409350;
constexpr Ptr kAllocAddress = 0xAAE9AF;
constexpr Ptr kFreeAddress = 0xAAE91B;
constexpr Ptr kDescriptionTemplateAddress = 0xE2A7EC; // EFFECT_BUILD_IN_CAPITAL_DESC
constexpr Ptr kDescriptionBldKeyAddress = 0xE2A7E8;    // "BLD"
constexpr Ptr kDescriptionProvsKeyAddress = 0xE2A7E0;  // "PROVS"
constexpr Ptr kStateVtable = 0xDFD78C;
constexpr Ptr kRegionKeyOffset = 0x18;
constexpr Ptr kRegionProvinceHeadOffset = 0x8;
constexpr Ptr kCountryStateHeadOffset = 0xE44;
constexpr Ptr kCountryStateCountOffset = 0xE4C;
constexpr Ptr kProvinceStateOffset = 0x188;
constexpr Ptr kProvinceOwnerIndexOffset = 0x12C;
constexpr Ptr kProvinceBuildingVectorBegin = 0x118;
constexpr Ptr kProvinceBuildingVectorEnd = 0x11C;
constexpr Ptr kProvinceBuildingDefOffset = 0x18;
constexpr Ptr kProvinceBuildingLevelOffset = 0x20;
constexpr Ptr kStateOwnerIndexOffset = 0x5C;
constexpr Ptr kStateRegionOffset = 0x250;
constexpr Ptr kStateCapitalProvinceOffset = 0x268;
constexpr Ptr kStateProvinceVectorBegin = 0x48;
constexpr Ptr kStateProvinceVectorEnd = 0x4C;
constexpr Ptr kCountryIndexOffset = 0x20;
constexpr Ptr kCountryCivilizedFlagOffset = 0x12D0;
constexpr Ptr kCountryTechnologyOffset = 0xBCC;

using BlockReadFn = void (__thiscall*)(void*, void*);
using StringAssignFn = void* (__thiscall*)(void*, const char*, size_t);
using StringMethodFn = void* (__thiscall*)(void*, void*);
using ProdCheckFn = bool (__fastcall*)(void*);
using BuildHelperFn = void (__stdcall*)(void*, void*, void*);
using FreeFn = void (__cdecl*)(void*);

struct TempString {
    alignas(8) unsigned char data[0x20]{};
    TempString() {
        *reinterpret_cast<uint32_t*>(data + 0x10) = 0;
        *reinterpret_cast<uint32_t*>(data + 0x14) = 0x0F;
        data[0] = 0;
    }
    ~TempString() {
        uint32_t capacity = *reinterpret_cast<uint32_t*>(data + 0x14);
        if (capacity >= 0x10) {
            Ptr p = *reinterpret_cast<Ptr*>(data);
            if (p) {
                if (auto release = reinterpret_cast<FreeFn>(addr(kFreeAddress))) release(reinterpret_cast<void*>(p));
            }
        }
    }
    Ptr ptr() { return reinterpret_cast<Ptr>(data); }
};

struct BuildSpec {
    std::string factoryType;
    std::string stateRaw;
    bool badBlock = false;
    bool seenFactory = false;
    bool seenState = false;
};

struct TargetState {
    Ptr state = 0;
    Ptr region = 0;
    Ptr province = 0;       // representative province for description (state capital)
    Ptr exactProvince = 0;  // numeric input: exact province for province buildings
    uint32_t inputProvince = 0;
    uint32_t ownerIndex = 0;
    bool numericInput = false;
    std::string regionKey;
    std::string error;
};

std::vector<BuildSpec> g_specs;
alignas(8) Ptr buildVtable[15]{};
bool buildCloneReady = false;
Ptr originalCNewsDescribe = 0;

Ptr __stdcall lookupBuildingThunk(Ptr, Ptr);
void __cdecl formatBuildDescription(void*, void*, void*);
bool __cdecl provinceBuildCheckThunk();
void __cdecl provinceLevelSetThunk();

std::unordered_map<std::string, Ptr> g_regionByName;
std::unordered_map<Ptr, std::string> g_regionNameByPtr;
bool g_regionsLoaded = false;

std::string trim(const std::string& s) {
    size_t begin = 0, end = s.size();
    while (begin < end && (s[begin] == ' ' || s[begin] == '\t' || s[begin] == '\r' || s[begin] == '\n')) ++begin;
    while (end > begin && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) --end;
    return s.substr(begin, end - begin);
}

std::string upper(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - ('a' - 'A'));
    }
    return s;
}

bool equalNoCase(const char* a, const char* b) {
    if (!a || !b) return false;
    for (; *a && *b; ++a, ++b) {
        char ca = *a, cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb + ('a' - 'A'));
        if (ca != cb) return false;
    }
    return *a == 0 && *b == 0;
}

bool isDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    return true;
}

std::string readCString(Ptr address, size_t maxLength = 256) {
    std::string result;
    if (!address) return result;
    for (size_t i = 0; i < maxLength; ++i) {
        char c = static_cast<char>(at<uint8_t>(address + i));
        if (!c) break;
        result.push_back(c);
    }
    return result;
}

std::string readGameString(Ptr object, Ptr offset) {
    if (!object) return {};
    Ptr s = object + offset;
    uint32_t size = at<uint32_t>(s + 0x10);
    uint32_t capacity = at<uint32_t>(s + 0x14);
    if (!size || size > 0x1000 || capacity < size) return {};
    Ptr data = capacity >= 0x10 ? at<Ptr>(s) : s;
    if (!data) return {};
    std::string result;
    result.reserve(size);
    for (uint32_t i = 0; i < size; ++i) result.push_back(static_cast<char>(at<uint8_t>(data + i)));
    return result;
}

bool nameEquals(Ptr node, const char* target) {
    if (!node) return false;
    return equalNoCase(reinterpret_cast<const char*>(node + 0x24), target);
}

bool isBuildFactoryStateName(void* node) {
    return nameEquals(reinterpret_cast<Ptr>(node), "build_factory_in_state");
}

bool loadRegionIndex() {
    if (g_regionsLoaded) return !g_regionByName.empty();
    Ptr manager = at<Ptr>(addr(kRegionManagerGlobal));
    if (!manager) return false;
    Ptr begin = at<Ptr>(manager + 0x2A88);
    Ptr end = at<Ptr>(manager + 0x2A8C);
    if (!begin || !end || end <= begin) return false;
    uint32_t count = static_cast<uint32_t>((end - begin) / 4);
    if (count > 5000) count = 5000;
    std::unordered_map<std::string, Ptr> byName;
    std::unordered_map<Ptr, std::string> byPtr;
    for (uint32_t i = 0; i < count; ++i) {
        Ptr region = at<Ptr>(begin + i * 4);
        if (!region) continue;
        std::string key = readGameString(region, kRegionKeyOffset);
        if (key.empty()) continue;
        byName[upper(key)] = region;
        byPtr[region] = key;
    }
    if (byName.empty()) return false;
    g_regionByName.swap(byName);
    g_regionNameByPtr.swap(byPtr);
    g_regionsLoaded = true;
    log("build_factory_in_state: indexed %u state regions", static_cast<unsigned>(g_regionByName.size()));
    return true;
}

Ptr contextCountry(void* context, uint32_t* indexOut = nullptr) {
    if (!context) return 0;
    Ptr world = at<Ptr>(addr(kWorldGlobal));
    if (!world) return 0;
    uint32_t count = at<uint32_t>(world);
    Ptr countries = at<Ptr>(world + 4);
    uint32_t index = at<uint32_t>(reinterpret_cast<Ptr>(context) + 0xC);
    if (!countries || index >= count) return 0;
    Ptr country = at<Ptr>(countries + index * 4);
    if (!country) return 0;
    if (indexOut) *indexOut = index;
    return country;
}

bool provinceArray(Ptr gameState, Ptr& array, uint32_t& count) {
    if (!gameState) return false;
    array = at<Ptr>(gameState + 0xACC);
    Ptr end = at<Ptr>(gameState + 0xAD0);
    if (!array || !end || end <= array) return false;
    uint64_t n = (end - array) / 4;
    if (n == 0 || n > 20000) return false;
    count = static_cast<uint32_t>(n);
    return true;
}

std::string countryTag(Ptr country) {
    if (!country) return "?";
    char tag[4] = {0, 0, 0, 0};
    for (int i = 0; i < 3; ++i) tag[i] = static_cast<char>(at<uint8_t>(country + 0x1C + i));
    return tag;
}

std::string stateTag(Ptr state) {
    if (!state) return "?";
    char tag[4] = {0, 0, 0, 0};
    for (int i = 0; i < 3; ++i) tag[i] = static_cast<char>(at<uint8_t>(state + 0x58 + i));
    return tag;
}

Ptr lookUpBuildingAny(const std::string& type, std::string& error) {
    std::string key = trim(type);
    if (key.empty()) {
        error = "missing factory_type";
        return 0;
    }
    Ptr manager = at<Ptr>(addr(kBuildingManagerGlobal));
    if (!manager) {
        error = "building table is not ready";
        return 0;
    }
    TempString keyString;
    if (auto assign = reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress))) {
        assign(reinterpret_cast<void*>(keyString.ptr()), key.c_str(), key.size());
    }
    using LookupThunk = Ptr (__stdcall*)(Ptr, Ptr);
    Ptr building = reinterpret_cast<LookupThunk>(&lookupBuildingThunk)(keyString.ptr(), manager);
    if (!building) {
        error = "unknown building '" + key + "'";
        return 0;
    }
    return building;
}

bool isFactoryBuilding(Ptr building) {
    if (!building) return false;
    Ptr production = at<Ptr>(building + 0x12C);
    if (!production) return false;
    if (auto check = reinterpret_cast<ProdCheckFn>(addr(kProductionCheckAddress)))
        return check(reinterpret_cast<void*>(production));
    return false;
}

bool isProvinceBuildingKey(const std::string& key) {
    return key == "fort" || key == "naval_base" || key == "railroad";
}

bool isNavalBaseKey(const std::string& key) {
    return key == "naval_base";
}

bool factoryUnlocked(Ptr country, Ptr building) {
    if (at<uint8_t>(country + kCountryCivilizedFlagOffset) == 0) return true;
    Ptr technology = at<Ptr>(country + kCountryTechnologyOffset);
    if (!technology) return false;
    uint32_t index = at<uint32_t>(building + 0x58);
    if (index >= 0x10000) return false;
    Ptr enabled = at<Ptr>(technology + 0x2FC);
    if (enabled && at<uint8_t>(enabled + index) != 0) return true;
    if (at<uint8_t>(building + 0x130) != 0) return true;
    Ptr technologyCounts = at<Ptr>(technology + 8);
    if (technologyCounts && at<uint32_t>(technologyCounts + index * 4) >= 1) return true;
    return false;
}

Ptr findProvinceBuildingEntry(Ptr province, Ptr building) {
    if (!province || !building) return 0;
    Ptr begin = at<Ptr>(province + kProvinceBuildingVectorBegin);
    Ptr end = at<Ptr>(province + kProvinceBuildingVectorEnd);
    if (!begin || !end || end <= begin) return 0;
    uint32_t count = static_cast<uint32_t>((end - begin) / 4);
    if (count > 64) count = 64;
    for (uint32_t i = 0; i < count; ++i) {
        Ptr entry = at<Ptr>(begin + i * 4);
        if (entry && at<Ptr>(entry + kProvinceBuildingDefOffset) == building) return entry;
    }
    return 0;
}

uint32_t currentProvinceLevel(Ptr province, Ptr building) {
    Ptr entry = findProvinceBuildingEntry(province, building);
    if (!entry) return 0;
    int32_t level = at<int32_t>(entry + kProvinceBuildingLevelOffset);
    if (level <= 0) return 0;
    return static_cast<uint32_t>(level) / 1000;
}

bool provinceOwnedBy(Ptr province, uint32_t countryIndex) {
    return province && at<uint32_t>(province + kProvinceOwnerIndexOffset) == countryIndex;
}

std::vector<uint32_t> stateProvinceIds(Ptr state) {
    std::vector<uint32_t> ids;
    if (!state) return ids;
    Ptr begin = at<Ptr>(state + kStateProvinceVectorBegin);
    Ptr end = at<Ptr>(state + kStateProvinceVectorEnd);
    if (!begin || !end || end <= begin) return ids;
    uint32_t count = static_cast<uint32_t>((end - begin) / 4);
    if (count > 512) count = 512;
    for (uint32_t i = 0; i < count; ++i) ids.push_back(at<uint32_t>(begin + i * 4));
    return ids;
}

// mode 0 = normal (tech + technology level cap), 1 = skip tech unlock, 2 = structural only.
bool canBuildProvinceBuilding(Ptr country, Ptr province, Ptr building, int mode = 0) {
    if (!country || !province || !building) return false;
    if (at<uint8_t>(building + 0x131) == 0) return false;
    if (!findProvinceBuildingEntry(province, building)) return false;
    uint32_t uncivilized = at<uint8_t>(country + kCountryCivilizedFlagOffset) == 0 ? 1 : 0;
    g_pb_check_country = country;
    g_pb_check_province = province;
    g_pb_check_building = building;
    g_pb_check_tech = (mode >= 1 || uncivilized != 0) ? 1 : 0;
    g_pb_check_cap = (mode >= 2 || uncivilized != 0) ? 1 : 0;
    auto check = reinterpret_cast<bool (__cdecl*)()>(&provinceBuildCheckThunk);
    return check();
}

void setProvinceBuildingLevel(Ptr building, Ptr province, uint32_t levelValue) {
    g_pb_level_building = building;
    g_pb_level_province = province;
    g_pb_level_value = levelValue;
    g_pb_level_update = 1;
    auto setLevel = reinterpret_cast<void (__cdecl*)()>(&provinceLevelSetThunk);
    setLevel();
}

Ptr chooseProvinceForProvinceBuilding(Ptr country, uint32_t countryIndex, Ptr state, Ptr building,
                                      bool naval, int mode, bool& foundBuildable) {
    foundBuildable = false;
    Ptr gameState = at<Ptr>(addr(kGameStateGlobal));
    Ptr provinces = 0;
    uint32_t provinceCount = 0;
    if (!gameState || !provinceArray(gameState, provinces, provinceCount)) return 0;
    auto provinceByPid = [&](uint32_t pid) -> Ptr {
        if (pid == 0 || pid >= provinceCount) return 0;
        return at<Ptr>(provinces + pid * 4);
    };
    uint32_t capitalPid = at<uint32_t>(state + kStateCapitalProvinceOffset);
    Ptr capital = provinceByPid(capitalPid);
    if (naval) {
        if (capital && provinceOwnedBy(capital, countryIndex) &&
            canBuildProvinceBuilding(country, capital, building, mode)) {
            foundBuildable = true;
            return capital;
        }
        for (uint32_t pid : stateProvinceIds(state)) {
            Ptr province = provinceByPid(pid);
            if (!provinceOwnedBy(province, countryIndex)) continue;
            if (canBuildProvinceBuilding(country, province, building, mode)) {
                foundBuildable = true;
                return province;
            }
        }
        return 0;
    }
    if (capital && provinceOwnedBy(capital, countryIndex)) return capital;
    for (uint32_t pid : stateProvinceIds(state)) {
        Ptr province = provinceByPid(pid);
        if (provinceOwnedBy(province, countryIndex)) return province;
    }
    return 0;
}

TargetState resolveTargetState(const std::string& stateRaw, Ptr country) {
    TargetState target;
    std::string raw = trim(stateRaw);
    if (raw.empty()) {
        target.error = "missing state";
        return target;
    }
    Ptr gameState = at<Ptr>(addr(kGameStateGlobal));
    Ptr provinces = 0;
    uint32_t provinceCount = 0;
    if (!gameState || !provinceArray(gameState, provinces, provinceCount)) {
        target.error = "province table is not ready";
        return target;
    }
    uint32_t countryIndex = at<uint32_t>(country + kCountryIndexOffset);
    loadRegionIndex();

    if (isDigits(raw)) {
        unsigned long long value = 0;
        for (char c : raw) {
            value = value * 10 + static_cast<unsigned>(c - '0');
            if (value > 100000) break;
        }
        if (value == 0 || value >= provinceCount) {
            target.error = "province id " + raw + " is out of range";
            return target;
        }
        uint32_t pid = static_cast<uint32_t>(value);
        Ptr province = at<Ptr>(provinces + pid * 4);
        if (!province) {
            target.error = "province " + raw + " is invalid";
            return target;
        }
        Ptr state = at<Ptr>(province + kProvinceStateOffset);
        if (!state || at<Ptr>(state) != addr(kStateVtable)) {
            target.error = "province " + raw + " has no valid state";
            return target;
        }
        uint32_t owner = at<uint32_t>(state + kStateOwnerIndexOffset);
        if (owner != countryIndex) {
            target.error = "state of province " + raw + " is owned by " + stateTag(state) +
                           ", not " + countryTag(country);
            return target;
        }
        target.state = state;
        target.inputProvince = pid;
        target.ownerIndex = owner;
        target.numericInput = true;
        target.exactProvince = province;
        target.region = at<Ptr>(state + kStateRegionOffset);
        auto regionIt = g_regionNameByPtr.find(target.region);
        if (regionIt != g_regionNameByPtr.end()) target.regionKey = regionIt->second;
        uint32_t capitalPid = at<uint32_t>(state + kStateCapitalProvinceOffset);
        if (capitalPid > 0 && capitalPid < provinceCount) {
            Ptr capital = at<Ptr>(provinces + capitalPid * 4);
            if (capital) target.province = capital;
        }
        if (!target.province) target.province = province;
        return target;
    }

    if (!loadRegionIndex()) {
        target.error = "state region table is not ready";
        return target;
    }
    std::string lookup = upper(raw);
    auto it = g_regionByName.find(lookup);
    if (it == g_regionByName.end()) {
        target.error = "unknown state region '" + raw + "'";
        return target;
    }
    Ptr region = it->second;
    Ptr state = 0;
    Ptr node = at<Ptr>(country + kCountryStateHeadOffset);
    int guard = 0;
    while (node && guard++ < 512) {
        Ptr candidate = at<Ptr>(node);
        if (candidate && at<Ptr>(candidate + kStateRegionOffset) == region) {
            state = candidate;
            break;
        }
        node = at<Ptr>(node + 8);
    }
    if (!state) {
        target.error = "state region '" + raw + "' is not owned by " + countryTag(country);
        return target;
    }
    if (at<Ptr>(state) != addr(kStateVtable)) {
        target.error = "state region '" + raw + "' has no valid state";
        return target;
    }
    uint32_t owner = at<uint32_t>(state + kStateOwnerIndexOffset);
    if (owner != countryIndex) {
        target.error = "state region '" + raw + "' is not owned by " + countryTag(country);
        return target;
    }
    target.state = state;
    target.region = region;
    target.regionKey = raw;
    target.ownerIndex = owner;
    target.numericInput = false;
    target.exactProvince = 0;
    uint32_t capitalPid = at<uint32_t>(state + kStateCapitalProvinceOffset);
    if (capitalPid == 0 || capitalPid >= provinceCount) {
        Ptr vectorBegin = at<Ptr>(state + kStateProvinceVectorBegin);
        Ptr vectorEnd = at<Ptr>(state + kStateProvinceVectorEnd);
        if (vectorBegin && vectorEnd && vectorEnd > vectorBegin && (vectorEnd - vectorBegin) >= 4)
            capitalPid = at<uint32_t>(vectorBegin);
    }
    if (capitalPid > 0 && capitalPid < provinceCount) {
        Ptr province = at<Ptr>(provinces + capitalPid * 4);
        if (province) {
            target.province = province;
            target.inputProvince = capitalPid;
        }
    }
    if (!target.province) {
        target.error = "state region '" + raw + "' has no usable province";
        return target;
    }
    return target;
}

bool validBuildObject(void* object) {
    if (!object || !buildCloneReady) return false;
    Ptr obj = reinterpret_cast<Ptr>(object);
    return at<Ptr>(obj) == reinterpret_cast<Ptr>(&buildVtable[1]);
}

BuildSpec* specFor(void* object) {
    if (!validBuildObject(object)) return nullptr;
    uint32_t index = at<uint32_t>(reinterpret_cast<Ptr>(object) + 0x1C);
    if (index >= g_specs.size()) return nullptr;
    return &g_specs[index];
}

void callBlockReader(void* self, void* node) {
    if (auto reader = reinterpret_cast<BlockReadFn>(addr(kBlockReaderAddress))) reader(self, node);
}

void* __fastcall buildReadHook(void* self, void* /*unused*/, void* node, uint32_t /*keyId*/) {
    try {
        if (!self || !node) return self;
        BuildSpec* spec = specFor(self);
        if (!spec) return self;
        std::string name = readCString(reinterpret_cast<Ptr>(node) + 0x24, 64);
        uint32_t valueToken = at<uint32_t>(reinterpret_cast<Ptr>(node) + 0x228);
        bool isNestedBlock = valueToken == 3;
        if (isNestedBlock) {
            if (equalNoCase(name.c_str(), "factory_type") || equalNoCase(name.c_str(), "state"))
                spec->badBlock = true;
            callBlockReader(self, node);
            return self;
        }
        std::string value = trim(readCString(reinterpret_cast<Ptr>(node) + 0x22C, 256));
        if (equalNoCase(name.c_str(), "factory_type")) {
            spec->factoryType = value;
            spec->seenFactory = !value.empty();
        } else if (equalNoCase(name.c_str(), "state")) {
            spec->stateRaw = value;
            spec->seenState = !value.empty();
        }
    } catch (...) {}
    return self;
}

void* __fastcall buildDescribeHook(void* self, void* /*unused*/, void* out, void* context,
                                   void* a2, void* a3, void* a4, void* a5,
                                   void* a6, void* a7, void* a8, void* a9);

void* __cdecl createBuildFactoryEffect(void* parent, void* node) {
    try {
        if (!node || !isBuildFactoryStateName(node)) return nullptr;
        if (at<uint32_t>(reinterpret_cast<Ptr>(node) + 0x228) != 3) {
            log("build_factory_in_state: expected a { ... } block");
            return nullptr;
        }
        BuildSpec spec;
        g_specs.push_back(spec);
        uint32_t index = static_cast<uint32_t>(g_specs.size() - 1);
        void* object = callOriginalEffectFactory(parent, node, static_cast<uint32_t>(kProxyKeywordId));
        if (!object) {
            log("build_factory_in_state: carrier effect creation failed");
            return nullptr;
        }
        Ptr obj = reinterpret_cast<Ptr>(object);
        if (at<Ptr>(obj) != addr(kCNewsVtable)) {
            log("build_factory_in_state: unexpected carrier vtable");
            callBlockReader(object, node);
            return object;
        }
        at<Ptr>(obj) = reinterpret_cast<Ptr>(&buildVtable[1]);
        at<uint32_t>(obj + 0x18) = static_cast<uint32_t>(kBuildFactoryKeywordId);
        at<uint32_t>(obj + 0x1C) = index;
        callBlockReader(object, node);
        BuildSpec& parsed = g_specs[index];
        static std::atomic<unsigned> parsedLogs{0};
        if (parsedLogs.fetch_add(1) < 16)
            log("build_factory_in_state: parsed factory_type='%s' state='%s'%s",
                parsed.factoryType.c_str(), parsed.stateRaw.c_str(),
                (parsed.badBlock || !parsed.seenFactory || !parsed.seenState) ? " (incomplete)" : "");
        return object;
    } catch (...) {
        log("build_factory_in_state: exception while creating effect");
        return nullptr;
    }
}

void __fastcall buildExecuteHook(void* self, void* /*unused*/, void* context, void* /*param*/) {
    try {
        BuildSpec* spec = specFor(self);
        if (!spec) {
            log("build_factory_in_state: execute on unrecognized object");
            return;
        }
        if (spec->badBlock || !spec->seenFactory || !spec->seenState) {
            log("build_factory_in_state: incomplete parameters (factory_type='%s' state='%s')",
                spec->factoryType.c_str(), spec->stateRaw.c_str());
            return;
        }
        uint32_t countryIndex = 0;
        Ptr country = contextCountry(context, &countryIndex);
        if (!country) {
            log("build_factory_in_state: no country in execution context");
            return;
        }
        if (at<uint32_t>(reinterpret_cast<Ptr>(context) + 0xC) == 0) {
            log("build_factory_in_state: execution context has no country");
            return;
        }
        char ctxTag[4] = {0, 0, 0, 0};
        for (int i = 0; i < 3; ++i) ctxTag[i] = static_cast<char>(at<uint8_t>(reinterpret_cast<Ptr>(context) + 8 + i));
        if (std::memcmp(ctxTag, "REB", 3) == 0) {
            log("build_factory_in_state: skipped for REB context");
            return;
        }
        TargetState target = resolveTargetState(spec->stateRaw, country);
        if (!target.state) {
            log("build_factory_in_state: %s", target.error.c_str());
            return;
        }
        std::string buildError;
        Ptr building = lookUpBuildingAny(spec->factoryType, buildError);
        if (!building) {
            log("build_factory_in_state: %s", buildError.c_str());
            return;
        }
        std::string buildingKey = trim(spec->factoryType);
        bool factory = isFactoryBuilding(building);
        bool provinceBuilding = isProvinceBuildingKey(buildingKey);
        if (factory) {
            if (!factoryUnlocked(country, building)) {
                log("build_factory_in_state: factory '%s' is not unlocked for %s",
                    buildingKey.c_str(), countryTag(country).c_str());
                return;
            }
            if (auto build = reinterpret_cast<BuildHelperFn>(addr(kBuildHelperAddress))) {
                build(reinterpret_cast<void*>(country), reinterpret_cast<void*>(building),
                      reinterpret_cast<void*>(target.state));
            }
            static std::atomic<unsigned> buildLogs{0};
            if (buildLogs.fetch_add(1) < 16) {
                if (!target.regionKey.empty())
                    log("build_factory_in_state: built '%s' in state '%s' (province %u, %s)",
                        buildingKey.c_str(), target.regionKey.c_str(),
                        target.inputProvince, countryTag(country).c_str());
                else
                    log("build_factory_in_state: built '%s' in state of province %u (%s)",
                        buildingKey.c_str(), target.inputProvince, countryTag(country).c_str());
            }
            return;
        }
        if (!provinceBuilding) {
            log("build_factory_in_state: '%s' is not a factory or supported province building", buildingKey.c_str());
            return;
        }

        bool naval = isNavalBaseKey(buildingKey);
        Ptr targetProvince = 0;
        if (target.numericInput) {
            targetProvince = target.exactProvince;
            if (!targetProvince) {
                log("build_factory_in_state: province %u is invalid", target.inputProvince);
                return;
            }
            if (!provinceOwnedBy(targetProvince, countryIndex)) {
                log("build_factory_in_state: province %u is not owned by %s",
                    target.inputProvince, countryTag(country).c_str());
                return;
            }
        } else {
            bool buildable = false;
            targetProvince = chooseProvinceForProvinceBuilding(country, countryIndex, target.state,
                                                               building, naval, 0, buildable);
            if (!targetProvince) {
                if (naval) {
                    bool decoy = false;
                    Ptr techCandidate = chooseProvinceForProvinceBuilding(country, countryIndex, target.state,
                                                                          building, naval, 1, decoy);
                    Ptr structuralCandidate = techCandidate ? 0 : chooseProvinceForProvinceBuilding(
                        country, countryIndex, target.state, building, naval, 2, decoy);
                    if (techCandidate) {
                        log("build_factory_in_state: '%s' is not unlocked for %s (state '%s')",
                            buildingKey.c_str(), countryTag(country).c_str(), target.regionKey.c_str());
                    } else if (structuralCandidate) {
                        uint32_t pid = at<uint32_t>(structuralCandidate + 0x58);
                        uint32_t level = currentProvinceLevel(structuralCandidate, building);
                        log("build_factory_in_state: cannot build '%s' in state '%s' (province %u, %s): technology level cap reached at level %u",
                            buildingKey.c_str(), target.regionKey.c_str(), pid,
                            countryTag(country).c_str(), level);
                    } else {
                        log("build_factory_in_state: no buildable province in state '%s' for 'naval_base' (port/one-per-state requirements)",
                            target.regionKey.c_str());
                    }
                } else {
                    log("build_factory_in_state: state '%s' has no owned province", target.regionKey.c_str());
                }
                return;
            }
        }
        uint32_t currentLevel = currentProvinceLevel(targetProvince, building);
        uint32_t maxLevel = at<uint32_t>(building + 0xC4);
        if (!canBuildProvinceBuilding(country, targetProvince, building)) {
            uint32_t pid = at<uint32_t>(targetProvince + 0x58);
            if (currentLevel >= maxLevel) {
                log("build_factory_in_state: '%s' in province %u (%s) is already at maximum level %u",
                    buildingKey.c_str(), pid, countryTag(country).c_str(), maxLevel);
                return;
            }
            bool techOnly = canBuildProvinceBuilding(country, targetProvince, building, 1);
            bool structural = canBuildProvinceBuilding(country, targetProvince, building, 2);
            if (techOnly) {
                log("build_factory_in_state: '%s' is not unlocked for %s (province %u)",
                    buildingKey.c_str(), countryTag(country).c_str(), pid);
            } else if (structural) {
                if (currentLevel == 0) {
                    log("build_factory_in_state: '%s' is not unlocked for %s (province %u)",
                        buildingKey.c_str(), countryTag(country).c_str(), pid);
                } else {
                    log("build_factory_in_state: cannot build '%s' in province %u (%s): technology level cap reached at level %u",
                        buildingKey.c_str(), pid, countryTag(country).c_str(), currentLevel);
                }
            } else {
                log("build_factory_in_state: cannot build '%s' in province %u (%s): requirements not met (port, one-per-state, max level or placement)",
                    buildingKey.c_str(), pid, countryTag(country).c_str());
            }
            return;
        }
        if (currentLevel >= maxLevel) {
            uint32_t pid = at<uint32_t>(targetProvince + 0x58);
            log("build_factory_in_state: '%s' in province %u (%s) is already at maximum level %u",
                buildingKey.c_str(), pid, countryTag(country).c_str(), maxLevel);
            return;
        }
        uint32_t nextLevel = currentLevel + 1;
        setProvinceBuildingLevel(building, targetProvince, nextLevel * 1000);
        uint32_t actualLevel = currentProvinceLevel(targetProvince, building);
        uint32_t targetPid = at<uint32_t>(targetProvince + 0x58);
        static std::atomic<unsigned> provinceLogs{0};
        if (provinceLogs.fetch_add(1) < 16)
            log("build_factory_in_state: built '%s' in state '%s' (province %u, %s, level %u)",
                buildingKey.c_str(), target.regionKey.empty() ? "?" : target.regionKey.c_str(),
                targetPid, countryTag(country).c_str(), actualLevel);
    } catch (...) {
        log("build_factory_in_state: exception while executing effect");
    }
}

void* __fastcall buildDescribeHook(void* self, void* /*unused*/, void* out, void* context,
                                   void* a2, void* a3, void* a4, void* a5,
                                   void* a6, void* a7, void* a8, void* a9) {
    if (!originalCNewsDescribe) return out;
    using CNewsDescribeFn = void* (__thiscall*)(void*, void*, void*, void*, void*, void*, void*, void*, void*, void*, void*);
    auto describe = reinterpret_cast<CNewsDescribeFn>(originalCNewsDescribe);
    void* result = describe(self, out, context, a2, a3, a4, a5, a6, a7, a8, a9);
    try {
        if (!out) return result;
        BuildSpec* spec = specFor(self);
        if (!spec || spec->badBlock || !spec->seenFactory || !spec->seenState) return result;
        Ptr country = contextCountry(context);
        if (!country) return result;
        TargetState target = resolveTargetState(spec->stateRaw, country);
        if (!target.state || !target.province) return result;
        std::string buildError;
        Ptr building = lookUpBuildingAny(spec->factoryType, buildError);
        if (!building) return result;
        std::string buildingKey = trim(spec->factoryType);
        if (!isFactoryBuilding(building) && !isProvinceBuildingKey(buildingKey)) return result;

        TempString buildingName;
        TempString locationName;
        if (Ptr buildingVtable = at<Ptr>(building)) {
            if (auto nameMethod = reinterpret_cast<StringMethodFn>(at<Ptr>(buildingVtable + 0x18)))
                nameMethod(reinterpret_cast<void*>(building), reinterpret_cast<void*>(buildingName.ptr()));
        }
        std::string locationText;
        if (target.state) locationText = dynamicRegionNameForState(reinterpret_cast<void*>(target.state));
        if (locationText.empty()) locationText = readGameString(target.region, 0x34);
        if (!locationText.empty()) {
            if (auto assign = reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress)))
                assign(reinterpret_cast<void*>(locationName.ptr()), locationText.c_str(), locationText.size());
        } else if (Ptr provinceVtable = at<Ptr>(target.province)) {
            if (auto nameMethod = reinterpret_cast<StringMethodFn>(at<Ptr>(provinceVtable + 0x1C)))
                nameMethod(reinterpret_cast<void*>(target.province), reinterpret_cast<void*>(locationName.ptr()));
        }
        formatBuildDescription(out, reinterpret_cast<void*>(buildingName.ptr()),
                               reinterpret_cast<void*>(locationName.ptr()));
        std::string formatted = readGameString(reinterpret_cast<Ptr>(out), 0);
        if (!formatted.empty() && formatted.back() != '\n') {
            formatted.push_back('\n');
            if (auto assign = reinterpret_cast<StringAssignFn>(addr(kStringAssignAddress)))
                assign(out, formatted.c_str(), formatted.size());
        }
        static std::atomic<unsigned> describeLogs{0};
        if (describeLogs.fetch_add(1) < 8)
            log("build_factory_in_state: description for '%s' in %s", trim(spec->factoryType).c_str(),
                target.regionKey.empty() ? "state" : target.regionKey.c_str());
    } catch (...) {}
    return result;
}

__declspec(naked) bool __cdecl provinceBuildCheckThunk() {
    __asm {
        mov eax, dword ptr [g_pb_check_building]
        push 1
        push dword ptr [g_pb_check_cap]
        push 0
        push dword ptr [g_pb_check_tech]
        push 0
        push dword ptr [g_pb_check_province]
        push dword ptr [g_pb_check_country]
        call dword ptr [g_pb_check_fn]
        ret
    }
}

__declspec(naked) void __cdecl provinceLevelSetThunk() {
    __asm {
        mov eax, dword ptr [g_pb_level_building]
        mov ecx, dword ptr [g_pb_level_province]
        push dword ptr [g_pb_level_update]
        push dword ptr [g_pb_level_value]
        call dword ptr [g_pb_level_fn]
        ret
    }
}

__declspec(naked) Ptr __stdcall lookupBuildingThunk(Ptr, Ptr) {
    __asm {
        mov eax, dword ptr [esp+8]
        mov ecx, dword ptr [esp+4]
        push ecx
        call dword ptr [g_bf_lookup_building]
        ret 8
    }
}

__declspec(naked) void __cdecl formatBuildDescription(void*, void*, void*) {
    __asm {
        mov eax, dword ptr [esp+0Ch]
        mov edx, dword ptr [esp+8]
        mov ecx, dword ptr [esp+4]
        push eax
        push dword ptr [g_bf_desc_provs_key]
        push edx
        push dword ptr [g_bf_desc_bld_key]
        push ecx
        mov ecx, dword ptr [g_bf_desc_template]
        call dword ptr [g_bf_format_description]
        add esp, 14h
        ret
    }
}

bool verifyPrologue(Ptr address, const unsigned char* expected, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        if (at<uint8_t>(address + i) != expected[i]) return false;
    }
    return true;
}

} // namespace

void installBuildFactoryState() {
    static const unsigned char prologue[3] = {0x55, 0x8B, 0xEC};
    if (!verifyPrologue(addr(kBlockReaderAddress), prologue, sizeof(prologue)) ||
        !verifyPrologue(addr(kLookupBuildingAddress), prologue, sizeof(prologue)) ||
        !verifyPrologue(addr(kBuildHelperAddress), prologue, sizeof(prologue)) ||
        !verifyPrologue(addr(kProvinceBuildCheckAddress), prologue, sizeof(prologue)) ||
        !verifyPrologue(addr(kProvinceLevelSetAddress), prologue, sizeof(prologue)) ||
        !verifyPrologue(addr(kFormatDescriptionAddress), prologue, sizeof(prologue)) ||
        !verifyPrologue(addr(kStringAssignAddress), prologue, sizeof(prologue))) {
        log("build_factory_in_state: helper validation failed");
        return;
    }
    originalCNewsDescribe = addr(kCNewsDescribeAddress);
    auto* source = reinterpret_cast<Ptr*>(addr(kCNewsVtable));
    buildVtable[0] = at<Ptr>(addr(kCNewsVtable) - 4);
    for (int i = 0; i < 14; ++i) buildVtable[i + 1] = source[i];
    buildVtable[1 + 4] = reinterpret_cast<Ptr>(&buildReadHook);
    buildVtable[1 + 9] = reinterpret_cast<Ptr>(&buildDescribeHook);
    buildVtable[1 + 11] = reinterpret_cast<Ptr>(&buildExecuteHook);
    buildCloneReady = true;

    g_bf_lookup_building = addr(kLookupBuildingAddress);
    g_bf_format_description = addr(kFormatDescriptionAddress);
    g_bf_desc_template = addr(kDescriptionTemplateAddress);
    g_bf_desc_bld_key = addr(kDescriptionBldKeyAddress);
    g_bf_desc_provs_key = addr(kDescriptionProvsKeyAddress);
    g_pb_check_fn = addr(kProvinceBuildCheckAddress);
    g_pb_level_fn = addr(kProvinceLevelSetAddress);
    g_specs.reserve(64);
    g_build_effect_creator = reinterpret_cast<void*>(&createBuildFactoryEffect);
    log("build_factory_in_state: effect hook ready (factories + fort/naval_base/railroad)");
}
} // namespace v2
