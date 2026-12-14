#include "common.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <chrono>
#include <cstdlib>

#ifndef PKGDATADIR
#define PKGDATADIR "/usr/share/cursor-trailblazer"
#endif

namespace app {

double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? v : "";
}

static std::string home() {
    std::string h = env("HOME");
    return h.empty() ? "/tmp" : h;
}

std::string configDir() {
    std::string base = env("XDG_CONFIG_HOME");
    if (base.empty() || base[0] != '/') base = home() + "/.config";
    return base + "/cursor-trailblazer";
}

std::string dataDir() {
    std::string base = env("XDG_DATA_HOME");
    if (base.empty() || base[0] != '/') base = home() + "/.local/share";
    return base + "/cursor-trailblazer";
}

std::string runtimeDir() {
    std::string d = env("XDG_RUNTIME_DIR");
    return d.empty() ? "/tmp" : d;
}

std::string resourceDir() {
    std::string over = env("CURSOR_TRAILBLAZER_DATA");  // for running from a source checkout
    if (!over.empty()) return over;
    return PKGDATADIR;
}

bool makeDirs(const std::string& path) {
    if (path.empty()) return false;
    for (size_t i = 1; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '/') {
            std::string part = path.substr(0, i);
            if (mkdir(part.c_str(), 0755) != 0) {
                struct stat st;
                if (stat(part.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) return false;
            }
        }
    }
    return true;
}

bool removeTree(const std::string& path) {
    struct stat st;
    if (lstat(path.c_str(), &st) != 0) return true;
    if (S_ISDIR(st.st_mode)) {
        if (DIR* d = opendir(path.c_str())) {
            while (dirent* e = readdir(d)) {
                std::string n = e->d_name;
                if (n != "." && n != "..") removeTree(path + "/" + n);
            }
            closedir(d);
        }
        return rmdir(path.c_str()) == 0;
    }
    return unlink(path.c_str()) == 0;
}

std::string baseName(const std::string& path) {
    std::string name = path.substr(path.find_last_of('/') == std::string::npos
                                       ? 0
                                       : path.find_last_of('/') + 1);
    size_t dot = name.rfind('.');
    return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

bool isWayland() { return !env("WAYLAND_DISPLAY").empty(); }

bool isX11Session() {
    std::string t = env("XDG_SESSION_TYPE");
    if (t == "x11") return true;
    if (t == "wayland") return false;
    return env("WAYLAND_DISPLAY").empty() && !env("DISPLAY").empty();
}

}  // namespace app
