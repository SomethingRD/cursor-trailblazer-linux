// window_demo [seconds]: opens the app window with a throwaway model.
#include <poll.h>
#include <cstdio>
#include <cstdlib>
#include <clocale>
#include "../src/common.h"
#include "../src/engine.h"
#include "../src/window.h"

struct DemoHost : Host {
    Model m;
    std::function<void(bool)> closer;
    bool quitting = false;
    Model& model() override { return m; }
    void apply() override { printf("apply: color=%d style=%d length=%d size=%d dot=%d skinOn=%d\n", m.s.color, m.s.style, m.s.length, m.s.size, m.dot, m.skinOn); fflush(stdout); }
    void toggleStartup() override { m.startup = !m.startup; printf("startup %d\n", m.startup); }
    void quit() override { closer(true); }
    void closeWindow() override { closer(!m.toTray); }
    void minimizeWindow() override { printf("minimize\n"); }
    void importSkin() override { printf("import requested\n"); fflush(stdout); }
    void toggleMaximize() override { printf("maximize\n"); }
};

int main(int argc, char** argv) {
    setlocale(LC_ALL, "");
    double secs = argc > 1 ? atof(argv[1]) : 4;
    DemoHost host;
    bool done = false;
    std::string why;
    auto w = window::create(getenv("BACKEND") ? getenv("BACKEND") : "auto", host, [&] { done = true; }, why);
    if (!w) { printf("no window: %s\n", why.c_str()); return 1; }
    printf("backend: %s\n", w->name());
    host.closer = [&](bool q) { w->close(q); };
    w->open();
    double t0 = app::now();
    while (!done && app::now() - t0 < secs) {
        int wait = w->frame();
        pollfd p{w->fd(), POLLIN, 0};
        poll(&p, 1, wait < 0 ? 100 : wait);
        if (!w->pump()) break;
        if (getenv("SHOT_AT") && app::now() - t0 > atof(getenv("SHOT_AT")) && !getenv("SHOT_DONE")) {
            setenv("SHOT_DONE", "1", 1);
            if (system(getenv("SHOT_CMD")) != 0) printf("shot failed\n");
            if (getenv("AFTER_CMD")) { if (system(getenv("AFTER_CMD")) != 0) printf("after failed\n"); }
        }
    }
    printf("finished, done=%d\n", done);
    w->shutdown();
    return 0;
}
