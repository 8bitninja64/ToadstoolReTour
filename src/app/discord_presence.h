// Discord Rich Presence through the local Discord app's IPC pipe/socket (our own small client; no SDK,
// nothing over the network). Opt-in (discord_presence), and only with the player's own application id
// (discord_client_id): no id ships. Shows "In the menus" / "On the course" with an elapsed timer.
// Test override: MGTT_DISCORD_IPC=<pipe or socket path> is the only endpoint tried (tools/dev/fake_discord_ipc.py).
#pragma once

#include <string>

namespace discord {

void start();                // background thread; does nothing while the setting is off
void update(bool inMatch);   // main thread, every frame (cheap: the thread sends only on change)
void shutdown();             // clears the presence and closes the pipe (best effort)
std::string status();        // for the menu: "Off", "Connected", "Looking for the Discord app" ...

}  // namespace discord
