#pragma once
#include "v2.h"

namespace v2::sg {
// Register UTF-8 statements (without enclosing braces) before decisions load.
// Identical statements of the same kind share an ID. Failure returns -1.
bool installNative();
int registerNative(bool effect,string_view script);
// Append the returned CP936 text to one virtual decisions file.
string nativeDecisions();

// Game thread only. Preflight all affected blocks before applying NOT or
// executing a sequence; a skipped native keyword must invalidate the group.
bool nativeReady(int id);
bool nativeCheck(int id,Ptr country);
bool nativeExecute(int id,Ptr country);
}
