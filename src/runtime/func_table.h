// Address -> recompiled function table (provided by the game module).
#pragma once

#include "ctx.h"

namespace guest {

struct FuncEntry {
  uint32_t addr;
  Fn fn;
};

extern const FuncEntry* g_funcTable;  // sorted by addr
extern uint32_t g_funcTableSize;
extern uint32_t g_entryPoint;

Fn lookupFunc(uint32_t addr);

// Code the game loads at run time (Mario Golf's overlay modules): a region of guest memory whose
// recompiled functions are keyed by offset from the load address. lookupFunc falls back to these
// when the static (DOL) table has no entry. Registered when the game's loader places a module.
struct DynamicCode {
  uint32_t base = 0, size = 0;
  const FuncEntry* table = nullptr;  // addr fields are offsets from base, sorted
  uint32_t count = 0;
  const char* name = "";
};
void registerDynamicCode(const DynamicCode& code);
void unregisterDynamicCode(uint32_t base);
const DynamicCode* findDynamicCode(uint32_t addr);  // region containing addr, if any

}  // namespace guest
