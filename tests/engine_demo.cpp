// engine_demo [seconds] [skin.osk]  moves a fake pointer in a circle through the engine.
#include <unistd.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "../src/common.h"
#include "../src/engine.h"
#include "../src/skin.h"
int main(int argc, char** argv) {
    double secs = argc > 1 ? atof(argv[1]) : 3;
    engine::Options o;
    if (const char* v = getenv("OVERLAY")) o.overlay = v;
    if (const char* v = getenv("SOURCE")) o.source = v;
    trail::Settings s;
    s.length = 2;
    if (const char* c = getenv("COLOR")) s.color = atoi(c);
    std::shared_ptr<const trail::Skin> sk;
    if (argc > 2) { std::string e; if (skin::import(argv[2], e)) sk = skin::load(); else printf("import: %s\n", e.c_str()); }
    engine::set(s, false, sk);
    engine::start(o);
    usleep(300000);
    printf("status: %s\n", engine::status().c_str());
    double t0 = app::now();
    bool feed = getenv("FEED") != nullptr;
    while (app::now() - t0 < secs) {
        double t = app::now() - t0;
        if (feed) engine::feed(400 + 200 * cos(t * 4), 300 + 150 * sin(t * 4));
        usleep(4000);
        if (getenv("SHOT_AT") && t > atof(getenv("SHOT_AT")) && !getenv("SHOT_DONE")) {
            setenv("SHOT_DONE", "1", 1);
            if (system(getenv("SHOT_CMD")) != 0) printf("shot failed\n");
        }
    }
    engine::stop();
    return 0;
}
