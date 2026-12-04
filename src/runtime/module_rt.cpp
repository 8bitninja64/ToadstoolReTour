// Compiled into the game module (DLL) only: the services generated code expects from
// ctx.h, forwarded to the runtime that loaded the module.
#include "module_abi.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
#define MGTT_EXPORT extern "C" __declspec(dllexport)
#else
#define MGTT_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace guest {

static const RuntimeApi* g_api = nullptr;

uint8_t* g_mem = nullptr;
uint8_t* g_lockedCache = nullptr;
volatile uint32_t g_irqPending = 0;  // unused in a module; generated code polls the runtime's flag
volatile uint32_t* g_irqPendingPtr = &g_irqPending;
thread_local TraceRing t_trace;
const Fn* g_moduleHle = nullptr;

uint32_t mmioRead(uint32_t ea, int size) { return g_api->mmioRead(ea, size); }
void mmioWrite(uint32_t ea, uint32_t v, int size) { g_api->mmioWrite(ea, v, size); }
uint8_t* slowPtr(uint32_t ea) { return g_api->slowPtr(ea); }
void callIndirect(Ctx& c, uint32_t target) { g_api->callIndirect(c, target); }
void checkIrq(Ctx& c) { g_api->checkIrq(c); }
void trap(Ctx& c, uint32_t pc, const char* what) { g_api->trap(c, pc, what); }
uint32_t readSpr(Ctx& c, uint32_t spr, uint32_t pc) { return g_api->readSpr(c, spr, pc); }
void writeSpr(Ctx& c, uint32_t spr, uint32_t v, uint32_t pc) { g_api->writeSpr(c, spr, v, pc); }
void writeMsr(Ctx& c, uint32_t v) { g_api->writeMsr(c, v); }
uint64_t timeBase() { return g_api->timeBase(); }
// Paired-single loads/stores: float GQR types are inline in generated code (ctx.h psqLoadI), quantized
// ones run here, in the module. MGTT_PSQ_SLOW=1 sends everything through the runtime (A/B).
bool g_psqInline = true;
void psqLoad(Ctx& c, int fd, uint32_t ea, int w, int i) {
  if (BL_UNLIKELY(!g_psqInline)) return g_api->psqLoad(c, fd, ea, w, i);
  // Quantized pairs from RAM (vertex/animation data the game unpacks in bulk, the hot case at camera
  // cuts): one read for both elements. Same results as psqLoadImpl.
  const uint32_t g = c.gqr[i];
  const uint32_t type = (g >> 16) & 7;
  if (w && type >= 4 && !isSlow(ea) && (ea & kMemMask) + 2 <= kMemMask) {  // one element, ps1 = 1.0
    const float m = psqDequant((g >> 24) & 63);
    const uint8_t* p = g_mem + (ea & kMemMask);
    float a;
    switch (type) {
    case 4: a = (float)p[0] * m; break;
    case 5: a = (float)(uint16_t)(p[0] << 8 | p[1]) * m; break;
    case 6: a = (float)(int8_t)p[0] * m; break;
    default: a = (float)(int16_t)(p[0] << 8 | p[1]) * m; break;
    }
    c.f[fd].d = a;
    c.ps1[fd] = 1.0f;
    return;
  }
  if (!w && type >= 4 && !isSlow(ea) && (ea & kMemMask) + 4 <= kMemMask) {
    const float m = psqDequant((g >> 24) & 63);
    const uint8_t* p = g_mem + (ea & kMemMask);
    float a, b;
    switch (type) {
    case 4: a = (float)p[0] * m, b = (float)p[1] * m; break;
    case 5: a = (float)(uint16_t)(p[0] << 8 | p[1]) * m, b = (float)(uint16_t)(p[2] << 8 | p[3]) * m; break;
    case 6: a = (float)(int8_t)p[0] * m, b = (float)(int8_t)p[1] * m; break;
    default: a = (float)(int16_t)(p[0] << 8 | p[1]) * m, b = (float)(int16_t)(p[2] << 8 | p[3]) * m; break;
    }
    c.f[fd].d = a;
    c.ps1[fd] = b;
    return;
  }
  psqLoadImpl(c, fd, ea, w, i);
}
void psqStore(Ctx& c, int fs, uint32_t ea, int w, int i) {
  if (BL_UNLIKELY(!g_psqInline)) return g_api->psqStore(c, fs, ea, w, i);
  psqStoreImpl(c, fs, ea, w, i);
}
void dcbzL(Ctx& c, uint32_t ea) { g_api->dcbzL(c, ea); }
void rfi(Ctx& c) { g_api->rfi(c); }

}  // namespace guest

void guest_unresolved(guest::Ctx& c) { guest::trap(c, 0, "branch to unresolved address"); }

MGTT_EXPORT const guest::GameModule* mgtt_module_init(const guest::RuntimeApi* api) {
  if (!api || api->abiVersion != guest::kModuleAbiVersion) return nullptr;
  guest::g_api = api;
  guest::g_mem = api->mem;
  guest::g_lockedCache = api->lockedCache;
  guest::g_irqPendingPtr = api->irqPending;
  guest::g_moduleHle = api->hle;
  if (const char* e = getenv("MGTT_PSQ_SLOW"); e && *e && *e != '0') guest::g_psqInline = false;
  return guest::builtinModule();
}

// Dev timing of recompiled functions (tools/recomp/recomp.py MGTT_RECOMP_TIMED): calls over 1 ms are printed.
namespace guest {
uint64_t hostNs() { return (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count(); }
void noteTimed(uint32_t pc, uint64_t ns) {
  if (ns > 1000000) fprintf(stderr, "[timed] %08X %.2f ms\n", pc, ns / 1e6);
}
}  // namespace guest
