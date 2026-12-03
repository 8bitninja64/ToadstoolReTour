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

void retrace() {
  if (!settings::get().unlockAll) return;
  guest::wr16(0x8022A3CE, 0xFFFF);
  guest::wr16(0x8022A3CC, 0xFFFF);
}

}  // namespace game
