#include "settings.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <unistd.h>
#include "common.h"

namespace settings {

std::string path() { return app::configDir() + "/config.ini"; }

namespace {

std::map<std::string, std::string> readFile() {
    std::map<std::string, std::string> kv;
    FILE* f = std::fopen(path().c_str(), "r");
    if (!f) return kv;
    char line[512];
    while (std::fgets(line, sizeof line, f)) {
        std::string s = line;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
        size_t eq = s.find('=');
        if (s.empty() || s[0] == '[' || s[0] == '#' || s[0] == ';' || eq == std::string::npos) continue;
        std::string key = s.substr(0, eq), value = s.substr(eq + 1);
        while (!key.empty() && key.back() == ' ') key.pop_back();
        while (!value.empty() && value[0] == ' ') value.erase(value.begin());
        kv[key] = value;
    }
    std::fclose(f);
    return kv;
}

int number(const std::map<std::string, std::string>& kv, const char* key, int def, int lo, int hi) {
    auto it = kv.find(key);
    if (it == kv.end()) return def;
    char* end = nullptr;
    long v = std::strtol(it->second.c_str(), &end, 10);
    if (end == it->second.c_str() || v < lo || v > hi) return def;
    return (int)v;
}

}  // namespace

void load(Model& m, bool defaultDot) {
    auto kv = readFile();
    m.s.style = number(kv, "style", 0, 0, 1);
    m.s.color = number(kv, "color", 0, 0, trail::kRainbow);
    m.s.length = number(kv, "length", 1, 0, 2);
    m.s.size = trail::kSizePresets[number(kv, "size", 1, 0, 2)];
    m.dot = number(kv, "dot", defaultDot ? 1 : 0, 0, 1) != 0;
    m.toTray = number(kv, "tray", 1, 0, 1) != 0;
    m.skinOn = number(kv, "skin", 1, 0, 1) != 0;  // only counts once a skin exists
}

void save(const Model& m) {
    std::string dir = app::configDir();
    app::makeDirs(dir);
    std::string tmp = path() + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "[trail]\nstyle=%d\ncolor=%d\nlength=%d\nsize=%d\ndot=%d\ntray=%d\nskin=%d\n",
                 m.s.style, m.s.color, m.s.length, trail::sizeIndex(m.s.size), m.dot, m.toTray,
                 m.skinOn);
    bool ok = std::fclose(f) == 0;
    if (ok) std::rename(tmp.c_str(), path().c_str());  // never leaves a half-written file
    else unlink(tmp.c_str());
}

}  // namespace settings
