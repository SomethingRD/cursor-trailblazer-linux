// Small helpers shared by every part of the app: time, folders, environment.
#pragma once
#include <string>

namespace app {

double now();  // seconds on a steady clock

std::string env(const char* name);              // "" when unset
std::string configDir();                        // ~/.config/cursor-trailblazer
std::string dataDir();                          // ~/.local/share/cursor-trailblazer
std::string runtimeDir();                       // $XDG_RUNTIME_DIR, or /tmp
std::string resourceDir();                      // where the bundled fonts live
bool makeDirs(const std::string& path);         // like mkdir -p
bool removeTree(const std::string& path);       // like rm -r, never follows links
std::string baseName(const std::string& path);  // file name without folders or extension
bool isWayland();                               // a Wayland session is available
bool isX11Session();                            // the session itself is X11

}  // namespace app
