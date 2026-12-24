#pragma once
#include "v2.h"
#include "historical_leaders.h"

namespace v2 {
history::Fields leaderDefinitionDefaults(string_view historicalId);
bool prepareLeaderDefinition(Ptr country,bool admiral,history::Fields& fields);
void finishLeaderDefinition(Ptr country,Ptr leader,bool admiral,const history::Fields& fields);
}

namespace v2::nativeLeader {
void install();
string_view name(Ptr leader);
// Arguments are native 3.04 CN strings (CP936). Prefer the object ID after
// creation. A name-only lookup intentionally fails on ambiguous matches.
Ptr find(Ptr country,unsigned id,string_view name={});
// Empty traits leave their slots unchanged. Prestige uses the game's fixed
// point representation (1000 = 1.000), with -1 meaning "leave unchanged".
bool update(Ptr leader,string_view personality,string_view background,int prestige);
bool detach(Ptr leader);
bool transfer(Ptr leader,Ptr source,Ptr destination);
bool kill(Ptr country,Ptr leader);
} // namespace v2::nativeLeader
