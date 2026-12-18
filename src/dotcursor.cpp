#include "dotcursor.h"
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xlib.h>
#include <X11/extensions/Xfixes.h>
#include <dirent.h>
#include <sys/stat.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <cairo.h>
#include "common.h"

extern char** environ;

namespace dotcursor {
namespace {

// The pointing cursors, as the names themes use. Text, resize and busy cursors are
// left alone so you can still tell what the mouse will do.
const char* kNames[] = {"left_ptr", "default", "arrow", "top_left_arrow", "hand1", "hand2", "pointer",
                        "pointing_hand", "crosshair", "cross", "help", "question_arrow", "left_ptr_help",
                        "center_ptr", "up_arrow"};

enum Mode { NONE, X11, HYPRLAND };

Mode mode() {
    static Mode m = [] {
        if (app::isX11Session() && !app::env("DISPLAY").empty()) return X11;
        if (!app::env("HYPRLAND_INSTANCE_SIGNATURE").empty()) return HYPRLAND;
        return NONE;
    }();
    return m;
}

// One image, premultiplied BGRA, hotspot in the middle.
struct Image {
    int n = 0;
    std::vector<uint32_t> px;
};

// The cursor for this look, premultiplied. fx::cursorImage gives straight alpha.
Image makeImage(const fx::Look& look, float scale) {
    const fx::Pixels p = fx::cursorImage(look, scale, look.cursorSpinning ? 0 : look.cursorSpin);
    Image img;
    img.n = p.w;
    img.px = p.px;
    for (uint32_t& v : img.px) {
        const uint32_t a = v >> 24, r = (v >> 16 & 255) * a / 255, g = (v >> 8 & 255) * a / 255, b = (v & 255) * a / 255;
        v = a << 24 | r << 16 | g << 8 | b;
    }
    return img;
}

// The same picture at exactly n x n, so every size a theme claims is really that size.
Image resized(const Image& in, int n) {
    if (in.n == n) return in;
    Image out;
    out.n = n;
    out.px.assign((size_t)n * n, 0);
    cairo_surface_t* src = cairo_image_surface_create_for_data((unsigned char*)const_cast<uint32_t*>(in.px.data()),
                                                               CAIRO_FORMAT_ARGB32, in.n, in.n, in.n * 4);
    cairo_surface_t* dst = cairo_image_surface_create_for_data((unsigned char*)out.px.data(), CAIRO_FORMAT_ARGB32, n,
                                                               n, n * 4);
    cairo_t* cr = cairo_create(dst);
    cairo_scale(cr, (double)n / in.n, (double)n / in.n);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_flush(dst);
    cairo_surface_destroy(dst);
    cairo_surface_destroy(src);
    return out;
}

// ---------------- X11 ----------------

Display* gDpy = nullptr;
bool gX11Replaced = false;

void x11Apply(const Image& img) {
    if (!gDpy) {
        gDpy = XOpenDisplay(nullptr);
        if (!gDpy) return;
    }
    int ev, er;
    if (!XFixesQueryExtension(gDpy, &ev, &er)) return;
    for (const char* name : kNames) {
        XcursorImage* xi = XcursorImageCreate(img.n, img.n);
        if (!xi) continue;
        xi->xhot = xi->yhot = (XcursorDim)(img.n / 2);
        xi->delay = 0;
        std::memcpy(xi->pixels, img.px.data(), img.px.size() * 4);
        Cursor c = XcursorImageLoadCursor(gDpy, xi);
        XcursorImageDestroy(xi);
        if (!c) continue;
        XFixesChangeCursorByName(gDpy, c, name);
        XFreeCursor(gDpy, c);
    }
    XFlush(gDpy);
    gX11Replaced = true;
}

void x11Restore() {
    if (!gDpy || !gX11Replaced) return;
    for (const char* name : kNames) {
        Cursor c = XcursorLibraryLoadCursor(gDpy, name);  // from the user's theme again
        if (!c) continue;
        XFixesChangeCursorByName(gDpy, c, name);
        XFreeCursor(gDpy, c);
    }
    XFlush(gDpy);
    gX11Replaced = false;
}

// ---------------- Hyprland ----------------

int gGeneration = 0;
std::string gActiveTheme;
bool gHyprReplaced = false;

std::string themeDir(const std::string& name) {
    return app::env("HOME") + "/.icons/" + name;
}

void put32(FILE* f, uint32_t v) {
    unsigned char b[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)};
    std::fwrite(b, 1, 4, f);
}

// An Xcursor file with one image per size, like real themes have.
bool writeXcursor(const std::string& path, const std::vector<Image>& imgs) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    put32(f, 0x72756358);  // "Xcur"
    put32(f, 16);
    put32(f, 0x10000);
    put32(f, (uint32_t)imgs.size());
    uint32_t pos = 16 + 12 * (uint32_t)imgs.size();
    for (const Image& img : imgs) {
        put32(f, 0xfffd0002);
        put32(f, (uint32_t)img.n);
        put32(f, pos);
        pos += 36 + (uint32_t)img.px.size() * 4;
    }
    for (const Image& img : imgs) {
        put32(f, 36);
        put32(f, 0xfffd0002);
        put32(f, (uint32_t)img.n);
        put32(f, 1);
        put32(f, (uint32_t)img.n);
        put32(f, (uint32_t)img.n);
        put32(f, (uint32_t)img.n / 2);
        put32(f, (uint32_t)img.n / 2);
        put32(f, 0);
        for (uint32_t v : img.px) put32(f, v);
    }
    return std::fclose(f) == 0;
}

