// The control socket: $XDG_RUNTIME_DIR/cursor-trailblazer.sock
//
// It keeps the app to one instance, lets `cursor-trailblazer --open` and friends talk
// to the running one, and is how GNOME / KDE extensions feed the pointer position.
// Protocol: one command per line, one reply line ("ok" or "error: ...").
//   pos X Y        pointer position in logical pixels (no reply, for speed)
//   open | pause | resume | toggle-pause | quit
//   import PATH    import an .osk
//   status         what the app is using
#pragma once
#include <functional>
#include <string>

namespace control {

std::string socketPath();

// Sends one command to a running instance. Returns false if none is running.
bool send(const std::string& line, std::string& reply);

// Starts listening. Returns false if another instance already is.
// `command` runs on the socket thread for everything except "pos".
bool listen(std::function<std::string(const std::string& line)> command);
void stop();

}  // namespace control
