// Low-level hardware register models (EXI, VI).
#pragma once

#include <atomic>
#include <cstdint>

namespace hw {

// __OSGetInterruptHandler, looked up in the game module at start (hw::start).
extern uint32_t kGetInterruptHandler;

constexpr uint32_t kAramSize = 0x01000000;  // 16 MB
extern uint8_t* g_aram;

// Suspends the VI retrace and AI DMA interrupts while the app holds the guest (pause menu).
extern std::atomic<bool> g_paused;
// Set (steady-clock ns) while the guest is blocked at a frame handoff waiting for the host renderer.
// When that lasts longer than a frame (pipeline compiles on a cold shader cache can take seconds), the
// VI retrace and AI interrupts stop: guest time stands still instead of queueing a burst of retraces
// that the game never sees on hardware (Mario Golf's video manager panics "queue_top: queue empty").
extern std::atomic<int64_t> g_handoffSince;
bool hostStalled();
// Fast boot: guest time (time base, retraces, alarms) runs factor x until the game has built
// untilFrame frames (g_framesBuilt, counted by the GX bridge at each display copy).
void startFastBoot(uint32_t untilFrame, uint32_t factor);
extern std::atomic<uint32_t> g_framesBuilt;
// Fast-forward (the player's hotkey): guest time runs this many times real time (1 = normal).
// Fast boot, while active, takes precedence.
extern std::atomic<uint32_t> g_fastForward;

// The time (steady_clock nanoseconds) of the next VI retrace tick: the window presents each game
// frame on a tick, as the hardware scans out the XFB, for an even 59.94 Hz cadence.
int64_t nextRetraceNs();

void init();   // register MMIO devices (before boot)
void start();  // start device timers (VI retrace)
uint32_t viFramebufferAddress();  // XFB the VI scans out (physical)

}  // namespace hw
