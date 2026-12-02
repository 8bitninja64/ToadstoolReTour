// OS library HLE.
#include "hle.h"
#include "log.h"

#include <cstdlib>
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
  static const bool on = getenv("MGTT_THP_LOG") != nullptr;
  static int n = 0;
  if (!on || n >= 20) return;
  n++;
  uint32_t file = c.r[4];
  logf(LogLevel::Info, "THPVideoDecode(file %08X, Y %08X, U %08X) -> %d; data %08X %08X %08X %08X", file, c.r[5], c.r[6],
       (int32_t)c.r[3], guest::rd32(file), guest::rd32(file + 4), guest::rd32(file + 8), guest::rd32(file + 12));
}
