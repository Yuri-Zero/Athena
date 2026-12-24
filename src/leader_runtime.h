#pragma once
#include "v2.h"
#include "leader_save.h"

namespace v2 {
void installHistoricalLeaders();
void* createLeaderEffect(void* parent,void* node);
bool createLeaderTrigger(void* parent,void* node);
void restoreHistoricalLeaders(history::Roster records);
string saveHistoricalLeaders();
void historicalLeaderDay(int day) noexcept;
void onLeaderRemoved(Ptr country,unsigned nativeId) noexcept;
bool protectHistoricalLeader(Ptr leader) noexcept;
}
