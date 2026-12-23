#pragma once
#include <cstdint>

namespace v2 {
// Adds the ruling_party_name effect (set ruling party by party name) and
// trigger (compare current ruling party name), without touching the script
// lexer or disk files.
void installRulingParty();

// Calls the stock effect factory (0x876b30) through the plugin's trampoline.
// Used by other modules that need to create carrier effect objects.
void* callOriginalEffectFactory(void* parent, void* node, uint32_t key);
}
