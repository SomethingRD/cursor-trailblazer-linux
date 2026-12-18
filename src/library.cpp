#include "library.h"
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include "common.h"

namespace library {
namespace {

std::string folder() {
    const std::string dir = app::dataDir() + "/library";
    app::makeDirs(dir);
    return dir;
}

// Ids become file names, so only plain ones are ever used as such.
bool plainId(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    for (char c : id)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_'))
            return false;
    return true;
}

std::string pathFor(const std::string& id) { return folder() + "/" + id + ".cstr"; }

}  // namespace

long long fileSize(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return -1;
    return (long long)st.st_size;
}

bool readFile(const std::string& path, size_t most, std::vector<uint8_t>& out) {
    const long long size = fileSize(path);
    if (size < 0) return false;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out.resize((size_t)std::min<unsigned long long>((unsigned long long)size, most));
    const size_t got = out.empty() ? 0 : std::fread(out.data(), 1, out.size(), f);
    std::fclose(f);
    const bool ok = got == out.size();
    out.resize(got);
    return ok;
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& data) {
    const std::string part = path + ".part";
    FILE* f = std::fopen(part.c_str(), "wb");
    if (!f) return false;
    bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = std::fclose(f) == 0 && ok;
    ok = ok && std::rename(part.c_str(), path.c_str()) == 0;
    if (!ok) unlink(part.c_str());
    return ok;
}

std::string newId() {
    static unsigned long long last = 0;
    timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    unsigned long long v = (unsigned long long)ts.tv_sec * 1000000000ull + (unsigned long long)ts.tv_nsec;
    if (v <= last) v = last + 1;
    last = v;
    char text[24];
    std::snprintf(text, sizeof text, "%016llx", v);
    return text;
}

bool store(const wk::Creation& c) { return plainId(c.id) && writeFile(pathFor(c.id), wk::save(c)); }

void erase(const std::string& id) {
    if (plainId(id)) unlink(pathFor(id).c_str());
}

std::vector<wk::Creation> load() {
    std::vector<wk::Creation> out;
    const std::string dir = folder();
    DIR* d = opendir(dir.c_str());
    if (!d) return out;
    while (dirent* e = readdir(d)) {
        const std::string name = e->d_name;
        if (name.size() <= 5 || name.compare(name.size() - 5, 5, ".cstr") != 0) continue;
        const std::string id = name.substr(0, name.size() - 5);
        if (!plainId(id)) continue;
        const long long size = fileSize(dir + "/" + name);
        std::vector<uint8_t> data;
        std::vector<wk::Creation> items;
        std::string why;
        if (size < 0 || (size_t)size > wk::kMaxFileBytes || !readFile(dir + "/" + name, (size_t)size, data)) continue;
        if (!wk::loadAny(data, items, why) || items.size() != 1) continue;
        items[0].id = id;
        out.push_back(std::move(items[0]));
    }
    closedir(d);
    std::sort(out.begin(), out.end(), [](const wk::Creation& a, const wk::Creation& b) { return a.id < b.id; });
    return out;
}

}  // namespace library
