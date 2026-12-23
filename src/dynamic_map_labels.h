#pragma once
#include "v2.h"
#include <cstring>
#include <string>
#include <vector>

namespace v2::map_labels {

// Victoria II 3.04 CN. The 56px map font maps both GBK corner brackets
// to the missing-glyph diamond. Only substitute on character boundaries.
inline void useMapFont(std::string& name) {
    size_t write = 0;
    for (size_t i = 0; i < name.size();) {
        const unsigned char first = static_cast<unsigned char>(name[i++]);
        if (first >= 0x81 && first <= 0xfe && i < name.size()) {
            const unsigned char second = static_cast<unsigned char>(name[i]);
            if (first == 0xa1 && (second == 0xbe || second == 0xbf)) {
                name[write++] = second == 0xbe ? '[' : ']';
                ++i;
                continue;
            }
            if (second >= 0x40 && second != 0x7f && second <= 0xfe) {
                name[write++] = static_cast<char>(first);
                name[write++] = name[i++];
                continue;
            }
        }
        name[write++] = static_cast<char>(first);
    }
    name.resize(write);
}

// 0x7F2480 builds a ring of label pointers per map tile. Walk the live
// rings every scan: map rebuilds can replace them without replacing the map.
// Never retain a native label pointer across frames.
template<class Visitor>
void visit(Ptr labels, unsigned provinceCount, Visitor&& visitor) {
    const unsigned columns = at<unsigned>(labels + 0x18c);
    const unsigned rows = at<unsigned>(labels + 0x190);
    const Ptr tiles = at<Ptr>(labels + 0x19c);
    if (!tiles || !columns || !rows || columns > 65536 / rows) return;
    for (unsigned tile = 0; tile < columns * rows; ++tile) {
        const Ptr ring = tiles + tile * 0x3c0 + 0x120;
        const unsigned count = at<unsigned>(ring + 0x10);
        if (!count) continue;
        const Ptr entries = at<Ptr>(ring + 4);
        const unsigned capacity = at<unsigned>(ring + 8);
        unsigned index = at<unsigned>(ring + 0xc);
        if (!entries || count > provinceCount || count > capacity ||
            capacity > 65536 || index >= capacity) continue;
        for (unsigned i = 0; i < count; ++i) {
            const Ptr label = at<Ptr>(entries + 4 * index);
            if (++index == capacity) index = 0;
            if (!label) continue;
            const unsigned pid = at<unsigned>(label + 0x40);
            if (pid && pid < provinceCount) visitor(pid, label);
        }
    }
}

// A native rename also moves the label (0x7F18B0) and writes the template
// that gets saved. For a display override, change only the label's live
// string and retire its texture slot. Keep position/rotation/scale at
// +0x4c..+0x5f unchanged and let 0x7F1BE0 rebuild visible textures once.
constexpr Ptr kRebuildVisible = 0x7F1BE0;
constexpr int kSlotCount = 300;
enum class Result { retry, unchanged, written };

template<class Assign>
Result replace(Ptr labels, Ptr label, const std::string& name, Assign assign) {
    if (name.empty() || name.size() > 0x1000) return Result::retry;
    const Ptr text = label + 0x24;
    const unsigned size = at<unsigned>(text + 0x10);
    const unsigned capacity = at<unsigned>(text + 0x14);
    if (capacity < 15 || capacity < size || size > 0x1000) return Result::retry;
    const Ptr bytes = capacity < 16 ? text : at<Ptr>(text);
    if (!bytes) return Result::retry;
    if (size == name.size() && !std::memcmp(reinterpret_cast<const void*>(bytes), name.data(), size))
        return Result::unchanged;
    int& slot = at<int>(label + 0x48);
    if (slot < -1 || slot >= kSlotCount) return Result::retry;
    assign(reinterpret_cast<void*>(text), name.data(), name.size());
    if (slot >= 0) {
        at<unsigned char>(labels + 0x2bc + slot * 16) = 0;
        slot = -1;
    }
    return Result::written;
}

// Track only the provinces for which a fallback may be needed. Leave ordinary
// labels alone, even when other game code changes them independently.
enum class State : unsigned char { native, active, restored, retry };

template<class Resolve, class Fallback, class Assign, class Rebuild>
unsigned refresh(Ptr labels, unsigned count, std::vector<State>& states,
                 Resolve resolve, Fallback fallback, Assign assign, Rebuild rebuild) {
    states.resize(count);
    unsigned changed = 0;
    std::string name;
    visit(labels, count, [&](unsigned pid, Ptr label) {
        State& state = states[pid];
        const bool dynamic = resolve(pid, name);
        if (dynamic) {
            useMapFont(name);
            state = State::active;
        } else {
            if (state == State::native) return;
            name = fallback(pid);
        }
        const Result result = replace(labels, label, name, assign);
        if (result == Result::written) ++changed;
        // All copies of a label must have been restored before forgetting it.
        if (!dynamic && state != State::retry)
            state = result == Result::retry ? State::retry : State::restored;
    });
    for (State& state : states) {
        if (state == State::restored) state = State::native;
        if (state == State::retry) state = State::active;
    }
    if (changed) {
        at<unsigned char>(labels + 0x18d4) = 1;
        rebuild(labels);
    }
    return changed;
}

} // namespace v2::map_labels
