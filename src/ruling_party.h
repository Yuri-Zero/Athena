#pragma once
#include <cstdint>

namespace v2 {
// Adds the ruling_party_name effect (set ruling party by party name) and
// trigger (compare current ruling party name), without touching the script
// lexer or disk files.
void installRulingParty();

// Native factories append an object to the parent. Only the effect factory
// also returns the new object. These wrappers bypass our keyword dispatch.
void callOriginalTriggerFactory(void* parent, void* node, uint32_t key);
void* callOriginalEffectFactory(void* parent, void* node, uint32_t key);
}
