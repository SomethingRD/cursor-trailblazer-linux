#include "engine.h"
#include <math.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <atomic>
#include <mutex>
#include <thread>
#include "common.h"
#include "overlay.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <cstring>
#include <vector>

namespace engine {
namespace {

std::mutex gLock;
fx::Look gShared;
bool gPaused = false;
std::string gStatus = "starting";

std::atomic<bool> gFeedActive{false};
std::atomic<float> gFeedX{0}, gFeedY{0};
std::atomic<unsigned> gFeedLeft{0}, gFeedRight{0};  // clicks sent, counted

std::atomic<bool> gHavePointer{false};
std::atomic<float> gPointerX{0}, gPointerY{0};

std::thread gThread;
int gQuit = -1;

void setStatus(const std::string& s) {
    std::lock_guard<std::mutex> g(gLock);
    gStatus = s;
}

// Mouse button presses straight from the kernel, for click bursts where the display
// server won't say (Hyprland, sway). Needs read access to /dev/input, which means being
// in the "input" group; without it clicks simply aren't seen.
class Evdev {
public:
    ~Evdev() { for (int fd : fds_) close(fd); }
    void open() {
        DIR* d = opendir("/dev/input");
        if (!d) return;
        while (dirent* e = readdir(d)) {
            if (std::strncmp(e->d_name, "event", 5) != 0) continue;
            const std::string path = std::string("/dev/input/") + e->d_name;
            int fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            unsigned long keys[(KEY_MAX + 8 * sizeof(long) - 1) / (8 * sizeof(long))] = {};
            const bool hasButtons = ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0 &&
                                    (keys[BTN_LEFT / (8 * sizeof(long))] >> (BTN_LEFT % (8 * sizeof(long))) & 1);
            const bool isPointer = ioctl(fd, EVIOCGBIT(EV_REL, sizeof keys), keys) >= 0 &&
                                   (keys[REL_X / (8 * sizeof(long))] >> (REL_X % (8 * sizeof(long))) & 1);
            if (hasButtons && isPointer) fds_.push_back(fd);
            else close(fd);
        }
        closedir(d);
    }
    bool working() const { return !fds_.empty(); }
    // Presses since the last call.
    void poll(int& left, int& right) {
        left = right = 0;
        for (int fd : fds_) {
            input_event ev[32];
            ssize_t n;
            while ((n = read(fd, ev, sizeof ev)) > 0)
                for (size_t i = 0; i < (size_t)n / sizeof(input_event); ++i)
                    if (ev[i].type == EV_KEY && ev[i].value == 1) {
                        if (ev[i].code == BTN_LEFT) ++left;
                        else if (ev[i].code == BTN_RIGHT) ++right;
                    }
        }
    }

private:
    std::vector<int> fds_;
};

std::unique_ptr<Overlay> chooseOverlay(const Options& o, std::string& log) {
    auto tryOne = [&](std::unique_ptr<Overlay> ov) -> std::unique_ptr<Overlay> {
        std::string why;
        if (ov->init(why)) return ov;
        log += std::string(ov->name()) + ": " + why + "; ";
        return nullptr;
    };
    if (o.overlay != "x11" && app::isWayland())
        if (auto ov = tryOne(makeWaylandOverlay())) return ov;
    if (o.overlay != "wayland" && !app::env("DISPLAY").empty())
        if (auto ov = tryOne(makeX11Overlay())) return ov;
    return nullptr;
}

std::unique_ptr<Source> chooseSource(const Options& o) {
    if (o.source == "hyprland") return makeHyprlandSource();
    if (o.source == "x11") return makeX11Source();
    if (o.source == "feed") return nullptr;
    if (app::isX11Session()) return makeX11Source();
    return makeHyprlandSource();  // null elsewhere: positions then come from the feed
}

void run(Options options) {
    std::string log;
    std::unique_ptr<Overlay> overlay = chooseOverlay(options, log);
    if (!overlay) {
        setStatus("no overlay available (" + log + ")");
        return;
    }
    std::unique_ptr<Source> source = chooseSource(options);
    setStatus(std::string("overlay: ") + overlay->name() + ", pointer: " +
              (source ? source->name() : "waiting for positions on the control socket"));

    Evdev evdev;
    const bool needClicks = !(source && source->buttons() >= 0) && !app::isX11Session();
    if (needClicks) evdev.open();

    trail::Trail trail;
    fx::Particles sparks;
    double last = app::now();
    float lastX = 0, lastY = 0;
    bool haveLast = false;
    bool wasDown[2] = {false, false};
    unsigned seenFeed[2] = {gFeedLeft.load(), gFeedRight.load()};
    for (;;) {
        fx::Look look;
        bool paused;
        {
            std::lock_guard<std::mutex> g(gLock);
            look = gShared;
            paused = gPaused;
        }
        const double t = app::now();
        const float dt = (float)(t - last);
        last = t;
        if (!overlay->pump()) { setStatus("lost the connection to the display"); return; }

        float x = lastX, y = lastY;
        bool have = false, fresh = false;
        int buttons = -1;
        if (paused) {
            trail.pts.clear();
            sparks.clear();
            haveLast = false;
        } else if (gFeedActive.load()) {
            x = gFeedX.load();
            y = gFeedY.load();
            have = fresh = true;
        } else if (source && source->poll(x, y)) {
            have = fresh = true;
            buttons = source->buttons();
        }
        float moved = 0;
        if (have) {
            trail.add(x, y, t);
            if (haveLast) moved = std::hypot(x - lastX, y - lastY);
            lastX = x;
            lastY = y;
            haveLast = true;
            gPointerX = x;
            gPointerY = y;
            gHavePointer = true;
        }
        trail.prune(t, look.base);
        if (!paused) sparks.step(dt, lastX, lastY, moved, haveLast, look, 1.f);

        // Click bursts, from whichever source can see the buttons.
        if (!paused && look.bursts && haveLast) {
            int presses[2] = {0, 0};
            if (buttons >= 0) {
                for (int i = 0; i < 2; ++i) {
                    const bool down = buttons >> i & 1;
                    if (down && !wasDown[i]) presses[i] = 1;
                    wasDown[i] = down;
                }
            } else if (gFeedActive.load()) {
                const unsigned l = gFeedLeft.load(), r = gFeedRight.load();
                presses[0] = (int)(l - seenFeed[0]);
                presses[1] = (int)(r - seenFeed[1]);
            }
            if (evdev.working()) {
                int l, r;
                evdev.poll(l, r);
                presses[0] += l;
                presses[1] += r;
            }
            for (int i = 0; i < 2; ++i)
                for (int k = 0; k < std::min(presses[i], 3); ++k) sparks.click(lastX, lastY, i == 1, look, 1.f);
        }
        seenFeed[0] = gFeedLeft.load();
        seenFeed[1] = gFeedRight.load();
        (void)fresh;

        Scene scene;
        scene.trail = &trail;
        scene.sparks = &sparks;
        scene.t = t;
        scene.look = look;
        scene.visible = !paused && (trail.visible(t, look.base) || !sparks.empty());
        overlay->draw(scene);

        // 8 ms while drawing, 16 ms when idle.
        pollfd fds[2] = {{gQuit, POLLIN, 0}, {overlay->fd(), POLLIN, 0}};
        if (poll(fds, overlay->fd() >= 0 ? 2 : 1, overlay->shown() ? 8 : 16) > 0 && (fds[0].revents & POLLIN))
            return;
    }
}

}  // namespace

bool start(const Options& options) {
    gQuit = eventfd(0, EFD_CLOEXEC);
    if (gQuit < 0) return false;
    gThread = std::thread(run, options);
    return true;
}

void set(const fx::Look& look, bool paused) {
    std::lock_guard<std::mutex> g(gLock);
    gShared = look;
    gPaused = paused;
}

void feedClick(bool right) { (right ? gFeedRight : gFeedLeft)++; }

void feed(float x, float y) {
    gFeedX = x;
    gFeedY = y;
    gFeedActive = true;
}

bool pointer(float& x, float& y) {
    if (!gHavePointer.load()) return false;
    x = gPointerX.load();
    y = gPointerY.load();
    return true;
}

void stop() {
    if (!gThread.joinable()) return;
    uint64_t one = 1;
    if (write(gQuit, &one, sizeof one) < 0) {}
    gThread.join();
    close(gQuit);
    gQuit = -1;
}

std::string status() {
    std::lock_guard<std::mutex> g(gLock);
    return gStatus;
}

}  // namespace engine
