// Cursor Trailblazer for Linux: a glowing trail that follows your mouse.
#include <X11/Xlib.h>
#include <poll.h>
#include <signal.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <clocale>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include "common.h"
#include "control.h"
#include "dbus.h"
#include "dotcursor.h"
#include "engine.h"
#include "settings.h"
#include "skin.h"
#include "window.h"

#ifndef VERSION
#define VERSION "1.0.0"
#endif

namespace {

const char* kUsage =
    "Cursor Trailblazer " VERSION "\n"
    "usage: cursor-trailblazer [options]\n"
    "  --tray              start hidden in the tray (use this for autostart)\n"
    "  --backend NAME      window backend: auto, wayland or x11\n"
    "  --overlay NAME      trail overlay: auto, wayland or x11\n"
    "  --source NAME       pointer source: auto, hyprland, x11 or feed\n"
    "talk to a running instance:\n"
    "  --open  --quit  --pause  --resume  --toggle-pause  --import FILE.osk\n"
    "  --status            what the running instance is using\n"
    "  --restore-cursor    put your normal cursors back after a crash\n"
    "  --version  --help\n";

volatile sig_atomic_t gSignal = 0;
void onSignal(int) { gSignal = 1; }

const char* kColorNames[] = {"Cyan", "Pink", "Amber", "Violet", "Green", "Rainbow"};

std::string autostartPath() {
    std::string base = app::env("XDG_CONFIG_HOME");
    if (base.empty() || base[0] != '/') base = app::env("HOME") + "/.config";
    return base + "/autostart/cursor-trailblazer.desktop";
}

bool writeAutostart(bool on) {
    const std::string path = autostartPath();
    if (!on) return unlink(path.c_str()) == 0 || access(path.c_str(), F_OK) != 0;
    app::makeDirs(path.substr(0, path.rfind('/')));
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return false;
    std::fputs("[Desktop Entry]\nType=Application\nName=Cursor Trailblazer\n"
               "Comment=A glowing trail that follows your mouse\n"
               "Exec=cursor-trailblazer --tray\nIcon=cursor-trailblazer\nTerminal=false\n"
               "X-GNOME-Autostart-enabled=true\n", f);
    return std::fclose(f) == 0;
}

// The tray icon: a small comet.
std::vector<unsigned char> trayIcon(int n) {
    std::vector<uint32_t> px((size_t)n * n, 0);
    trail::Canvas c{px.data(), n, n, n, 0.f, 0.f};
    const float rgb[3] = {60, 200, 255};
    const float s = n / 22.f;
    const int steps = 6;
    for (int i = 0; i < steps; ++i) {
        float t0 = (float)i / steps, t1 = (float)(i + 1) / steps;
        float ax = (3 + 14 * t0) * s, ay = (18 - 13 * t0) * s, bx = (3 + 14 * t1) * s, by = (18 - 13 * t1) * s;
        trail::capsule(c, ax, ay, (1.2f + 3.6f * t0) * s, 0.25f + 0.75f * t0, bx, by, (1.2f + 3.6f * t1) * s,
                       0.25f + 0.75f * t1, rgb);
    }
    std::vector<unsigned char> out((size_t)n * n * 4);
    for (size_t i = 0; i < px.size(); ++i) {  // premultiplied BGRA -> straight ARGB, as bytes A R G B
        uint32_t v = px[i], a = v >> 24;
        auto un = [&](uint32_t ch) { return (unsigned char)(a ? std::min<uint32_t>(255, ch * 255 / a) : 0); };
        out[i * 4] = (unsigned char)a;
        out[i * 4 + 1] = un(v >> 16 & 255);
        out[i * 4 + 2] = un(v >> 8 & 255);
        out[i * 4 + 3] = un(v & 255);
    }
    return out;
}

struct Args {
    bool tray = false;
    std::string backend = "auto", overlay = "auto", source = "auto";
};

class App : public Host {
public:
    Model m;
    window::Backend* win = nullptr;
    bool quitting = false;
    int wake = -1;
    std::mutex mu;
    std::deque<std::function<void()>> queue;
    float cursorScale = 1.f;
    bool trayOn = false;

    Model& model() override { return m; }

    // Safe from any thread; runs on the main thread.
    void post(std::function<void()> fn) {
        {
            std::lock_guard<std::mutex> l(mu);
            queue.push_back(std::move(fn));
        }
        uint64_t one = 1;
        if (write(wake, &one, sizeof one) < 0) {}
    }

    void drain() {
        uint64_t v;
        if (read(wake, &v, sizeof v) < 0) {}
        for (;;) {
            std::function<void()> fn;
            {
                std::lock_guard<std::mutex> l(mu);
                if (queue.empty()) return;
                fn = std::move(queue.front());
                queue.pop_front();
            }
            fn();
        }
    }

