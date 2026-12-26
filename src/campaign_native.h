#pragma once
#include "v2.h"
#include "campaign.h"

namespace v2::campaign {
bool execute(Op op,const Fields& fields,Ptr country,Ptr destination,Ptr context,Ptr param,
             history::Roster& roster,string& error);
}
