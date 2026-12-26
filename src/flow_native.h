#pragma once
#include "v2.h"
#include "flow_store.h"

namespace v2::flow {
void install();
string compile(string_view text,const wchar_t* path);
string aiDecision();
void* effect(void* parent,void* node);
bool trigger(void* parent,void* node);
void restore(State value);
string save();
string argument(Ptr context,string_view input);
}
