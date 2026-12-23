#include "v2.h"
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace v2 {
namespace {
using ExecuteFn = void (__thiscall*)(void*, void*, void*);
using RegNameFn = void* (__thiscall*)(void*, void*);
using ReadFn = void* (__thiscall*)(void*, void*, int);
using UpdateStatsFn = void (__stdcall*)(void*);
using DescribeFn = void* (__thiscall*)(void*, void*, void*, void*, void*, void*, void*, void*, void*, void*, void*);
using AssignTextFn = void (__thiscall*)(void*, const char*, uint32_t);
using FreeFn = void (__cdecl*)(void*);
using LocaliseFn = void* (__stdcall*)(void*, const std::string*);
using SettingsFn = void* (__cdecl*)();
using LocManagerFn = void* (__cdecl*)();

constexpr int kUnitValueKey = 0x507; // "progress", used as a V2Extend transport key
constexpr uint32_t kDefaultStrength = 1000;
constexpr uint32_t kMaxStrength = 100000;
constexpr uint32_t kStoreMarker = 0x5A;
constexpr uint32_t kStrengthOffset = 0x3C;
constexpr uint32_t kStoreOffset = 0x29;
constexpr uint32_t kArmyOffset = 0x74;
constexpr uint32_t kUnitStatsOffset = 0xA4;
constexpr uint32_t kStatsSpeedOffset = 0xB8;
constexpr uint32_t kOrgOffset = 0x40;
constexpr Ptr kArmyVtable = 0xDF88CC;
constexpr Ptr kUpdateStatsAddress = 0x5C68C0;
constexpr Ptr kDescribeSlot = 0xE2AB18;
constexpr Ptr kDescribeAddress = 0x886870;
constexpr Ptr kAssignTextAddress = 0x409350;
constexpr Ptr kHiddenVtable = 0xE2C6AC;
constexpr uint32_t kHiddenDescribeSlotOffset = 0x20;
constexpr Ptr kHiddenDescribeAddress = 0x87A6C0;
constexpr Ptr kFreeAddress = 0xAAE91B;
constexpr Ptr kClearNewsVtable = 0xE2C79C;
constexpr uint32_t kClearNewsDescribeSlotOffset = 0x24;
constexpr uint32_t kClearNewsExecuteSlotOffset = 0x2C;
constexpr Ptr kClearNewsDescribeAddress = 0x88FC70;
constexpr Ptr kClearNewsExecuteAddress = 0x8A5630;
constexpr Ptr kLocaliseAddress = 0x9A8EE0;
constexpr Ptr kSettingsAddress = 0x475500;
constexpr Ptr kRenderAddress = 0x9A9880;
constexpr Ptr kLocManagerAddress = 0x9AD510;
constexpr Ptr kLocExistsAddress = 0x9AD9D0;
constexpr char kTooltipMarker[] = "@K:";
// The 3.04 CN localisation template is "获得$UNIT$于$WHERE$" (CP936 in memory).
constexpr char kGainedPrefix[] = "\xBB\xF1\xB5\xC3"; // 获得
constexpr char kMenMiddle[] = "\xC8\xCB\xB5\xC4";   // 人的

ExecuteFn originalExecute = nullptr;
RegNameFn originalRegName = nullptr;
ReadFn originalRead = nullptr;
UpdateStatsFn updateStats = nullptr;
DescribeFn originalDescribe = nullptr;
AssignTextFn assignDescription = nullptr;
DescribeFn originalClearNewsDescribe = nullptr;
ExecuteFn originalClearNewsExecute = nullptr;
LocaliseFn localiseKey = nullptr;
SettingsFn currentSettings = nullptr;
LocManagerFn locationManager = nullptr;

std::mutex valuesLock;
std::unordered_map<void*, uint32_t> unitValues;
std::unordered_set<void*> seenEffects;

struct Capture {
    bool active = false;
    void* regiment = nullptr;
};
thread_local Capture capture;

uint32_t storedValue(void* self) {
    unsigned char bytes[3]{};
    std::memcpy(bytes, static_cast<char*>(self) + kStoreOffset, sizeof(bytes));
    const uint32_t encoded = bytes[0] | (uint32_t(bytes[1]) << 8) | (uint32_t(bytes[2]) << 16);
    if ((encoded >> 17) != kStoreMarker) return 0;
    const uint32_t value = encoded & 0x1FFFFu;
    return value >= 1 && value <= kMaxStrength ? value : 0;
}

void storeValue(void* self, uint32_t value) {
    const uint32_t encoded = (kStoreMarker << 17) | value;
    const unsigned char bytes[3] = {
        static_cast<unsigned char>(encoded & 0xFF),
        static_cast<unsigned char>((encoded >> 8) & 0xFF),
        static_cast<unsigned char>((encoded >> 16) & 0xFF)};
    std::memcpy(static_cast<char*>(self) + kStoreOffset, bytes, sizeof(bytes));
}

void clearStoredValue(void* self) {
    std::memset(static_cast<char*>(self) + kStoreOffset, 0, 3);
}

bool parseUnitValue(void* arg, uint32_t& value) {
    if (!arg) return false;
    const char* text = static_cast<const char*>(arg) + 0x22c;
    char buffer[32]{};
    bool terminated = false;
    for (size_t i = 0; i < sizeof(buffer) - 1; ++i) {
        buffer[i] = text[i];
        if (!buffer[i]) { terminated = true; break; }
    }
    if (!terminated) return false;
    const char* p = buffer;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p < '0' || *p > '9') return false;
    uint64_t parsed = 0;
    while (*p >= '0' && *p <= '9') {
        parsed = parsed * 10 + static_cast<unsigned>(*p - '0');
        if (parsed > 1000000) return false;
        ++p;
    }
    while (*p == ' ' || *p == '\t') ++p;
    if (*p) return false;
    if (!parsed) return false;
    value = parsed > kMaxStrength ? kMaxStrength : static_cast<uint32_t>(parsed);
    return true;
}

uint32_t desiredStrength(void* self) {
    uint32_t value = 0;
    {
        std::lock_guard lock(valuesLock);
        auto it = unitValues.find(self);
        if (it != unitValues.end()) value = it->second;
    }
    if (!value) value = storedValue(self);
    return value ? value : kDefaultStrength;
}

void* __fastcall readHook(void* self, void* /*unused*/, void* arg, int key) {
    if (!originalRead) return nullptr;
    auto result = originalRead(self, arg, key);
    try {
        if (self) {
            bool first = false;
            {
                std::lock_guard lock(valuesLock);
                first = seenEffects.insert(self).second;
            }
            if (first) clearStoredValue(self);
            if (key == kUnitValueKey) {
                uint32_t value = 0;
                if (parseUnitValue(arg, value)) {
                    std::lock_guard lock(valuesLock);
                    unitValues[self] = value;
                    storeValue(self, value);
                }
            }
        }
    } catch (...) {}
    return result;
}

void* __fastcall regimentNameHook(void* self, void* /*unused*/, void* out) {
    auto result = originalRegName(self, out);
    if (capture.active && !capture.regiment) capture.regiment = self;
    return result;
}

bool readDescriptionText(void* out, std::string& text) {
    if (!out) return false;
    Ptr object = reinterpret_cast<Ptr>(out);
    uint32_t size = at<uint32_t>(object + 0x10);
    uint32_t capacity = at<uint32_t>(object + 0x14);
    if (!size || capacity < size || size > 0x1000) return false;
    Ptr data = capacity >= 16 ? at<Ptr>(object) : object;
    if (!data) return false;
    text.assign(reinterpret_cast<const char*>(data), size);
    return true;
}

bool insertMenCount(std::string& text, uint32_t men) {
    constexpr size_t prefixLength = sizeof(kGainedPrefix) - 1;
    size_t prefix = text.find(kGainedPrefix);
    if (prefix == std::string::npos) return false;
    if (text.find(kMenMiddle, prefix + prefixLength) != std::string::npos) return false;
    std::string added = std::to_string(men);
    added += kMenMiddle;
    if (text.size() + added.size() > 0x1000) return false;
    text.insert(prefix + prefixLength, added);
    return true;
}

void* __fastcall describeHook(void* self, void* /*unused*/, void* out, void* context,
                              void* a2, void* a3, void* a4, void* a5,
                              void* a6, void* a7, void* a8, void* a9) {
    if (!originalDescribe) return nullptr;
    auto result = originalDescribe(self, out, context, a2, a3, a4, a5, a6, a7, a8, a9);
    try {
        std::string text;
        if (self && out && assignDescription && readDescriptionText(out, text)) {
            uint32_t men = desiredStrength(self);
            if (insertMenCount(text, men)) {
                assignDescription(out, text.data(), static_cast<uint32_t>(text.size()));
                static std::atomic<unsigned> logged{0};
                if (logged.fetch_add(1) < 8)
                    log("subunit: description shows %u men", men);
            }
        }
    } catch (...) {}
    return result;
}

// The stock hidden_tooltip effect (CHiddenEffect) has an empty slot 9
// description, but its inherited slot 8 generic description walker still
// recurses into child effects. That is why hidden_effect children leaked into
// the event-immediate effect summary. Override only CHiddenEffect's slot 8 so
// the wrapper contributes no text at all; execution still uses slot 11.
void* __fastcall hiddenDescribeHook(void* self, void* /*unused*/, void* out,
                                    void* a2, void* a3, void* a4, void* a5,
                                    void* a6, void* a7, void* a8, void* a9,
                                    void* a10, void* a11) {
    (void)self; (void)a2; (void)a3; (void)a5; (void)a6;
    (void)a7; (void)a8; (void)a10; (void)a11;
    if (out) {
        // The caller passes an uninitialized std::string buffer. Match the
        // stock aggregator's epilogue: construct it as an empty SSO string.
        Ptr s = reinterpret_cast<Ptr>(out);
        at<uint8_t>(s) = 0;
        at<uint32_t>(s + 0x10) = 0;
        at<uint32_t>(s + 0x14) = 0x0F;
    }
    // The original slot-8 method owns a by-value std::string argument at
    // [ebp+0x14] (cap at [ebp+0x28]) and frees its heap buffer before return.
    if (reinterpret_cast<uintptr_t>(a9) >= 0x10 && a4) {
        if (auto release = reinterpret_cast<FreeFn>(addr(kFreeAddress)))
            release(a4);
    }
    return out;
}

// 0x9a9880 takes its output std::string in ESI and a 16-byte language selector
// on the stack. Keep the ABI in a tiny naked thunk; the caller supplies the
// real render address from addr().
__declspec(naked) void* __stdcall renderKeyThunk(void*, void*, const void*, void*) {
    __asm {
        push esi
        ; After push esi: [esp]=saved esi, [esp+4]=return address,
        ; [esp+8]=locale, [esp+12]=out, [esp+16]=selector, [esp+20]=render.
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
    if (!locationManager) return true;
    void* loc = locationManager();
    if (!loc) return true;
    return localisationExistsThunk(loc, key.c_str(),
                                   reinterpret_cast<void*>(addr(kLocExistsAddress))) != nullptr;
}

bool renderCustomTooltip(const std::string& key, void* out) {
    if (!out || !localiseKey || !currentSettings || !assignDescription) return false;
    alignas(16) unsigned char localised[0x40]{};
    localiseKey(localised, &key);
    const uint32_t* entry = reinterpret_cast<const uint32_t*>(localised);
    if (entry[0] < 0x10000) return false;
    void* settings = currentSettings();
    if (!settings) return false;
    uint32_t language[4]{};
    std::memcpy(language, static_cast<const char*>(settings) + 0x6c, sizeof(language));
    // Render into a fresh old-layout std::string, then copy the text into the
    // caller's out string. 0x9a9880 resets SSO fields and may allocate.
    alignas(8) unsigned char rendered[0x20]{};
    *reinterpret_cast<uint32_t*>(rendered + 0x10) = 0;
    *reinterpret_cast<uint32_t*>(rendered + 0x14) = 0x0F;
    renderKeyThunk(localised, rendered, language, reinterpret_cast<void*>(addr(kRenderAddress)));
    uint32_t size = *reinterpret_cast<const uint32_t*>(rendered + 0x10);
    uint32_t capacity = *reinterpret_cast<const uint32_t*>(rendered + 0x14);
    const char* data = capacity >= 0x10 ? *reinterpret_cast<const char* const*>(rendered)
                                       : reinterpret_cast<const char*>(rendered);
    if (size > 0x10000) {
        if (capacity >= 0x10 && data) {
            if (auto release = reinterpret_cast<FreeFn>(addr(kFreeAddress))) release(const_cast<char*>(data));
        }
        return false;
    }
    std::string text;
    if (data && size) text.assign(data, size);
    if (capacity >= 0x10 && data) {
        if (auto release = reinterpret_cast<FreeFn>(addr(kFreeAddress))) release(const_cast<char*>(data));
    }
    if (!text.empty() && text.back() != '\n') text.push_back('\n');
    assignDescription(out, text.data(), static_cast<uint32_t>(text.size()));
    return true;
}

bool effectString(void* self, std::string& text) {
    if (!self) return false;
    Ptr object = reinterpret_cast<Ptr>(self);
    uint32_t size = at<uint32_t>(object + 0x30);
    uint32_t capacity = at<uint32_t>(object + 0x34);
    if (!size || capacity < size || size > 0x1000) return false;
    Ptr data = capacity >= 0x10 ? at<Ptr>(object + 0x20) : object + 0x20;
    if (!data) return false;
    text.assign(reinterpret_cast<const char*>(data), size);
    return true;
}

bool customTooltipKey(void* self, std::string& key) {
    std::string text;
    if (!effectString(self, text)) return false;
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
        text = text.substr(1, text.size() - 2);
    constexpr size_t markerLength = sizeof(kTooltipMarker) - 1;
    if (text.size() <= markerLength || text.compare(0, markerLength, kTooltipMarker) != 0)
        return false;
    key = text.substr(markerLength);
    return !key.empty();
}

void* __fastcall clearNewsDescribeHook(void* self, void* /*unused*/, void* out, void* context,
                                       void* a2, void* a3, void* a4, void* a5,
                                       void* a6, void* a7, void* a8, void* a9) {
    if (!originalClearNewsDescribe) return nullptr;
    auto result = originalClearNewsDescribe(self, out, context, a2, a3, a4, a5, a6, a7, a8, a9);
    try {
        std::string key;
        if (self && out && customTooltipKey(self, key)) {
            bool present = localisationExists(key);
            if (present && renderCustomTooltip(key, out)) {
                static std::atomic<unsigned> logged{0};
                if (logged.fetch_add(1) < 8)
                    log("custom_effect_tooltip: rendered '%s'", key.c_str());
            } else {
                if (!present) {
                    static std::atomic<unsigned> missing{0};
                    if (missing.fetch_add(1) < 8)
                        log("custom_effect_tooltip: missing localisation '%s' - showing key", key.c_str());
                } else {
                    static std::atomic<unsigned> failed{0};
                    if (failed.fetch_add(1) < 4)
                        log("custom_effect_tooltip: renderer unavailable for '%s' - showing key", key.c_str());
                }
                std::string fallback = key;
                if (fallback.empty() || fallback.back() != '\n') fallback.push_back('\n');
                if (assignDescription)
                    assignDescription(out, fallback.data(), static_cast<uint32_t>(fallback.size()));
            }
        }
    } catch (...) {}
    return result;
}

void __fastcall clearNewsExecuteHook(void* self, void* /*unused*/, void* context, void* param) {
    if (!originalClearNewsExecute) return;
    try {
        std::string key;
        if (self && customTooltipKey(self, key)) {
            static std::atomic<unsigned> skipped{0};
            if (skipped.fetch_add(1) < 8)
                log("custom_effect_tooltip: execute skipped key='%s'", key.c_str());
            return;
        }
    } catch (...) {}
    originalClearNewsExecute(self, context, param);
}

void __fastcall executeHook(void* self, void* /*unused*/, void* context, void* param) {
    if (!originalExecute) return;
    auto previous = capture;
    capture = Capture{true, nullptr};
    uint32_t strength = kDefaultStrength;
    try {
        strength = desiredStrength(self);
    } catch (...) {}
    try {
        originalExecute(self, context, param);
    } catch (...) {
        log("subunit: execute threw");
    }
    capture.active = false;
    try {
        if (capture.regiment) {
            Ptr regiment = reinterpret_cast<Ptr>(capture.regiment);
            Ptr army = at<Ptr>(regiment + kArmyOffset);
            bool refreshed = false;
            uint32_t speed = 0;
            uint32_t org = 0;
            if (updateStats && army && at<Ptr>(army) == kArmyVtable &&
                at<Ptr>(army + kUnitStatsOffset)) {
                // Generic sub_unit creation skips CUnit::UpdateStats, leaving the
                // army's cached movement speed at 0 (unit panel shows 0kph).
                // Normal creation calls it after adding the subunit; do the same.
                updateStats(reinterpret_cast<void*>(army));
                refreshed = true;
                Ptr stats = at<Ptr>(army + kUnitStatsOffset);
                if (stats) speed = at<uint32_t>(stats + kStatsSpeedOffset);
                org = at<uint32_t>(regiment + kOrgOffset);
            }
            at<uint32_t>(regiment + kStrengthOffset) = strength;
            static std::atomic<unsigned> logged{0};
            if (logged.fetch_add(1) < 16) {
                if (refreshed)
                    log("subunit: created land unit with %u men (speed=%u, org=%u)", strength, speed, org);
                else
                    log("subunit: created land unit with %u men", strength);
            }
        }
    } catch (...) {}
    capture = previous;
}
}

void installSubUnitEffect() {
    Ptr executeSlot = addr(0xE2AB20);
    Ptr readSlot = addr(0xE2AB04);
    Ptr regimentSlot = addr(0xDF88A4);
    if (at<Ptr>(executeSlot) != addr(0x886410) ||
        at<Ptr>(readSlot) != addr(0x886DB0) ||
        at<Ptr>(regimentSlot) != addr(0x5BE350)) {
        log("subunit: unexpected effect hooks %08X/%08X/%08X - disabled",
            static_cast<unsigned>(at<Ptr>(executeSlot)),
            static_cast<unsigned>(at<Ptr>(readSlot)),
            static_cast<unsigned>(at<Ptr>(regimentSlot)));
        return;
    }
    originalExecute = reinterpret_cast<ExecuteFn>(at<Ptr>(executeSlot));
    originalRead = reinterpret_cast<ReadFn>(at<Ptr>(readSlot));
    originalRegName = reinterpret_cast<RegNameFn>(at<Ptr>(regimentSlot));
    Ptr executePatch = reinterpret_cast<Ptr>(&executeHook);
    Ptr readPatch = reinterpret_cast<Ptr>(&readHook);
    Ptr regimentPatch = reinterpret_cast<Ptr>(&regimentNameHook);
    if (!patch(reinterpret_cast<void*>(readSlot), &readPatch, sizeof(readPatch)) ||
        !patch(reinterpret_cast<void*>(regimentSlot), &regimentPatch, sizeof(regimentPatch)) ||
        !patch(reinterpret_cast<void*>(executeSlot), &executePatch, sizeof(executePatch))) {
        log("subunit: hook installation failed");
        return;
    }
    static const unsigned char expectedAssignText[4] = {0x55, 0x8B, 0xEC, 0x53};
    Ptr describeValue = at<Ptr>(addr(kDescribeSlot));
    Ptr assignTextAddr = addr(kAssignTextAddress);
    if (describeValue == addr(kDescribeAddress) &&
        std::memcmp(reinterpret_cast<const void*>(assignTextAddr),
                    expectedAssignText, sizeof(expectedAssignText)) == 0) {
        originalDescribe = reinterpret_cast<DescribeFn>(describeValue);
        assignDescription = reinterpret_cast<AssignTextFn>(assignTextAddr);
        Ptr descriptionPatch = reinterpret_cast<Ptr>(&describeHook);
        if (patch(reinterpret_cast<void*>(addr(kDescribeSlot)), &descriptionPatch, sizeof(descriptionPatch))) {
            log("subunit: description men text ready");
        } else {
            originalDescribe = nullptr;
            assignDescription = nullptr;
            log("subunit: description hook failed - text enrichment disabled");
        }
    } else {
        log("subunit: unexpected description hooks %08X/%08X - text enrichment disabled",
            static_cast<unsigned>(describeValue),
            static_cast<unsigned>(at<Ptr>(assignTextAddr)));
    }
    Ptr hiddenSlot = addr(kHiddenVtable) + kHiddenDescribeSlotOffset;
    if (at<Ptr>(hiddenSlot) == addr(kHiddenDescribeAddress)) {
        Ptr hiddenPatch = reinterpret_cast<Ptr>(&hiddenDescribeHook);
        if (patch(reinterpret_cast<void*>(hiddenSlot), &hiddenPatch, sizeof(hiddenPatch)))
            log("subunit: hidden effect descriptions suppressed");
        else
            log("subunit: hidden effect description hook failed");
    } else {
        log("subunit: unexpected hidden effect description %08X - suppression disabled",
            static_cast<unsigned>(at<Ptr>(hiddenSlot)));
    }
    static const unsigned char expectedLocalise[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8};
    static const unsigned char expectedFunction[3] = {0x55, 0x8B, 0xEC};
    Ptr clearNewsVtable = addr(kClearNewsVtable);
    Ptr clearDescribeSlot = clearNewsVtable + kClearNewsDescribeSlotOffset;
    Ptr clearExecuteSlot = clearNewsVtable + kClearNewsExecuteSlotOffset;
    Ptr localiseAddr = addr(kLocaliseAddress);
    Ptr settingsAddr = addr(kSettingsAddress);
    Ptr renderAddr = addr(kRenderAddress);
    Ptr locManagerAddr = addr(kLocManagerAddress);
    Ptr locExistsAddr = addr(kLocExistsAddress);
    if (at<Ptr>(clearDescribeSlot) == addr(kClearNewsDescribeAddress) &&
        at<Ptr>(clearExecuteSlot) == addr(kClearNewsExecuteAddress) &&
        std::memcmp(reinterpret_cast<const void*>(localiseAddr), expectedLocalise, sizeof(expectedLocalise)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(settingsAddr), expectedFunction, sizeof(expectedFunction)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(renderAddr), expectedFunction, sizeof(expectedFunction)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(locManagerAddr), expectedFunction, sizeof(expectedFunction)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(locExistsAddr), expectedFunction, sizeof(expectedFunction)) == 0) {
        originalClearNewsDescribe = reinterpret_cast<DescribeFn>(at<Ptr>(clearDescribeSlot));
        originalClearNewsExecute = reinterpret_cast<ExecuteFn>(at<Ptr>(clearExecuteSlot));
        localiseKey = reinterpret_cast<LocaliseFn>(localiseAddr);
        currentSettings = reinterpret_cast<SettingsFn>(settingsAddr);
        locationManager = reinterpret_cast<LocManagerFn>(locManagerAddr);
        Ptr clearDescribePatch = reinterpret_cast<Ptr>(&clearNewsDescribeHook);
        Ptr clearExecutePatch = reinterpret_cast<Ptr>(&clearNewsExecuteHook);
        bool describeOk = patch(reinterpret_cast<void*>(clearDescribeSlot), &clearDescribePatch, sizeof(clearDescribePatch));
        bool executeOk = patch(reinterpret_cast<void*>(clearExecuteSlot), &clearExecutePatch, sizeof(clearExecutePatch));
        if (describeOk && executeOk)
            log("subunit: custom effect tooltip ready");
        else
            log("subunit: custom effect tooltip hooks failed (%d/%d)", describeOk ? 1 : 0, executeOk ? 1 : 0);
    } else {
        log("subunit: unexpected custom tooltip hooks %08X/%08X - text disabled",
            static_cast<unsigned>(at<Ptr>(clearDescribeSlot)),
            static_cast<unsigned>(at<Ptr>(clearExecuteSlot)));
    }
    static const unsigned char expectedUpdateStats[9] = {
        0x55, 0x8B, 0xEC, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00};
    static const unsigned char expectedArgLoad[3] = {0x8B, 0x5D, 0x08};
    static const unsigned char expectedStatsLoad[6] = {0x8B, 0xBB, 0xA4, 0x00, 0x00, 0x00};
    static const unsigned char expectedRet4[3] = {0xC2, 0x04, 0x00};
    Ptr updateStatsAddr = addr(kUpdateStatsAddress);
    if (std::memcmp(reinterpret_cast<const void*>(updateStatsAddr),
                    expectedUpdateStats, sizeof(expectedUpdateStats)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(updateStatsAddr + 0x1C),
                    expectedArgLoad, sizeof(expectedArgLoad)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(updateStatsAddr + 0x21),
                    expectedStatsLoad, sizeof(expectedStatsLoad)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(updateStatsAddr + 0x15F),
                    expectedRet4, sizeof(expectedRet4)) == 0) {
        updateStats = reinterpret_cast<UpdateStatsFn>(updateStatsAddr);
        log("subunit: movement stats refresh ready");
    } else {
        log("subunit: unexpected UpdateStats at %08X - movement refresh disabled",
            static_cast<unsigned>(updateStatsAddr));
    }
    log("subunit: unit_value support ready (default=1000, max=100000)");
}
}