    void apply() override {
        settings::save(m);
        engine::set(m.s, m.paused, m.skinOn ? m.skin : nullptr);
        dotcursor::apply(m, cursorScale);
        if (trayOn) dbus::trayUpdate(menu());
        if (win) win->refresh();
    }

    void toggleStartup() override {
        m.startup = writeAutostart(!m.startup) ? !m.startup : m.startup;
        apply();
    }

    void quit() override {
        if (win) win->close(true);
        else quitting = true;
    }
    void closeWindow() override {
        if (!win) return;
        win->close(!m.toTray || !trayOn);
    }
    void minimizeWindow() override { if (win) win->minimize(); }
    void toggleMaximize() override { if (win) win->toggleMaximize(); }

    void importSkin() override {
        dbus::chooseFile("Import osu! skin (.osk)", [this](const std::string& path) {
            if (!path.empty()) post([this, path] { importPath(path); });
        });
    }

    std::string importPath(const std::string& path) {
        std::string err;
        if (!skin::import(path, err)) {
            std::fprintf(stderr, "cursor-trailblazer: import failed: %s\n", err.c_str());
            return "error: " + err;
        }
        m.skin = skin::load();
        m.skinOn = true;
        apply();
        return "ok";
    }

    std::vector<dbus::Entry> menu() const {
        std::vector<dbus::Entry> v;
        int id = 0;
        auto add = [&](int parent, const std::string& label, const std::string& action, bool check = false,
                       bool radio = false, bool on = false) {
            dbus::Entry e;
            e.id = ++id;
            e.parent = parent;
            e.label = label;
            e.action = action;
            e.check = check;
            e.radio = radio;
            e.on = on;
            v.push_back(e);
            return e.id;
        };
        auto sep = [&] { dbus::Entry e; e.id = ++id; e.separator = true; v.push_back(e); };
        add(0, "Open Cursor Trailblazer", "open");
        sep();
        int style = add(0, "Style", "");
        add(style, "Glow Ribbon", "style:0", false, true, m.s.style == 0);
        add(style, "Classic Dots", "style:1", false, true, m.s.style == 1);
        int color = add(0, "Color", "");
        for (int i = 0; i < 6; ++i)
            add(color, kColorNames[i], "color:" + std::to_string(i), false, true, m.s.color == i);
        int length = add(0, "Length", "");
        const char* lengths[] = {"Short", "Medium", "Long"};
        for (int i = 0; i < 3; ++i) add(length, lengths[i], "length:" + std::to_string(i), false, true, m.s.length == i);
        int size = add(0, "Size", "");
        const char* sizes[] = {"Small", "Medium", "Large"};
        for (int i = 0; i < 3; ++i) add(size, sizes[i], "size:" + std::to_string(i), false, true, trail::sizeIndex(m.s.size) == i);
        sep();
        if (dotcursor::supported()) add(0, "Dot cursor", "dot", true, false, m.dot);
        add(0, "Pause trail", "pause", true, false, m.paused);
        add(0, "Start at login", "startup", true, false, m.startup);
        add(0, "Import .osk skin…", "import");
        sep();
        add(0, "Exit", "quit");
        return v;
    }

