// F12 screenshots of the game image at render resolution (see screenshot.cpp).
#pragma once

namespace screenshot {

void request();  // F12: the next presented frame
void poll();     // main thread, every frame: saves arrived pixels (worker thread) and shows a notice

}  // namespace screenshot