bool run(const char* const* argv) {
    pid_t pid;
    if (posix_spawnp(&pid, argv[0], nullptr, nullptr, (char* const*)argv, environ) != 0) {
        std::fprintf(stderr, "cursor-trailblazer: cannot run %s\n", argv[0]);
        return false;
    }
    int status = 0;
    waitpid(pid, &status, 0);
    const bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    if (!ok) std::fprintf(stderr, "cursor-trailblazer: %s %s failed\n", argv[0], argv[1]);
    return ok;
}

std::vector<std::string> searchDirs() {
    std::vector<std::string> v;
    std::string path = app::env("XCURSOR_PATH");
    if (path.empty()) {
        const std::string home = app::env("HOME"), data = app::env("XDG_DATA_HOME");
        path = (data.empty() ? home + "/.local/share" : data) + "/icons:" + home + "/.icons:/usr/share/icons:/usr/share/pixmaps";
    }
    size_t at = 0;
    while (at <= path.size()) {
        size_t e = path.find(':', at);
        if (e == std::string::npos) e = path.size();
        if (e > at) v.push_back(path.substr(at, e - at));
        at = e + 1;
    }
    return v;
}

// The theme and everything it inherits from, nearest first.
std::vector<std::string> themeChain(const std::string& first) {
    std::vector<std::string> chain, queue{first};
    for (size_t i = 0; i < queue.size() && chain.size() < 8; ++i) {
        std::string found;
        for (const std::string& d : searchDirs())
            if (access((d + "/" + queue[i] + "/cursors").c_str(), F_OK) == 0 ||
                access((d + "/" + queue[i] + "/index.theme").c_str(), F_OK) == 0) { found = d + "/" + queue[i]; break; }
        if (found.empty()) continue;
        chain.push_back(found);
        if (FILE* f = std::fopen((found + "/index.theme").c_str(), "r")) {
            char line[512];
            while (std::fgets(line, sizeof line, f)) {
                if (std::strncmp(line, "Inherits", 8) != 0) continue;
                const char* eq = std::strchr(line, '=');
                if (!eq) continue;
                std::string list = eq + 1, cur;
                for (char c : list + ",") {
                    if (c == ',' || c == ';' || c == '\n' || c == ' ') {
                        if (!cur.empty()) queue.push_back(cur);
                        cur.clear();
                    } else cur += c;
                }
            }
            std::fclose(f);
        }
    }
    return chain;
}

// Hyprland and many clients do not follow "Inherits", so every cursor the user's theme
// has (text, resize, grab...) is linked in; only the pointing ones are replaced.
void linkRest(const std::string& dir, const std::string& orig) {
    for (const std::string& t : themeChain(orig)) {
        DIR* d = opendir((t + "/cursors").c_str());
        if (!d) continue;
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] == '.') continue;
            const std::string dst = dir + "/cursors/" + e->d_name;
            if (access(dst.c_str(), F_OK) == 0 || symlink((t + "/cursors/" + e->d_name).c_str(), dst.c_str()) != 0) continue;
        }
        closedir(d);
    }
}

// GTK apps, and Chromium-based ones such as Vivaldi, take their cursor theme from the
// desktop settings and follow changes live, so it is set there too (when gsettings exists).
std::string stateFile() { return app::dataDir() + "/original-cursor-theme"; }

std::string gsGet() {
    std::string out;
    if (FILE* f = popen("gsettings get org.gnome.desktop.interface cursor-theme 2>/dev/null", "r")) {
        char buf[256];
        while (std::fgets(buf, sizeof buf, f)) out += buf;
        pclose(f);
    }
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    if (out.size() >= 2 && out.front() == '\'' && out.back() == '\'') return out.substr(1, out.size() - 2);
    return "";
}

void gsSet(const std::string& theme) {
    const char* argv[] = {"gsettings", "set", "org.gnome.desktop.interface", "cursor-theme", theme.c_str(), nullptr};
    pid_t pid;
    if (posix_spawnp(&pid, argv[0], nullptr, nullptr, (char* const*)argv, environ) == 0) {
        int st;
        waitpid(pid, &st, 0);
    }
}

