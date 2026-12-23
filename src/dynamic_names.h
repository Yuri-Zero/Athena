#pragma once
#include <string>

namespace v2 {

// Installs the optional dynamic province/region name hooks. Must run after
// installSubUnitEffect(), because subunit.cpp validates the original
// localisation lookup prologue before any new hooks are added.
void installDynamicNames();

// Called from the engine's once-per-frame render path. Performs a throttled
// owner/culture scan and refreshes cached map province labels when needed.
void dynamicNamesFrame();

// Dynamic display-name helpers for callers that read cached names directly
// instead of calling the native getters. Returns an empty string when no
// culture-specific key applies (the caller should keep its normal fallback).
std::string dynamicRegionNameForState(void* state);
std::string dynamicProvinceNameForPid(unsigned provinceId);

} // namespace v2
