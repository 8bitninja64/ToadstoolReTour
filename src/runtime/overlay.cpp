// Mario Golf's run-time code modules (overlays, docs/OVERLAYS.md): registering their recompiled code
// when the game loads them, and a tiny interpreter for the leaf functions of data-only modules.
//
// LoadFile (8000B214: id, &size, dest) decompresses a disc file and, for type-2 files, applies its
// relocations. Its post-hook sees the final image before the module's constructors run:
//  - a module the game module was recompiled with (config/overlays.txt) registers its function table,
//    after its unrelocated code words were compared with the build's;
//  - any other type-2 file (asset containers: entry stubs returning a pointer to their data) registers a
//    leaf-interpreted region.
// The heap free functions unregister a module whose block is freed; registering a region drops any
// region it overlaps (the fixed region 0x80400000 is reused by the heap without a free).
#include "disc.h"
#include "func_table.h"
#include "hle.h"
#include "log.h"
#include "module_abi.h"
#include "module_loader.h"

#include <cstdio>
#include <cstring>

using hle::arg;

namespace {

std::string pathForId(uint32_t id) {
  uint32_t n = id >> 1;
  char p[6] = {char('A' + n / 676), '/', char('A' + n / 26 % 26), '/', char('A' + n % 26), 0};
  return p;
}

// Header of a disc file: type byte (1 LZ, 2 LZ + relocations) and decompressed size.
bool fileHeader(uint32_t id, uint8_t* type, uint32_t* size) {
  std::string path = pathForId(id);
  for (const DiscFile& f : g_disc.files()) {
    if (f.path != path) continue;
    uint8_t h[4];
    if (f.size < 4 || !g_disc.read(f.offset, h, 4)) return false;
    *type = h[0];
    *size = (uint32_t)h[1] << 16 | h[2] << 8 | h[3];
    return true;
  }
  return false;
}

const guest::OverlayModule* findOverlay(uint32_t id) {
  const guest::GameModule* m = guest::loadedModule();
  if (!m) return nullptr;
  for (uint32_t i = 0; i < m->overlayCount; i++) {
    if (m->overlays[i].fileId == id && m->overlays[i].tag[0]) return &m->overlays[i];
  }
  return nullptr;
}

}  // namespace

// Post-hook of LoadFile: r3 = buffer (0 on failure; the ARAM-cache probe uses -1), r4 = id,
// r5 = size out pointer, r6 = destination (0: heap).
HLE(OverlayLoaded) {
  uint32_t buf = c.r[3], id = c.r[4];
  if (buf == 0 || buf == 0xFFFFFFFFu || (int32_t)id < 0 || !(id & 1)) return;
  if (const guest::OverlayModule* o = findOverlay(id)) {
    uint32_t tableBase = o->relocatable ? buf : o->linkBase;
    if (!o->relocatable && buf != o->linkBase) {
      logf(LogLevel::Fatal, "fixed module %s loaded at %08X, linked at %08X", o->tag, buf, o->linkBase);
      return;
    }
    for (uint32_t k = 0; k < o->checkCount; k++) {
      uint32_t w = guest::rd32(buf + o->check[k].offset);
      if (w != o->check[k].word) {
        logf(LogLevel::Fatal, "module %s at %08X: word +%X is %08X, recompiled from %08X (different disc?)", o->tag,
             buf, o->check[k].offset, w, o->check[k].word);
        return;
      }
    }
    guest::DynamicCode d;
    d.base = buf;
    d.size = o->imageSize;
    d.table = o->table;
    d.count = o->count;
    d.tableBase = tableBase;
    d.relocatable = o->relocatable != 0;
    snprintf(d.name, sizeof(d.name), "%s", o->tag);
    guest::registerDynamicCode(d);
    return;
  }
  uint8_t type = 0;
  uint32_t size = 0;
  if (!fileHeader(id, &type, &size) || type != 2) return;  // data
  guest::DynamicCode d;
  d.base = buf;
  d.size = size;
  std::string p = pathForId(id);
  snprintf(d.name, sizeof(d.name), "%c%c%c", p[0], p[2], p[4]);
  guest::registerDynamicCode(d);
}

// Pre-hooks of the heap free functions (8001A85C and its twin 8001A7F0): r3 = block.
HLE(OverlayFree) {
  if (c.r[3]) guest::unregisterDynamicCode(c.r[3]);
}

namespace guest {

// The leaf functions of data-only modules: entry stubs ('b'), lis/addi/li/ori/mr into registers, blr.
// Their relocated words are in guest memory (the game applied the relocations), so they are read there.
void interpretLeaf(Ctx& c, uint32_t pc) {
  const uint32_t start = pc;
  for (int n = 0; n < 64; n++) {
    uint32_t w = rd32(pc);
    uint32_t op = w >> 26, rd = (w >> 21) & 31, ra = (w >> 16) & 31;
    int32_t simm = (int16_t)(w & 0xFFFF);
    uint32_t uimm = w & 0xFFFF;
    if (op == 18 && (w & 3) == 0) {  // b (no link, relative)
      int32_t li = (int32_t)((w & 0x03FFFFFC) << 6) >> 6;
      pc += li;
      continue;
    }
    if (op == 14) {  // addi / li
      c.r[rd] = (ra ? c.r[ra] : 0) + (uint32_t)simm;
    } else if (op == 15) {  // addis / lis
      c.r[rd] = (ra ? c.r[ra] : 0) + (uimm << 16);
    } else if (op == 24) {  // ori (rd field = rS)
      c.r[ra] = c.r[rd] | uimm;
    } else if (op == 31 && ((w >> 1) & 0x3FF) == 444 && !(w & 1)) {  // or / mr
      c.r[ra] = c.r[rd] | c.r[(w >> 11) & 31];
    } else if (w == 0x4E800020) {  // blr
      return;
    } else {
      logf(LogLevel::Fatal, "leaf interpreter: unsupported instruction %08X at %08X (entered at %08X)", w, pc, start);
      trap(c, pc, "leaf interpreter");
      return;
    }
    pc += 4;
  }
  logf(LogLevel::Fatal, "leaf interpreter: no blr within 64 instructions from %08X", start);
  trap(c, start, "leaf interpreter");
}

}  // namespace guest
