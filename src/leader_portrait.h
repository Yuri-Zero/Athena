#pragma once
#include "v2.h"

namespace v2 {
// A DDS stem below gfx/interface/leaders, optionally with folder and extension.
// Skip the setter for definitions without a portrait to keep the native choice.
bool validLeaderPortrait(string_view picture);
bool setLeaderPortrait(Ptr leader,string_view picture);
void installLeaderPortrait();
string historicalLeaderTooltip(Ptr leader);
}
