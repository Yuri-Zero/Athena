#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace v2 {
// kill_leader takes an integer ID. To pass a leader name through the stock
// engine we rewrite Kill_leader_name to kill_leader with a synthetic ID from
// this range, remember the name here, and resolve it again when the effect
// runs. Real leader IDs are allocated sequentially from 1, so this range is
// safely above them. All IDs have six digits, so a replacement always fits
// in the original "Kill_leader_name = value" text.
inline constexpr uint32_t leaderNameBase = 100000;
inline constexpr uint32_t leaderNameSpan = 900000;

inline std::mutex leaderNameMutex;
inline std::unordered_map<std::string, uint32_t> leaderNameIds;
inline std::unordered_map<uint32_t, std::string> leaderIdNames;

inline uint32_t leaderNameId(std::string_view name) {
    std::lock_guard<std::mutex> lock(leaderNameMutex);
    std::string key(name);
    auto found = leaderNameIds.find(key);
    if (found != leaderNameIds.end()) return found->second;
    uint32_t hash = 2166136261u;
    for (unsigned char c : name) {
        hash ^= c;
        hash *= 16777619u;
    }
    uint32_t id = leaderNameBase + hash % leaderNameSpan;
    while (leaderIdNames.find(id) != leaderIdNames.end()) {
        ++id;
        if (id == leaderNameBase + leaderNameSpan) id = leaderNameBase;
    }
    leaderNameIds.emplace(std::move(key), id);
    leaderIdNames.emplace(id, std::string(name));
    return id;
}

inline bool leaderNameFromId(uint32_t id, std::string& name) {
    std::lock_guard<std::mutex> lock(leaderNameMutex);
    auto found = leaderIdNames.find(id);
    if (found == leaderIdNames.end()) return false;
    name = found->second;
    return true;
}
}