void gtkApply(const std::string& ours) {
    if (access(stateFile().c_str(), F_OK) != 0) {  // remember the user's own theme once
        const std::string cur = gsGet();
        if (cur.empty() || cur.compare(0, 19, "cursor-trailblazer-") == 0) return;
        app::makeDirs(app::dataDir());
        if (FILE* f = std::fopen(stateFile().c_str(), "w")) { std::fputs(cur.c_str(), f); std::fclose(f); }
    }
    gsSet(ours);
}

void gtkRestore() {
    FILE* f = std::fopen(stateFile().c_str(), "r");
    if (!f) return;
    char buf[256] = {0};
    if (std::fgets(buf, sizeof buf, f)) gsSet(buf);
    std::fclose(f);
    unlink(stateFile().c_str());
}

void hyprApply(const Image& img) {
    const std::string name = "cursor-trailblazer-" + std::to_string((int)getpid()) + "-" + std::to_string(++gGeneration);
    const std::string dir = themeDir(name);
    std::string orig = app::env("XCURSOR_THEME");
    if (orig.empty()) orig = "default";
    if (!app::makeDirs(dir + "/cursors")) return;
    bool ok = true;
    std::vector<int> sizes = {img.n, 24, 32, 48, 64, 96, 128};
    std::sort(sizes.begin(), sizes.end());
    sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
    std::vector<Image> all;
    for (int n : sizes) all.push_back(resized(img, n));
    for (const char* n : kNames) ok = writeXcursor(dir + "/cursors/" + n, all) && ok;
    chmod(dir.c_str(), 0755);
    chmod((dir + "/cursors").c_str(), 0755);
    for (const char* n : kNames) chmod((dir + "/cursors/" + n).c_str(), 0644);
    if (FILE* f = std::fopen((dir + "/index.theme").c_str(), "w")) {  // everything else falls back
        std::fprintf(f, "[Icon Theme]\nName=%s\nInherits=%s\n", name.c_str(), orig.c_str());
        std::fclose(f);
    }
    if (!ok) { app::removeTree(dir); return; }
    linkRest(dir, orig);
    const std::string size = std::to_string(img.n);
    const char* argv[] = {"hyprctl", "setcursor", name.c_str(), size.c_str(), nullptr};
    const bool ok2 = run(argv);
    std::fprintf(stderr, "cursor-trailblazer: dot cursor theme %s (%s)\n", dir.c_str(), ok2 ? "set" : "NOT accepted");
    if (!gActiveTheme.empty()) app::removeTree(themeDir(gActiveTheme));  // no longer in use
    gActiveTheme = name;
    gHyprReplaced = true;
    gtkApply(name);
}

void hyprRestore() {
    if (!gHyprReplaced) return;
    std::string orig = app::env("XCURSOR_THEME");
    if (orig.empty()) orig = "default";
    std::string size = app::env("XCURSOR_SIZE");
    if (size.empty()) size = "24";
    const char* argv[] = {"hyprctl", "setcursor", orig.c_str(), size.c_str(), nullptr};
    run(argv);
    gtkRestore();  // before the theme folder goes away
    if (!gActiveTheme.empty()) app::removeTree(themeDir(gActiveTheme));
    gActiveTheme.clear();
    gHyprReplaced = false;
}

// Remembers what is applied, so nothing is redone when nothing changed.
std::string gKey;

}  // namespace

bool supported() { return mode() != NONE; }

void apply(const fx::Look& look, bool paused, bool dot, float scale) {
    if (mode() == NONE) return;
    // A creation's picture always replaces the pointer; the plain dot only when asked for.
    if (paused || !(dot || look.cursorImage)) {
        restore();
        return;
    }
    char key[200];
    std::snprintf(key, sizeof key, "%p %d %.3f %.1f %d %.0f %.0f %.0f %d %g", (const void*)look.cursorImage.get(),
                  look.base.size, look.cursorScale, look.cursorSpin, (int)look.cursorSpinning, look.head[0],
                  look.head[1], look.head[2], (int)look.rainbow, scale);
    if (key == gKey) return;
    gKey = key;
    Image img = makeImage(look, scale);
    if (mode() == X11) x11Apply(img);
    else hyprApply(img);
}

void restore() {
    gKey.clear();
    if (mode() == X11) x11Restore();
    else if (mode() == HYPRLAND) hyprRestore();
}

void forceRestore() {
    if (mode() == X11) {
        if (!gDpy) gDpy = XOpenDisplay(nullptr);
        gX11Replaced = true;
    } else if (mode() == HYPRLAND) {
        gHyprReplaced = true;
    }
    restore();
    // Theme folders from earlier runs of this app.
    std::string base = themeDir("");
    if (DIR* d = opendir(base.c_str())) {
        while (dirent* e = readdir(d))
            if (std::strncmp(e->d_name, "cursor-trailblazer-", 19) == 0) app::removeTree(base + e->d_name);
        closedir(d);
    }
}

void emergencyRestore() { restore(); }

}  // namespace dotcursor