    void act(const std::string& a) {
        auto num = [&](size_t at) { return std::atoi(a.c_str() + at); };
        if (a == "open") { if (win) win->open(); }
        else if (a.compare(0, 6, "style:") == 0) { m.s.style = std::clamp(num(6), 0, 1); apply(); }
        else if (a.compare(0, 6, "color:") == 0) { m.s.color = std::clamp(num(6), 0, 5); m.skinOn = false; apply(); }
        else if (a.compare(0, 7, "length:") == 0) { m.s.length = std::clamp(num(7), 0, 2); apply(); }
        else if (a.compare(0, 5, "size:") == 0) { m.s.size = trail::kSizePresets[std::clamp(num(5), 0, 2)]; apply(); }
        else if (a == "dot") { m.dot = !m.dot; apply(); }
        else if (a == "pause" || a == "toggle-pause") { m.paused = !m.paused; apply(); }
        else if (a == "resume") { m.paused = false; apply(); }
        else if (a == "startup") toggleStartup();
        else if (a == "import") importSkin();
        else if (a == "quit") quit();
    }
};

int clientCommand(const std::string& line) {
    std::string reply;
    if (!control::send(line, reply)) {
        std::fprintf(stderr, "cursor-trailblazer is not running\n");
        return 1;
    }
    if (!reply.empty()) std::printf("%s\n", reply.c_str());
    return reply.compare(0, 5, "error") == 0 ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    setlocale(LC_ALL, "");
    XInitThreads();
    Args args;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a value\n", a.c_str()); std::exit(2); }
            return argv[++i];
        };
        if (a == "--help" || a == "-h") { std::fputs(kUsage, stdout); return 0; }
        if (a == "--version") { std::puts("cursor-trailblazer " VERSION); return 0; }
        if (a == "--tray") args.tray = true;
        else if (a == "--backend") args.backend = value();
        else if (a == "--overlay") args.overlay = value();
        else if (a == "--source") args.source = value();
        else if (a == "--open") return clientCommand("open");
        else if (a == "--quit") return clientCommand("quit");
        else if (a == "--pause") return clientCommand("pause");
        else if (a == "--resume") return clientCommand("resume");
        else if (a == "--toggle-pause") return clientCommand("toggle-pause");
        else if (a == "--status") return clientCommand("status");
        else if (a == "--import") {
            std::string p = value();
            char* real = realpath(p.c_str(), nullptr);  // the running instance may have another cwd
            std::string full = real ? real : p;
            std::free(real);
            return clientCommand("import " + full);
        } else if (a == "--restore-cursor") {
            dotcursor::forceRestore();
            return 0;
        } else {
            std::fprintf(stderr, "unknown option %s\n\n%s", a.c_str(), kUsage);
            return 2;
        }
    }

    App app_;
    app_.wake = eventfd(0, EFD_CLOEXEC);

    std::string bad;
    if (!control::listen([&app_](const std::string& line) -> std::string {
            if (line == "ping") return "ok";
            if (line == "status") return engine::status();
            if (line == "quit") { app_.post([&] { app_.quit(); }); return "ok"; }
            if (line.compare(0, 7, "import ") == 0) {
                std::string path = line.substr(7), result;
                std::mutex m; std::condition_variable cv; bool done = false;
                app_.post([&] {
                    result = app_.importPath(path);
                    std::lock_guard<std::mutex> l(m);
                    done = true;
                    cv.notify_one();
                });
                std::unique_lock<std::mutex> l(m);
                cv.wait_for(l, std::chrono::seconds(30), [&] { return done; });
                return done ? result : "error: timed out";
            }
            static const char* known[] = {"open", "pause", "resume", "toggle-pause"};
            for (const char* k : known)
                if (line == k) { app_.post([&app_, line] { app_.act(line); }); return "ok"; }
            return "error: unknown command";
        })) {
        // Another instance owns the socket: ask it to show its window and leave.
        std::string reply;
        if (control::send("open", reply)) return 0;
        std::fprintf(stderr, "cursor-trailblazer: cannot open the control socket %s\n", control::socketPath().c_str());
        return 1;
    }

    Model& m = app_.m;
    settings::load(m, app::isX11Session());
    m.skin = skin::load();
    m.startup = access(autostartPath().c_str(), F_OK) == 0;
    if (const char* s = getenv("CURSOR_TRAILBLAZER_SCALE")) app_.cursorScale = std::max(0.5f, (float)atof(s));

    engine::Options eo;
    eo.overlay = args.overlay;
    eo.source = args.source;
    if (!engine::start(eo)) std::fprintf(stderr, "cursor-trailblazer: the trail could not start\n");
    engine::set(m.s, m.paused, m.skinOn ? m.skin : nullptr);

    struct sigaction sa{};
    sa.sa_handler = onSignal;
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);

    bool haveBus = dbus::start([&app_](const std::string& action) { app_.post([&app_, action] { app_.act(action); }); });
    if (haveBus) {
        dbus::trayShow(app_.menu(), trayIcon(32), 32);
        app_.trayOn = true;
    }

    std::string why;
    auto win = window::create(args.backend, app_, [&app_] { app_.quitting = true; }, why);
    app_.win = win.get();
    if (!win) {
        std::fprintf(stderr, "cursor-trailblazer: no window (%s)\n", why.c_str());
        if (!app_.trayOn) {
            std::fprintf(stderr, "cursor-trailblazer: and no tray either, so there is nothing to show\n");
            engine::stop();
            control::stop();
            return 1;
        }
    }
    dotcursor::apply(m, app_.cursorScale);
    if (win && !args.tray) win->open();
    else if (!win || args.tray) std::fprintf(stderr, "cursor-trailblazer: running in the tray (%s)\n", engine::status().c_str());

    while (!app_.quitting && !gSignal) {
        int wait = win ? win->frame() : -1;
        pollfd p[2] = {{app_.wake, POLLIN, 0}, {win ? win->fd() : -1, POLLIN, 0}};
        poll(p, 2, wait < 0 ? 250 : wait);
        if (p[0].revents) app_.drain();
        if (win && !win->pump()) {
            std::fprintf(stderr, "cursor-trailblazer: lost the display connection\n");
            break;
        }
    }

    dotcursor::restore();
    dbus::trayHide();
    if (win) win->shutdown();
    dbus::stop();
    control::stop();
    engine::stop();
    return 0;
}
