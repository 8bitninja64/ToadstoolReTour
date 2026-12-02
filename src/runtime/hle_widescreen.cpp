// Game-specific widescreen state for the GX bridge. Mario Golf: Toadstool Tour's game state is not
// mapped yet: every frame counts as "front end" (the whole 4:3 frame, stretched when stretch_menus is on).
#include "widescreen.h"

namespace widescreen {

bool inMatch() { return false; }
bool inQuarterBreak() { return false; }

}  // namespace widescreen
