#pragma once
#include "../src/dynamic_map_labels.h"
#include <cassert>
#include <cstdio>

// In-memory 3.04 CN map with a wrapped tile ring. No game installation needed.
inline void testMapLabels() {
    using namespace v2;
    using namespace v2::map_labels;
    alignas(4) unsigned char manager[0x18d8]{}, tile[0x3c0]{};
    struct Label {
        unsigned char prefix[0x24]{};
        char buffer[16]{};
        unsigned length = 0, capacity = 15, spare = 0, pid = 0, flags = 1;
        int slot = -1;
        unsigned transform[5]{1, 2, 3, 4, 5};
        bool unchangedGeometry() const {
            for (unsigned i = 0; i < 5; ++i) if (transform[i] != i + 1) return false;
            return true;
        }
    } prague, duplicate, untouched, invalid;
    static_assert(sizeof(Label) == 0x60 && offsetof(Label, pid) == 0x40);
    const auto labels = reinterpret_cast<Ptr>(manager);
    const auto ring = reinterpret_cast<Ptr>(tile + 0x120);
    at<Ptr>(labels + 0x19c) = reinterpret_cast<Ptr>(tile);
    at<unsigned>(labels + 0x18c) = at<unsigned>(labels + 0x190) = 1;
    prague.pid = duplicate.pid = 625;
    untouched.pid = 620;
    invalid.pid = 626;
    prague.slot = 299;
    manager[0x2bc + 299 * 16] = manager[0x2bc + 298 * 16] = 1;
    Label* entries[] = { &untouched, &duplicate, &invalid, nullptr, &prague };
    at<Ptr>(ring + 4) = reinterpret_cast<Ptr>(entries);
    at<unsigned>(ring + 8) = 5;
    at<unsigned>(ring + 12) = 4;
    at<unsigned>(ring + 16) = 4;
    std::vector<State> states;
    std::string translation = "\xa1\xbe" "CZ" "\xa1\xbf" "Praha";
    unsigned rebuilds = 0;
    const auto scan = [&]() {
        return refresh(labels, 626, states,
            [&](unsigned pid, std::string& value) {
                assert(pid == 625 || pid == 620);
                if (pid != 625 || translation.empty()) return false;
                value = translation;
                return true;
            },
            [](unsigned pid) { assert(pid == 625); return "Player rename"; },
            [](void* target, const char* source, size_t length) {
                assert(length < 16);
                std::memcpy(target, source, length + 1);
                at<unsigned>(reinterpret_cast<Ptr>(target) + 0x10) = length;
            },
            [&](Ptr p) { assert(p == labels && manager[0x18d4]); ++rebuilds; });
    };
    assert(scan() == 2 && rebuilds == 1 && scan() == 0 && rebuilds == 1);
    assert(prague.slot == -1 && !manager[0x2bc + 299 * 16] && manager[0x2bc + 298 * 16]);
    assert(std::string(prague.buffer) == "[CZ]Praha" && std::string(duplicate.buffer) == "[CZ]Praha");
    assert(!untouched.length && !invalid.length && static_cast<unsigned char>(translation[0]) == 0xa1);
    // Engine rebuild at the same address. The next scan must see the change.
    prague.length = 0;
    assert(scan() == 1 && rebuilds == 2);
    translation = "Prag";
    assert(scan() == 2 && rebuilds == 3 && std::string(prague.buffer) == "Prag");
    translation.clear();
    duplicate.slot = 300;
    assert(scan() == 1 && states[625] == State::active);
    duplicate.slot = -1;
    assert(scan() == 1 && states[625] == State::native && scan() == 0 && rebuilds == 5);
    assert(std::string(prague.buffer) == "Player rename" && std::string(duplicate.buffer) == "Player rename");
    assert(prague.unchangedGeometry() && duplicate.unchangedGeometry());
    std::string adjacent = "\x81\xa1\xbe\xa1\xbf\xa1";
    const auto original = adjacent;
    useMapFont(adjacent);
    assert(adjacent == original);
    const char longText[] = "Long localised name";
    prague.capacity = prague.length = sizeof(longText) - 1;
    at<Ptr>(reinterpret_cast<Ptr>(prague.buffer)) = reinterpret_cast<Ptr>(longText);
    assert(replace(labels, reinterpret_cast<Ptr>(&prague), longText,
                   [](void*, const char*, size_t) { assert(false); }) == Result::unchanged);
    puts("OK dynamic map labels: GBK, position, texture slots, camera rebuild, rename and fallback");
}
