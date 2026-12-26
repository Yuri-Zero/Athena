#pragma once
#include "v2.h"

namespace v2::sg {
// Game thread only. Re-query after a country, interface or scenario change.
Ptr playerCountry() noexcept;
bool decisionTab() noexcept;

// The native country table reserves index 0 for an invalid country.
Ptr countryByIndex(int index) noexcept;
int countryIndex(string_view tag) noexcept;
}
