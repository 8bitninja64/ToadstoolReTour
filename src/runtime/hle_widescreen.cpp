// Game-specific widescreen state for the GX bridge. Mario Golf: Toadstool Tour runs its rounds from the
// gameplay code module C/L/V (fixed at 0x80400000; the front end is B/U/C at the same address): while it is
// loaded the 3D is Hor+ at the window's aspect and the 2D HUD stays 4:3 (or stretched, per settings);
// otherwise the 4:3 front-end frame is shown whole (stretched when stretch_menus is on).
#include "widescreen.h"

#include <cstring>

#include "func_table.h"

namespace widescreen {

bool inMatch() {
  guest::DynamicCode d;
  return guest::findDynamicCode(0x80400008, &d) && strcmp(d.name, "CLV") == 0;
}
bool inQuarterBreak() { return false; }

}  // namespace widescreen
