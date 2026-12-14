#include "engine.h"
#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <atomic>
#include <mutex>
#include <thread>
#include "common.h"
#include "overlay.h"

namespace engine {
namespace {

std::mutex gLock;
trail::Settings gShared;
bool gPaused = false;
std::shared_ptr<const trail::Skin> gSkin;
std::string gStatus = "starting";

std::atomic<bool> gFeedActive{false};
std::atomic<float> gFeedX{0}, gFeedY{0};

std::atomic<bool> gHavePointer{false};
std::atomic<float> gPointerX{0}, gPointerY{0};

std::thread gThread;
int gQuit = -1;

void setStatus(const std::string& s) {
    std::lock_guard<std::mutex> g(gLock);
    gStatus = s;
}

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

    trail::Trail trail;
    for (;;) {
        trail::Settings s;
        bool paused;
        std::shared_ptr<const trail::Skin> skin;
        {
            std::lock_guard<std::mutex> g(gLock);
            s = gShared;
            paused = gPaused;
            skin = gSkin;
        }
        const double t = app::now();
        if (!overlay->pump()) { setStatus("lost the connection to the display"); return; }

        float x, y;
        if (paused) {
            trail.pts.clear();
        } else if (gFeedActive.load()) {
            trail.add(gFeedX.load(), gFeedY.load(), t);
        } else if (source && source->poll(x, y)) {
            trail.add(x, y, t);
        }
        if (!trail.pts.empty()) {
            gPointerX = trail.pts.back().x;
            gPointerY = trail.pts.back().y;
            gHavePointer = true;
        }
        trail.prune(t, s);

        Scene scene;
        scene.trail = &trail;
        scene.t = t;
        scene.settings = s;
        scene.skin = skin;
        scene.visible = !paused && trail.visible(t, s);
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

void set(const trail::Settings& settings, bool paused, std::shared_ptr<const trail::Skin> skin) {
    std::lock_guard<std::mutex> g(gLock);
    gShared = settings;
    gPaused = paused;
    gSkin = std::move(skin);
}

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
