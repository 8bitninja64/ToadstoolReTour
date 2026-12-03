// Game-specific widescreen state for the GX bridge. Mario Golf: Toadstool Tour runs its rounds from the
// gameplay code module C/L/V (fixed at 0x80400000; the front end is B/U/C at the same address): while it is
// loaded the 3D is Hor+ at the window's aspect and the 2D HUD stays 4:3 (or stretched, per settings);
// otherwise the 4:3 front-end frame is shown whole (stretched when stretch_menus is on).
#include "widescreen.h"

#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

#include "ctx.h"
#include "func_table.h"
#include "hle.h"
#include "settings.h"

namespace widescreen {

std::atomic<float> g_camAspectWide{0.0f}, g_camAspectPrev{0.0f}, g_camAspectBase{0.0f};

namespace {
std::mutex g_pointMutex;
std::vector<ScreenPoint> g_points;  // since the last takePoints()
}  // namespace

void notePoint(float x, float y) {
  std::lock_guard lk(g_pointMutex);
  if (g_points.size() < 256) g_points.push_back({x, y});
}
void takePoints(std::vector<ScreenPoint>& out) {
  std::lock_guard lk(g_pointMutex);
  out.swap(g_points);
  g_points.clear();
}

bool inMatch() {
  guest::DynamicCode d;
  return guest::findDynamicCode(0x80400008, &d) && strcmp(d.name, "CLV") == 0;
}
bool inQuarterBreak() { return false; }

// Post-hook of 0x8001EBAC, the game's world-to-screen projection (r3 = 0 when the point is behind the
// camera, else the screen x/y/z written to the original r4, here r5). It projects through the current
// camera's cull data (+0x110: +4 p00, +8 p02, +0xC p11, +0x1C screen centre x, +0x24 half width). Its 6
// in-match callers place 2D things on world points (the PIN label, sun/flare sampling). With the wide
// camera the result is in the wide view; the 4:3-centered HUD then narrows those 2D draws a second time
// and pulls them toward the centre. So for the centered HUD the x is given back in the game's own 4:3
// space (exactly what the unwidened camera returned); the stretched HUD keeps the wide x, which lines
// up with the 3D. MGTT_WIDE_POINT=0 turns this off (A/B tests).
static void wideScreenPoint(guest::Ctx& c);
HLE(WideScreenPoint) {
  if (!c.r[3]) return;
  wideScreenPoint(c);
  // The point as the 2D will be placed (4:3 640x480 space for the centered and edge HUDs): the HUD
  // classifier in the bridge keeps 2D drawn on such points (world-anchored labels) away from the edges.
  const uint32_t out = c.r[5];
  notePoint(guest::asF32(guest::rd32(out)), guest::asF32(guest::rd32(out + 4)));
}

static void wideScreenPoint(guest::Ctx& c) {
  static const bool off = getenv("MGTT_WIDE_POINT") && *getenv("MGTT_WIDE_POINT") == '0';
  if (off) return;
  const settings::Settings& st = settings::get();
  if (!st.widescreen || st.hud == settings::Hud2D::Stretched) return;
  const float base = g_camAspectBase.load(std::memory_order_relaxed);
  if (base <= 0.0f) return;
  const uint32_t cull = guest::rd32(0x802D7E64) + 0x110;  // current camera's cull data
  const float p00 = guest::asF32(guest::rd32(cull + 4)), p11 = guest::asF32(guest::rd32(cull + 0xC));
  if (!(p00 > 0.0f) || !(p11 > 0.0f)) return;
  const float k = base / (p11 / p00);  // p00 / p00 at the game's own aspect: 0.75 at 16:9 when widened
  if (!(k < 0.9999f) || k < 0.2f) return;  // this camera was not widened by us
  const float p02 = guest::asF32(guest::rd32(cull + 8));
  const float cx = guest::asF32(guest::rd32(cull + 0x1C)), hw = guest::asF32(guest::rd32(cull + 0x24));
  if (hw == 0.0f) return;
  const uint32_t out = c.r[5];
  const float x = guest::asF32(guest::rd32(out));
  // x = cx + hw * (p00 * X - p02) with p00 the wide one; the 4:3 one is p00 / k.
  const float ndc = (x - cx) / hw + p02;
  guest::wr32(out, guest::f32Bits(cx + hw * (ndc / k - p02)));
}

}  // namespace widescreen
