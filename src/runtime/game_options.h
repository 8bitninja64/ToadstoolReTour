// Per-game options applied to guest memory (Mario Golf: Toadstool Tour): settings::unlockAll.
#pragma once

namespace game {

// A THP movie frame was decoded (THPVideoDecode post-hook): skip intro presses Start in the opening movie.
void movieFrame();

// Called on the guest's VI retrace interrupt (every frame, guest thread context).
void retrace();

}  // namespace game
