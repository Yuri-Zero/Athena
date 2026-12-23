#include "v2.h"
#include "leader_names.h"
#include <atomic>
#include <string>

namespace v2 {
namespace {
using ExecuteFn = void (__thiscall*)(void*, void*, void*);
using DescribeFn = void* (__thiscall*)(void*, void*, void*, void*, void*, void*, void*, void*, void*, void*, void*);

ExecuteFn originalExecute = nullptr;
DescribeFn originalDescribe = nullptr;

string_view leaderText(Ptr leader) {
    if (!leader) return {};
    auto size = at<uint32_t>(leader + 0xa4);
    auto capacity = at<uint32_t>(leader + 0xa8);
    if (!size || capacity < size || size > 0x1000) return {};
    auto data = capacity >= 16 ? at<Ptr>(leader + 0x94) : leader + 0x94;
    if (!data) return {};
    return {(const char*)data, size};
}

// Context objects in CKillLeaderEffect carry a country index at +0xC.
// This mirrors the lookup done by the stock executor.
Ptr contextCountry(void* context) {
    if (!context) return 0;
    auto world = at<Ptr>(addr(0x12587e4));
    if (!world) return 0;
    auto countries = at<Ptr>(world + 4);
    if (!countries) return 0;
    auto index = at<uint32_t>((Ptr)context + 0xc);
    if (index >= 0x10000) return 0;
    return at<Ptr>(countries + index * 4);
}

// A country keeps its leaders in a list at +0xBD4: [node] is the leader,
// [node+8] is the next node. This is the same list the stock effect searches.
Ptr findLeader(Ptr country, string_view name) {
    if (!country || name.empty()) return 0;
    auto node = at<Ptr>(country + 0xbd4);
    for (unsigned i = 0; node && i < 4096; ++i) {
        auto leader = at<Ptr>(node);
        if (leader && leaderText(leader) == name) return leader;
        node = at<Ptr>(node + 8);
    }
    return 0;
}

enum class Lookup { Normal, Resolved, Missing };

struct Resolution {
    Lookup state = Lookup::Normal;
    std::string name;
    uint32_t leaderId = 0;
    uint32_t syntheticId = 0;
    const char* reason = nullptr;
};

Resolution resolve(void* self, void* context) {
    Resolution result;
    if (!self) return result;
    uint32_t stored = at<uint32_t>((Ptr)self + 0x20);
    uint32_t id = stored / 1000;
    if (id < leaderNameBase || id >= leaderNameBase + leaderNameSpan) return result;
    result.state = Lookup::Missing;
    result.syntheticId = id;
    if (!leaderNameFromId(id, result.name)) {
        result.reason = "name mapping missing";
        return result;
    }
    auto country = contextCountry(context);
    if (!country) {
        result.reason = "country not found in effect context";
        return result;
    }
    auto leader = findLeader(country, result.name);
    if (!leader) {
        result.reason = "leader not found in country";
        return result;
    }
    result.leaderId = at<uint32_t>(leader + 0xc);
    result.state = Lookup::Resolved;
    return result;
}

static void __fastcall executeHook(void* self, void* /*unused*/, void* context, void* param) {
    try {
        auto r = resolve(self, context);
        if (r.state == Lookup::Normal) {
            originalExecute(self, context, param);
            return;
        }
        if (r.state != Lookup::Resolved) {
            if (r.name.empty())
                log("kill_leader_name: skipped synthetic id %u (%s)", r.syntheticId, r.reason ? r.reason : "unknown");
            else
                log("kill_leader_name: skipped '%s' (%s)", r.name.c_str(), r.reason ? r.reason : "unknown");
            return;
        }
        auto old = at<uint32_t>((Ptr)self + 0x20);
        at<uint32_t>((Ptr)self + 0x20) = r.leaderId * 1000u;
        log("kill_leader_name: %s -> leader id %u", r.name.c_str(), r.leaderId);
        originalExecute(self, context, param);
        at<uint32_t>((Ptr)self + 0x20) = old;
    } catch (...) {
        log("kill_leader_name: exception in execute hook");
    }
}

static void* __fastcall describeHook(void* self, void* /*unused*/, void* out, void* context,
                                     void* a2, void* a3, void* a4, void* a5,
                                     void* a6, void* a7, void* a8, void* a9) {
    static std::atomic<unsigned> logged{0};
    try {
        auto r = resolve(self, context);
        if (r.state == Lookup::Resolved) {
            auto old = at<uint32_t>((Ptr)self + 0x20);
            at<uint32_t>((Ptr)self + 0x20) = r.leaderId * 1000u;
            auto result = originalDescribe(self, out, context, a2, a3, a4, a5, a6, a7, a8, a9);
            at<uint32_t>((Ptr)self + 0x20) = old;
            if (logged.fetch_add(1) < 4)
                log("kill_leader_name description: %s -> leader id %u", r.name.c_str(), r.leaderId);
            return result;
        }
        if (r.state == Lookup::Missing && logged.fetch_add(1) < 4) {
            if (r.name.empty())
                log("kill_leader_name description skipped synthetic id %u (%s)", r.syntheticId, r.reason ? r.reason : "unknown");
            else
                log("kill_leader_name description skipped '%s' (%s)", r.name.c_str(), r.reason ? r.reason : "unknown");
        }
    } catch (...) {}
    return originalDescribe(self, out, context, a2, a3, a4, a5, a6, a7, a8, a9);
}
}

void installLeaderNameEffect() {
    // CKillLeaderEffect vtable: slot 9 = description (0x88C0E0),
    // slot 11 = execute (0x88BFD0) in the verified 3.04 CN image.
    constexpr Ptr describeSlot = 0xE2B344;
    constexpr Ptr executeSlot = 0xE2B34C;
    auto execute = at<Ptr>(addr(executeSlot));
    auto describe = at<Ptr>(addr(describeSlot));
    if (execute != addr(0x88BFD0) || describe != addr(0x88C0E0)) {
        log("kill_leader_name: unexpected effect hooks %08X/%08X - disabled",
            (unsigned)execute, (unsigned)describe);
        return;
    }
    originalExecute = reinterpret_cast<ExecuteFn>(execute);
    originalDescribe = reinterpret_cast<DescribeFn>(describe);
    Ptr hook = reinterpret_cast<Ptr>(&executeHook);
    if (!patch((void*)addr(executeSlot), &hook, sizeof(hook))) {
        originalExecute = nullptr;
        log("kill_leader_name: execute hook failed");
        return;
    }
    Ptr descriptionHook = reinterpret_cast<Ptr>(&describeHook);
    if (!patch((void*)addr(describeSlot), &descriptionHook, sizeof(descriptionHook))) {
        originalDescribe = nullptr;
        log("kill_leader_name: description hook failed");
    }
    log("kill_leader_name: effect hooks ready");
}
}
