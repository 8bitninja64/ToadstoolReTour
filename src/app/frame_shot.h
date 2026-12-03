// In-process screenshots of chosen frames (MGTT_SHOT), independent of the window.
#pragma once

#include <cstdint>

namespace frameshot {

void init();                     // reads MGTT_SHOT; call after Aurora is up
void capture(uint64_t frame);    // after the frame's commands, before the overlay
// MGTT_SHOT_SUB=1: frame interpolation sub-frame `sub` (0-based) of a wanted frame -> frame_N_sJ.png
void captureSub(uint64_t frame, int sub);
void poll();                     // each frame: saves finished readbacks

}  // namespace frameshot
