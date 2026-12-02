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
  const FuncEntry* table = nullptr;  // addr fields are offsets from tableBase, sorted; null: leaf-interpreted
  uint32_t count = 0;
  uint32_t tableBase = 0;    // base for relocatable modules, the link address for fixed ones
  bool relocatable = false;  // code reads Ctx::modBase (set while it runs)
  char name[16] = {};
};
// Registering a region drops every registered region it overlaps (memory reused by the game's heap).
void registerDynamicCode(const DynamicCode& code);
void unregisterDynamicCode(uint32_t base);
bool findDynamicCode(uint32_t addr, DynamicCode* out);  // copy of the region containing addr, if any
// Runs a tiny leaf function of a data-only overlay module (entry stubs returning pointers), see overlay.cpp.
void interpretLeaf(Ctx& c, uint32_t pc);

}  // namespace guest
