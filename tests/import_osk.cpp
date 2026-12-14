// import_osk file.osk...  prints what the importer does with each file.
#include <cstdio>
#include "../src/skin.h"
int main(int argc, char** argv) {
    int bad = 0;
    for (int i = 1; i < argc; ++i) {
        std::string err;
        bool ok = skin::import(argv[i], err);
        auto s = skin::load();
        std::printf("%-28s %-4s %-40s now: %s cursor=%s trail=%s\n", argv[i] + std::string(argv[i]).rfind('/') + 1,
                    ok ? "ok" : "FAIL", ok ? "" : err.c_str(), s ? s->name.c_str() : "(none)",
                    s && !s->cursor.empty() ? "yes" : "no", s && !s->trail.empty() ? "yes" : "no");
        (void)bad;
    }
}
