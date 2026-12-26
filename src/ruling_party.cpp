#include "v2.h"
#include "ruling_party.h"
#include "leader_runtime.h"
#include "flow_native.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <atomic>

// Globals referenced from the small naked assembly hooks below.
extern "C" {
uintptr_t g_rp_effect_resume = 0;
uintptr_t g_rp_trigger_resume = 0;
void* g_rp_is_name = nullptr;
void* g_rp_dispatch = nullptr;
uintptr_t g_rp_format_description = 0;
uintptr_t g_rp_desc_name = 0;
uintptr_t g_rp_desc_key = 0;
extern void* g_build_effect_creator;
extern void* g_country_effect_creator;
}

namespace v2 {
namespace {
using Ptr = uintptr_t;
using FactoryFn = void* (__thiscall*)(void*, void*, uint32_t);
using CNewsDescribeFn = void* (__thiscall*)(void*, void*, void*, void*, void*, void*, void*, void*, void*, void*, void*);
using OneArgFn = void (__stdcall*)(void*);
using LocalisePartyFn = void* (__stdcall*)(void*, void*);

constexpr Ptr kEffectFactoryAddress = 0x876B30;
constexpr Ptr kEffectFactoryResume = 0x876B36;
constexpr Ptr kTriggerFactoryAddress = 0x8B33E0;
constexpr Ptr kTriggerFactoryResume = 0x8B33E6;
constexpr Ptr kCNewsVtable = 0xE2C79C;
constexpr Ptr kCNewsDescribeAddress = 0x88FC70;
constexpr Ptr kFormatDescriptionAddress = 0x42C180;
constexpr Ptr kLocalisePartyNameAddress = 0x9790B0;
constexpr Ptr kRefreshPartyOneAddress = 0x51C890;
constexpr Ptr kRefreshPartyTwoAddress = 0x50EA30;
constexpr Ptr kDescriptionParamNameAddress = 0xDFBF14; // "NAME"
constexpr Ptr kDescriptionTemplateAddress = 0xE2A67C;  // "RIP_EFFECT"
constexpr Ptr kWorldAddress = 0x12587E4;
constexpr Ptr kCountryPartiesOffset = 0x83C;
constexpr Ptr kCountryRulingPartyOffset = 0x84C;
constexpr Ptr kPartyNameOffset = 0x30;
constexpr Ptr kProxyStringOffset = 0x20;
constexpr uint32_t kRulingPartyKeywordId = 0x636;
constexpr uint32_t kProxyKeywordId = 0x9DF; // clear_news_flag

CNewsDescribeFn originalCNewsDescribe = nullptr;
alignas(8) Ptr rulingVtable[16]{};
bool cloneReady = false;
void* rulingEffectFactoryTrampoline();

bool __fastcall isRulingPartyName(void* node) {
    if (!node) return false;
    const char* name = reinterpret_cast<const char*>(reinterpret_cast<Ptr>(node) + 0x24);
    static constexpr char target[] = "ruling_party_name";
    for (size_t i = 0; i < sizeof(target); ++i) {
        char c = name[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        if (c != target[i]) return false;
    }
    return true;
}

Ptr contextCountry(void* context) {
    if (!context) return 0;
    Ptr world = at<Ptr>(addr(kWorldAddress));
    if (!world) return 0;
    Ptr countries = at<Ptr>(world + 4);
    if (!countries) return 0;
    uint32_t index = at<uint32_t>(reinterpret_cast<Ptr>(context) + 0xc);
    uint32_t count = at<uint32_t>(world);
    if (index >= count) return 0;
    return at<Ptr>(countries + index * 4);
}

std::string readGameString(Ptr object, uint32_t offset) {
    if (!object) return {};
    Ptr s = object + offset;
    uint32_t size = at<uint32_t>(s + 0x10);
    uint32_t capacity = at<uint32_t>(s + 0x14);
    if (!size || size > 0x1000 || capacity < size) return {};
    Ptr data = capacity >= 0x10 ? at<Ptr>(s) : s;
    if (!data) return {};
    return std::string(reinterpret_cast<const char*>(data), size);
}

Ptr findPartyByName(Ptr country, const std::string& name) {
    if (!country || name.empty()) return 0;
    Ptr node = at<Ptr>(country + kCountryPartiesOffset);
    for (int i = 0; node && i < 4096; ++i) {
        Ptr party = at<Ptr>(node);
        if (party && readGameString(party, kPartyNameOffset) == name) return party;
        node = at<Ptr>(node + 8);
    }
    return 0;
}

// 0x42c180 builds a localised effect description from (param name, template key,
// out, value). It takes its first two inputs in ECX/EDX and two cdecl stack args.
__declspec(naked) void __cdecl rulingFormatDescriptionThunk(void*, void*) {
    __asm {
        mov eax, dword ptr [esp+8]
        mov edx, dword ptr [esp+4]
        push eax
        push edx
        mov ecx, dword ptr [g_rp_desc_name]
        mov edx, dword ptr [g_rp_desc_key]
        call dword ptr [g_rp_format_description]
        add esp, 8
        ret
    }
}

void* __fastcall rulingDescribeHook(void* self, void* /*unused*/, void* out, void* context,
                                    void* a2, void* a3, void* a4, void* a5,
                                    void* a6, void* a7, void* a8, void* a9) {
    if (!originalCNewsDescribe) return nullptr;
    auto result = originalCNewsDescribe(self, out, context, a2, a3, a4, a5, a6, a7, a8, a9);
    try {
        if (self && out) {
            std::string name = readGameString(reinterpret_cast<Ptr>(self), kProxyStringOffset);
            Ptr country = contextCountry(context);
            Ptr party = findPartyByName(country, name);
            if (party) {
                alignas(8) unsigned char localized[0x20]{};
                *reinterpret_cast<uint32_t*>(localized + 0x10) = 0;
                *reinterpret_cast<uint32_t*>(localized + 0x14) = 0x0F;
                auto localise = reinterpret_cast<LocalisePartyFn>(addr(kLocalisePartyNameAddress));
                localise(reinterpret_cast<void*>(party), localized);
                uint32_t size = *reinterpret_cast<const uint32_t*>(localized + 0x10);
                uint32_t capacity = *reinterpret_cast<const uint32_t*>(localized + 0x14);
                if (size) {
                    auto format = reinterpret_cast<void (__cdecl*)(void*, void*)>(&rulingFormatDescriptionThunk);
                    format(out, localized);
                    static std::atomic<unsigned> described{0};
                    if (described.fetch_add(1) < 8)
                        log("ruling_party_name: description for '%s'", name.c_str());
                }
                if (capacity >= 0x10) {
                    Ptr data = *reinterpret_cast<const Ptr*>(localized);
                    if (data) {
                        if (auto release = reinterpret_cast<void (__cdecl*)(void*)>(addr(0xAAE91B)))
                            release(reinterpret_cast<void*>(data));
                    }
                }
            }
        }
    } catch (...) {}
    return result;
}

void __fastcall rulingExecuteHook(void* self, void* /*unused*/, void* context, void* /*param*/) {
    try {
        if (!self) return;
        std::string name = readGameString(reinterpret_cast<Ptr>(self), kProxyStringOffset);
        if (name.empty()) return;
        Ptr country = contextCountry(context);
        if (!country) {
            static std::atomic<unsigned> noCountry{0};
            if (noCountry.fetch_add(1) < 4)
                log("ruling_party_name: no country in execution context for '%s'", name.c_str());
            return;
        }
        Ptr party = findPartyByName(country, name);
        if (!party) {
            static std::atomic<unsigned> missing{0};
            if (missing.fetch_add(1) < 8)
                log("ruling_party_name: party '%s' not found", name.c_str());
            return;
        }
        Ptr previous = at<Ptr>(country + kCountryRulingPartyOffset);
        std::string oldName = previous ? readGameString(previous, kPartyNameOffset) : std::string{};
        char tag[4] = {0, 0, 0, 0};
        for (int i = 0; i < 3; ++i) tag[i] = static_cast<char>(at<uint8_t>(country + 0x1c + i));
        at<Ptr>(country + kCountryRulingPartyOffset) = party;
        if (auto refresh = reinterpret_cast<OneArgFn>(addr(kRefreshPartyOneAddress)))
            refresh(reinterpret_cast<void*>(country));
        if (auto refresh = reinterpret_cast<OneArgFn>(addr(kRefreshPartyTwoAddress)))
            refresh(reinterpret_cast<void*>(country));
        std::string nowName;
        if (Ptr now = at<Ptr>(country + kCountryRulingPartyOffset); now)
            nowName = readGameString(now, kPartyNameOffset);
        static std::atomic<unsigned> switched{0};
        if (switched.fetch_add(1) < 16)
            log("ruling_party_name: switched %s '%s' -> '%s' (now '%s')",
                tag, oldName.c_str(), name.c_str(), nowName.c_str());
    } catch (...) {
        log("ruling_party_name: exception while switching ruling party");
    }
}

bool prepareRulingProxy(void* object) {
    if (!object || !cloneReady) return false;
    Ptr obj = reinterpret_cast<Ptr>(object);
    if (at<Ptr>(obj) != addr(kCNewsVtable)) {
        log("ruling_party_name: unexpected proxy vtable %08X", static_cast<unsigned>(at<Ptr>(obj)));
        return false;
    }
    at<Ptr>(obj) = reinterpret_cast<Ptr>(&rulingVtable[1]);
    at<uint32_t>(obj + 0x18) = kRulingPartyKeywordId;
    return true;
}

void* __cdecl createRulingEffect(void* parent, void* node) {
    try {
        void* object = callOriginalEffectFactory(parent, node, kProxyKeywordId);
        if (!object) {
            log("ruling_party_name: proxy effect factory returned null");
            return nullptr;
        }
        if (!prepareRulingProxy(object))
            log("ruling_party_name: proxy object left unmarked");
        return object;
    } catch (...) {
        log("ruling_party_name: exception in effect factory helper");
        return nullptr;
    }
}

void* __cdecl effectFactoryDispatch(void* parent, void* node) {
    try {
        if (isRulingPartyName(node)) return createRulingEffect(parent, node);
        if (auto object=flow::effect(parent,node)) return object;
        if (auto object=createLeaderEffect(parent,node)) return object;
        if (g_country_effect_creator) {
            using CreatorFn = void* (__cdecl*)(void*, void*);
            auto creator = reinterpret_cast<CreatorFn>(g_country_effect_creator);
            if (void* object = creator(parent, node)) return object;
        }
        if (g_build_effect_creator) {
            using CreatorFn = void* (__cdecl*)(void*, void*);
            auto creator = reinterpret_cast<CreatorFn>(g_build_effect_creator);
            if (void* object = creator(parent, node)) return object;
        }
    } catch (...) {
        log("ruling_party_name: exception in effect dispatcher");
    }
    return nullptr;
}

// Keep the stock prologue so the original factory body can be re-entered either
// directly (normal keys) or through a trampoline (proxy creation).
__declspec(naked) void* rulingEffectFactoryTrampoline() {
    __asm {
        push ebp
        mov ebp, esp
        and esp, -8
        jmp dword ptr [g_rp_effect_resume]
    }
}

__declspec(naked) void* rulingEffectFactoryHook() {
    __asm {
        cmp dword ptr [esp+8], 0Fh
        jne normal
        push ecx
        push edx
        push dword ptr [esp+0Ch]
        push dword ptr [esp+8]
        call dword ptr [g_rp_dispatch]
        add esp, 8
        pop edx
        pop ecx
        test eax, eax
        je normal
        ret 8
    normal:
        push ebp
        mov ebp, esp
        and esp, -8
        jmp dword ptr [g_rp_effect_resume]
    }
}

__declspec(naked) void rulingTriggerFactoryTrampoline() {
    __asm {
        push ebp
        mov ebp, esp
        and esp, -8
        jmp dword ptr [g_rp_trigger_resume]
    }
}

static bool __cdecl extensionTrigger(void* parent,void* node){
    return flow::trigger(parent,node) || createCosmeticTrigger(parent,node) || createLeaderTrigger(parent,node);
}

__declspec(naked) void* rulingTriggerFactoryHook() {
    __asm {
        cmp dword ptr [esp+8], 0Fh
        jne normal
        push ecx
        push edx
        push dword ptr [esp+0Ch]
        push dword ptr [esp+8]
        call extensionTrigger
        add esp, 8
        test al, al
        je checkParty
        pop edx
        pop ecx
        ret 8
    checkParty:
        mov ecx, dword ptr [esp+0Ch]
        call dword ptr [g_rp_is_name]
        pop edx
        pop ecx
        test al, al
        je normal
        mov dword ptr [esp+8], 636h
    normal:
        push ebp
        mov ebp, esp
        and esp, -8
        jmp dword ptr [g_rp_trigger_resume]
    }
}

bool patchFactoryEntry(Ptr address, void* hook) {
    static const unsigned char expected[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8};
    if (std::memcmp(reinterpret_cast<const void*>(address), expected, sizeof(expected)) != 0) return false;
    unsigned char code[6] = {0xE9};
    Ptr relative = reinterpret_cast<Ptr>(hook) - address - 5;
    std::memcpy(code + 1, &relative, 4);
    code[5] = 0x90;
    return patch(reinterpret_cast<void*>(address), code, sizeof(code));
}

} // namespace

void* callOriginalEffectFactory(void* parent, void* node, uint32_t key) {
    using Fn = void* (__thiscall*)(void*, void*, uint32_t);
    auto factory = reinterpret_cast<Fn>(&rulingEffectFactoryTrampoline);
    return factory(parent, node, key);
}

void callOriginalTriggerFactory(void* parent,void* node,uint32_t key) {
    using TriggerFn = void (__thiscall*)(void*, void*, uint32_t);
    reinterpret_cast<TriggerFn>(&rulingTriggerFactoryTrampoline)(parent,node,key);
}

void installRulingParty() {
    const Ptr effectFactory = addr(kEffectFactoryAddress);
    const Ptr triggerFactory = addr(kTriggerFactoryAddress);
    Ptr originalCNewsVtable = addr(kCNewsVtable);
    auto* vtable = reinterpret_cast<Ptr*>(originalCNewsVtable);
    originalCNewsDescribe = reinterpret_cast<CNewsDescribeFn>(addr(kCNewsDescribeAddress));
    rulingVtable[0] = at<Ptr>(addr(kCNewsVtable) - 4);
    for (int i = 0; i < 14; ++i) rulingVtable[i + 1] = vtable[i];
    rulingVtable[1 + 9] = reinterpret_cast<Ptr>(&rulingDescribeHook);
    rulingVtable[1 + 11] = reinterpret_cast<Ptr>(&rulingExecuteHook);
    cloneReady = true;

    g_rp_effect_resume = addr(kEffectFactoryResume);
    g_rp_trigger_resume = addr(kTriggerFactoryResume);
    g_rp_is_name = reinterpret_cast<void*>(&isRulingPartyName);
    g_rp_dispatch = reinterpret_cast<void*>(&effectFactoryDispatch);
    g_rp_format_description = addr(kFormatDescriptionAddress);
    g_rp_desc_name = addr(kDescriptionParamNameAddress);
    g_rp_desc_key = addr(kDescriptionTemplateAddress);

    const bool effectOk = patchFactoryEntry(effectFactory, reinterpret_cast<void*>(&rulingEffectFactoryHook));
    const bool triggerOk = patchFactoryEntry(triggerFactory, reinterpret_cast<void*>(&rulingTriggerFactoryHook));
    if (effectOk && triggerOk)
        log("ruling_party_name: effect and trigger hooks ready");
    else
        log("ruling_party_name: hooks failed (effect=%d trigger=%d)",
            effectOk ? 1 : 0, triggerOk ? 1 : 0);
}
} // namespace v2
