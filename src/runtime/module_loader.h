#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace guest {

std::string defaultModulePath();  // MGTT_MODULE, else mgtt_game.dll next to the executable
bool loadGameModule(const std::string& path, std::string* error);
void unloadGameModule();  // before any guest code ran
// Guest address of an SDK symbol the module was built with (FATAL if missing).
uint32_t moduleSymbol(const char* name);
const char* moduleDolHash();  // of the DOL the loaded module was recompiled from
struct GameModule;
const GameModule* loadedModule();  // null before loadGameModule
std::string dolHash(const uint8_t* data, size_t size);  // same FNV-1a 64 as the recompiler

}  // namespace guest
