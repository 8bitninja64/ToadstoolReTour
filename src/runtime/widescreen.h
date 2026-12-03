// Game-specific widescreen support (hle_widescreen.cpp): what the GX bridge needs to know about the
// game's state, and the culling the game does against its own 4:3 view.
#pragma once

#include <atomic>
#include <cmath>
#include <initializer_list>
#include <vector>

namespace widescreen {

// An on-field match is running (Hor+ 3D); otherwise the front-end menus are showing.
bool inMatch();
// The end-of-quarter break (match state 0x200000): 3D field, then possibly a loading and tips screen.
bool inQuarterBreak();

// Wide camera (game_options.cpp): the aspect written into the main camera (0 = not active) and the one
// before it (frames built just before a change). Written by the retrace hook, read by the bridge.
extern std::atomic<float> g_camAspectWide, g_camAspectPrev;
// The game's own camera aspect (1.218) while the wide camera is active, else 0.
extern std::atomic<float> g_camAspectBase;

// Screen points (640x480 space, as the 2D is placed) the game's world-to-screen function 0x8001EBAC
// returned: 2D drawn on them (the PIN label, markers) is world-anchored and never moved to an edge.
struct ScreenPoint {
  float x, y;
};
void notePoint(float x, float y);
void takePoints(std::vector<ScreenPoint>& out);  // the points since the last call

// A perspective projection whose p11/p00 (= the aspect MTXPerspective was given) is the wide aspect we
// wrote: the game already built it for the window, so the bridge must not narrow it again. Stateless
// (no race with the retrace write): a frame built before the write still has the 4:3 ratio.
inline bool isWideCameraProjection(float p00, float p11) {
  if (!(p00 > 0.0f)) return false;
  float r = p11 / p00;
  for (float w : {g_camAspectWide.load(std::memory_order_relaxed), g_camAspectPrev.load(std::memory_order_relaxed)})
    if (w > 0.0f && std::fabs(r - w) <= 1e-4f * w) return true;
  return false;
}

}  // namespace widescreen
