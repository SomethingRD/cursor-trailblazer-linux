// "Dot cursor": swaps the pointing cursors for the glowing dot (or a skin's cursor)
// and puts them back afterwards. Windows does this with SetSystemCursor; here:
//   X11      XFixes replaces every cursor with a given name, server-wide.
//   Hyprland writes an Xcursor theme and activates it with `hyprctl setcursor`.
//   others   not possible from a normal client; supported() is false.
#pragma once
#include "effects.h"

namespace dotcursor {

bool supported();

// Puts the dot (or the skin's cursor) in place, or restores the normal cursors when
// the model says the dot is off or the trail is paused.
void apply(const fx::Look& look, bool paused, bool dot, float scale);

// Puts the user's own cursors back. Safe to call any time, any number of times.
void restore();

// After a crash left the dot behind: restores even though this process never set it.
void forceRestore();

// For a crash or signal handler: restore() without allocating when it can be helped.
void emergencyRestore();

}  // namespace dotcursor
