// The desktop trail engine. It runs on its own thread so that menus and the app
// window can never make the trail stutter.
#pragma once
#include <memory>
#include <string>
#include "trail.h"

namespace engine {

struct Options {
    std::string overlay = "auto";  // auto, wayland or x11
    std::string source = "auto";   // auto, x11, hyprland or feed
};

bool start(const Options& options);
void set(const trail::Settings& settings, bool paused, std::shared_ptr<const trail::Skin> skin);
// A pointer position from outside (a GNOME or KDE extension, via the control socket),
// in the same logical coordinates the compositor uses. The first call makes the
// engine prefer this over any other source.
void feed(float x, float y);
// The most recent pointer position the engine saw; false if it has seen none yet.
bool pointer(float& x, float& y);
void stop();
std::string status();  // what is in use, or why nothing is

}  // namespace engine
