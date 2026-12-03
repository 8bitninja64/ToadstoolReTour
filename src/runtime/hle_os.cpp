// OS library HLE.
#include "hle.h"
#include "log.h"
#include "game_options.h"

#include <cstdlib>
#include <cstring>
#include <string>

// Boots the DSP with the IPL's init microcode; audio is handled on the host.
HLE(__OSInitAudioSystem) { (void)c; }

// void OSPanic(const char* file, int line, const char* fmt, ...): the SDK prints and halts forever; when
// that happens inside an interrupt handler every guest thread stops silently. Log it and stop loudly.
HLE(OSPanic) {
  auto str = [](uint32_t a) {
    std::string s;
    for (int i = 0; a && i < 256; i++) {
      char ch = (char)guest::rd8(a + i);
      if (!ch) break;
      s += ch;
    }
    return s;
  };
  logf(LogLevel::Fatal, "guest OSPanic %s:%u: %s (r6=%08X r7=%08X)", str(c.r[3]).c_str(), c.r[4], str(c.r[5]).c_str(),
       c.r[6], c.r[7]);
  guest::trap(c, c.lr, "OSPanic");
}

// Diagnostics: post-hook of THPVideoDecode(file, tileY, tileU, tileV, work) (MGTT_THP_LOG=1): its result.
HLE(ThpDecodeResult) {
  game::movieFrame();
  static const bool on = getenv("MGTT_THP_LOG") != nullptr;
  static int n = 0;
  if (!on || n >= 20) return;
  n++;
  uint32_t file = c.r[4];
  logf(LogLevel::Info, "THPVideoDecode(file %08X, Y %08X, U %08X) -> %d; data %08X %08X %08X %08X", file, c.r[5], c.r[6],
       (int32_t)c.r[3], guest::rd32(file), guest::rd32(file + 4), guest::rd32(file + 8), guest::rd32(file + 12));
}

// Debugging pre-hook: '?<function> = ArgLog' in config/hooks.txt logs r3..r7 and the return address of the
// first 50 calls (the function then runs normally).
HLE(ArgLog) {
  static int n = 0;
  if (n++ < 50) {
    logf(LogLevel::Info, "call from %08X: r3 %08X r4 %08X r5 %08X r6 %08X r7 %08X [r3] %08X %08X %08X %08X", c.lr,
         c.r[3], c.r[4], c.r[5], c.r[6], c.r[7], guest::rd32(c.r[3]), guest::rd32(c.r[3] + 4), guest::rd32(c.r[3] + 8),
         guest::rd32(c.r[3] + 12));
  }
  c.r[0] = 0;
}

// The game's libc (GCC newlib-style) copies and fills a byte at a time: memset alone was over a quarter of
// the guest's time in gameplay. Same results, done on the host. Plain RAM only takes the fast path;
// MMIO / locked-cache addresses keep byte accesses.
namespace {
bool plainRange(uint32_t ea, uint32_t n) {
  return !guest::isSlow(ea) && n <= guest::kMem1Size && (ea & guest::kMemMask) + n <= guest::kMem1Size &&
         !guest::isSlow(ea + n - 1);
}
}  // namespace

// void* memset(void* dst, int c, size_t n)
HLE(memset) {
  uint32_t dst = c.r[3], n = c.r[5];
  uint8_t v = (uint8_t)c.r[4];
  if (n && plainRange(dst, n)) {
    memset(guest::g_mem + (dst & guest::kMemMask), v, n);
  } else {
    for (uint32_t i = 0; i < n; i++) guest::wr8(dst + i, v);
  }
  c.r[3] = dst;
}

// void* memcpy(void* dst, const void* src, size_t n): a forward byte copy (overlap included).
HLE(memcpy) {
  uint32_t dst = c.r[3], src = c.r[4], n = c.r[5];
  bool overlapFwd = dst > src && dst - src < n;  // a forward copy replicates; keep that behaviour
  if (n && !overlapFwd && plainRange(dst, n) && plainRange(src, n)) {
    memmove(guest::g_mem + (dst & guest::kMemMask), guest::g_mem + (src & guest::kMemMask), n);
  } else {
    for (uint32_t i = 0; i < n; i++) guest::wr8(dst + i, guest::rd8(src + i));
  }
  c.r[3] = dst;
}

// void* memmove(void* dst, const void* src, size_t n)
HLE(memmove) {
  uint32_t dst = c.r[3], src = c.r[4], n = c.r[5];
  if (n && plainRange(dst, n) && plainRange(src, n)) {
    memmove(guest::g_mem + (dst & guest::kMemMask), guest::g_mem + (src & guest::kMemMask), n);
  } else if (dst <= src) {
    for (uint32_t i = 0; i < n; i++) guest::wr8(dst + i, guest::rd8(src + i));
  } else {
    for (uint32_t i = n; i-- > 0;) guest::wr8(dst + i, guest::rd8(src + i));
  }
  c.r[3] = dst;
}
