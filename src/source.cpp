// Where the pointer is. Wayland deliberately hides the global pointer position
// from ordinary clients, so each compositor needs its own answer: Hyprland has an
// IPC command, X11 can be asked directly, and anything else (GNOME, KDE) can push
// positions in through the control socket (see control.cpp).
#include <X11/Xlib.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include "common.h"
#include "overlay.h"

namespace engine {
namespace {

class HyprlandSource : public Source {
public:
    explicit HyprlandSource(std::string path) : path_(std::move(path)) {}
    const char* name() const override { return "hyprland ipc"; }

    bool poll(float& x, float& y) override {
        int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0) return false;
        timeval tv{0, 50000};  // a stuck compositor must not stall the trail
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        std::strncpy(addr.sun_path, path_.c_str(), sizeof addr.sun_path - 1);
        bool ok = false;
        if (connect(fd, (sockaddr*)&addr, sizeof addr) == 0) {
            const char cmd[] = "cursorpos";
            if (write(fd, cmd, sizeof cmd - 1) == (ssize_t)(sizeof cmd - 1)) {
                char buf[128];
                size_t n = 0;
                ssize_t r;
                while (n < sizeof buf - 1 && (r = read(fd, buf + n, sizeof buf - 1 - n)) > 0) n += (size_t)r;
                buf[n] = 0;
                ok = parse(buf, x, y);
            }
        }
        close(fd);
        return ok;
    }

    // "123, 456" (or JSON with the same numbers): the first two numbers.
    static bool parse(const char* s, float& x, float& y) {
        float v[2];
        int found = 0;
        while (*s && found < 2) {
            if ((*s >= '0' && *s <= '9') || (*s == '-' && s[1] >= '0' && s[1] <= '9')) {
                char* end;
                v[found++] = std::strtof(s, &end);
                s = end;
            } else {
                ++s;
            }
        }
        if (found < 2) return false;
        x = v[0];
        y = v[1];
        return true;
    }

private:
    std::string path_;
};

class X11Source : public Source {
public:
    ~X11Source() override { if (dpy_) XCloseDisplay(dpy_); }
    bool open() {
        dpy_ = XOpenDisplay(nullptr);
        if (dpy_) root_ = DefaultRootWindow(dpy_);
        return dpy_ != nullptr;
    }
    const char* name() const override { return "x11 pointer"; }
    bool poll(float& x, float& y) override {
        Window r, c;
        int rx, ry, wx, wy;
        unsigned mask;
        if (!XQueryPointer(dpy_, root_, &r, &c, &rx, &ry, &wx, &wy, &mask)) return false;
        x = (float)rx;
        y = (float)ry;
        buttons_ = (mask & Button1Mask ? 1 : 0) | (mask & Button3Mask ? 2 : 0);
        return true;
    }
    int buttons() const override { return buttons_; }

private:
    int buttons_ = 0;
    Display* dpy_ = nullptr;
    Window root_ = 0;
};

}  // namespace

std::unique_ptr<Source> makeHyprlandSource() {
    std::string sig = app::env("HYPRLAND_INSTANCE_SIGNATURE");
    if (sig.empty()) return nullptr;
    // Newer Hyprland keeps its sockets in the runtime dir, older ones in /tmp/hypr.
    std::string path = app::runtimeDir() + "/hypr/" + sig + "/.socket.sock";
    if (access(path.c_str(), F_OK) != 0) path = "/tmp/hypr/" + sig + "/.socket.sock";
    if (access(path.c_str(), F_OK) != 0) return nullptr;
    return std::make_unique<HyprlandSource>(path);
}

std::unique_ptr<Source> makeX11Source() {
    auto s = std::make_unique<X11Source>();
    return s->open() ? std::move(s) : nullptr;
}

}  // namespace engine
