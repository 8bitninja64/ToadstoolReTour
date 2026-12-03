// Mario Golf: Toadstool Tour options that write the game's own state.
// Unlock flags (main DOL .bss; the save keeps them, so the game's next autosave stores them on the card):
//   0x8022A3CE (16 bit) tours, modes and courses; 0x8022A3CC (16 bit) playable characters.
// Verified in play: with both at 0xFFFF every tour/mode and character is selectable, and Ring/Coin
// Attack, Side Games, Doubles etc. all start.
#include "game_options.h"

#include "ctx.h"
#include "hw.h"
#include "log.h"
#include "pad_input.h"

#include "settings.h"
#include "widescreen.h"

#include <cstdlib>

namespace game {

// Skip intro: the Dolby, Nintendo and Camelot logos can't be skipped (~6 s), but Start skips the opening
// movie straight to the title screen, as on the console. Once the first movie of the session has decoded
// a few frames (the movie is up), skip intro presses Start. Only the boot movie: later THP
// movies (if any) are left alone. Off under MGTT_INPUT scripts; MGTT_SKIP_INTRO=0/1 overrides.
void movieFrame() {
  static int frames = 0, presses = 0;
  static bool off = false;
  if (off) return;
  frames++;
  if (frames == 1) {
    bool skip = settings::get().skipLogos && !getenv("MGTT_INPUT");  // test scripts are timed for the full intro
    if (const char* e = getenv("MGTT_SKIP_INTRO")) skip = *e == '1';
    off = !skip || hw::g_framesBuilt.load() > 1200;
    return;
  }
  // Every 15 decoded frames (0.5 s at 30 fps) from the 30th, up to 24 times: the movie ignores Start for
  // its first seconds (measured: presses ~3 s in were ignored, ~4 s in skipped), and once it is skipped no
  // more frames decode, so no stray press reaches the title screen.
  if (frames < 30 || (frames - 30) % 15) return;
  if (++presses > 24) {
    off = true;
    return;
  }
  padinput::pressStart(10);
  LOG_INFO("skip intro: Start pressed in the opening movie (movie frame %d)", frames);
}

// Wide camera: the main camera struct (DOL .bss 0x8026C7C0) keeps its aspect at +0x38 (1.218, set once at
// boot). CameraApply 0x800179F0 builds the projection from it (MTXPerspective), 0x8001EA5C derives the cull
// data (+0x110) from that projection, and the per-object sphere test 0x8001ECC0, the world-to-screen
// projection 0x8001EBAC and the screen-projected texgens (MTXLightPerspective) all follow. The bridge widens
// the image alone (Hor+), so without this the game still culls against its 4:3 view and objects pop in at
// the sides. In a match, with widescreen on and a window wider than 4:3, the aspect is written as
// 1.218 * aspect / (4/3) each retrace; the bridge recognises those projections (p11/p00) and does not
// narrow them again, so the image is unchanged. The game's own value is tracked (if the game writes it,
// that becomes the new base) and given back when the feature turns off or the match ends.
// MGTT_WIDE_CAMERA=0 forces it off (A/B tests).
static void wideCamera() {
  constexpr uint32_t kMainCamAspect = 0x8026C7F8;  // main camera 0x8026C7C0 + 0x38
  static uint32_t s_written = 0;                  // bits we last wrote (0 = nothing of ours in RAM)
  static float s_base = 0.0f;                     // the game's own value
  static const char* env = getenv("MGTT_WIDE_CAMERA");
  const settings::Settings& st = settings::get();
  const float A = settings::g_displayAspect.load();
  bool want = st.widescreen && st.wideCamera && A > 4.0f / 3.0f + 0.01f && (!env || *env != '0');
  want = want && widescreen::inMatch();
  uint32_t cur = guest::rd32(kMainCamAspect);
  if (cur != s_written) {  // the game (re)initialised it: new base
    float f = guest::asF32(cur);
    s_base = f > 0.5f && f < 3.0f ? f : 0.0f;  // zero/garbage before the game sets it
    s_written = 0;
  }
  if (!want || s_base == 0.0f) {
    if (s_written) guest::wr32(kMainCamAspect, guest::f32Bits(s_base));  // give the game its value back
    s_written = 0;
    widescreen::g_camAspectBase = 0.0f;
    if (widescreen::g_camAspectWide.load() != 0.0f) {
      widescreen::g_camAspectPrev = widescreen::g_camAspectWide.load();
      widescreen::g_camAspectWide = 0.0f;
    }
    return;
  }
  const float wide = s_base * A / (4.0f / 3.0f);  // 1.218 -> 1.624 at 16:9
  const uint32_t bits = guest::f32Bits(wide);
  if (cur != bits) guest::wr32(kMainCamAspect, bits);
  s_written = bits;
  widescreen::g_camAspectBase = s_base;
  if (widescreen::g_camAspectWide.load() != wide) {
    widescreen::g_camAspectPrev = widescreen::g_camAspectWide.load();
    widescreen::g_camAspectWide = wide;
  }
}

void retrace() {
  wideCamera();
  if (!settings::get().unlockAll) return;
  guest::wr16(0x8022A3CE, 0xFFFF);
  guest::wr16(0x8022A3CC, 0xFFFF);
}

}  // namespace game
