#include "settings.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <map>
#include <string>
#include <unistd.h>
#include "common.h"
#include "library.h"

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

// A creation id, as written in the file: plain letters, digits, - and _.
std::string plain(const std::map<std::string, std::string>& kv, const char* key) {
    auto it = kv.find(key);
    if (it == kv.end()) return "";
    for (char c : it->second)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_'))
            return "";
    return it->second.size() <= 64 ? it->second : "";
}

struct Slot { const char* key; std::string Model::*id; int kind; };
const Slot kSlots[3] = {{"usecolor", &Model::colorId, wk::COLOR},
                        {"usestyle", &Model::styleId, wk::STYLE},
                        {"usefull", &Model::fullId, wk::FULL}};

}  // namespace

void load(Model& m, bool defaultDot) {
    auto kv = readFile();
    m.s.style = number(kv, "style", 0, 0, 1);
    m.s.color = number(kv, "color", 0, 0, trail::kRainbow);
    m.s.length = number(kv, "length", 1, 0, 2);
    m.s.size = number(kv, "size", 1, 0, 2);
    m.dot = number(kv, "dot", defaultDot ? 1 : 0, 0, 1) != 0;
    m.toTray = number(kv, "tray", 1, 0, 1) != 0;

    // Favorites: "b0".."b7" for the built-in cursors, "u" + id for creations.
    m.favorites.clear();
    auto fav = kv.find("favorites");
    if (fav != kv.end()) {
        const std::string& list = fav->second;
        for (size_t at = 0; at <= list.size();) {
            size_t end = list.find(',', at);
            if (end == std::string::npos) end = list.size();
            const std::string key = list.substr(at, end - at);
            at = end + 1;
            if (key.size() >= 2 && key.size() <= 40 && (key[0] == 'b' || key[0] == 'u') &&
                std::find(m.favorites.begin(), m.favorites.end(), key) == m.favorites.end())
                m.favorites.push_back(key);
        }
    }

    m.creations = library::load();
    for (const Slot& slot : kSlots) {
        const wk::Creation* c = m.find(plain(kv, slot.key));
        if (c && c->kind == slot.kind) m.*slot.id = c->id;
    }
}

void save(const Model& m) {
    std::string dir = app::configDir();
    app::makeDirs(dir);
    std::string tmp = path() + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) return;
    std::string favorites;
    for (const std::string& key : m.favorites) favorites += (favorites.empty() ? "" : ",") + key;
    if (favorites.size() > 8000) favorites.resize(favorites.rfind(',', 8000));  // far more than anyone ticks
    std::fprintf(f, "[trail]\nstyle=%d\ncolor=%d\nlength=%d\nsize=%d\ndot=%d\ntray=%d\n", m.s.style, m.s.color,
                 m.s.length, m.s.size, m.dot, m.toTray);
    for (const Slot& slot : kSlots) std::fprintf(f, "%s=%s\n", slot.key, (m.*slot.id).c_str());
    std::fprintf(f, "favorites=%s\n", favorites.c_str());
    bool ok = std::fclose(f) == 0;
    if (ok) std::rename(tmp.c_str(), path().c_str());  // never leaves a half-written file
    else unlink(tmp.c_str());
}

}  // namespace settings
