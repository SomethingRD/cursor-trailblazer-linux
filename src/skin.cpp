#include "skin.h"
#include <cairo.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "common.h"
#include "osk.h"

namespace skin {
namespace {


std::string folder() { return app::dataDir() + "/skin"; }

std::vector<uint8_t> readFile(const std::string& path) {
    std::vector<uint8_t> data;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return data;
    uint8_t chunk[4096];
    size_t n;
    while (data.size() <= osk::kMaxImage && (n = std::fread(chunk, 1, sizeof chunk, f)) > 0)
        data.insert(data.end(), chunk, chunk + n);
    std::fclose(f);
    return data;
}

bool writeFile(const std::string& path, const void* data, size_t n) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(data, 1, n, f) == n;
    return std::fclose(f) == 0 && ok;
}

struct Reader {
    const unsigned char* p;
    size_t n, pos;
};

cairo_status_t readPng(void* closure, unsigned char* out, unsigned int length) {
    Reader* r = (Reader*)closure;
    if (r->n - r->pos < length) return CAIRO_STATUS_READ_ERROR;
    std::memcpy(out, r->p + r->pos, length);
    r->pos += length;
    return CAIRO_STATUS_SUCCESS;
}

}  // namespace

bool decodePng(const unsigned char* data, size_t size, trail::Sprite& out) {
    Reader reader{data, size, 0};
    cairo_surface_t* s = cairo_image_surface_create_from_png_stream(readPng, &reader);
    bool ok = false;
    if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS) {
        int w = cairo_image_surface_get_width(s), h = cairo_image_surface_get_height(s);
        int stride = cairo_image_surface_get_stride(s);
        cairo_format_t format = cairo_image_surface_get_format(s);
        if (w > 0 && h > 0 && w <= (int)osk::kMaxSide && h <= (int)osk::kMaxSide &&
            (format == CAIRO_FORMAT_ARGB32 || format == CAIRO_FORMAT_RGB24)) {
            cairo_surface_flush(s);
            const unsigned char* base = cairo_image_surface_get_data(s);
            out.w = w;
            out.h = h;
            out.px.resize((size_t)w * h);
            for (int y = 0; y < h; ++y) {
                const uint32_t* row = (const uint32_t*)(base + (ptrdiff_t)y * stride);
                for (int x = 0; x < w; ++x)  // cairo already premultiplies; RGB24 has no alpha
                    out.px[(size_t)y * w + x] = format == CAIRO_FORMAT_RGB24 ? row[x] | 0xFF000000u : row[x];
            }
            ok = true;
        }
    }
    cairo_surface_destroy(s);
    return ok;
}

bool import(const std::string& oskPath, std::string& error) {
    FILE* f = std::fopen(oskPath.c_str(), "rb");
    if (!f) { error = "the file could not be opened"; return false; }
    osk::Result found = osk::read(f);
    std::fclose(f);
    if (!found.error.empty()) { error = found.error; return false; }

    // Make sure the images can be decoded before replacing the earlier import.
    for (const osk::Image* image : {&found.cursor, &found.trail}) {
        trail::Sprite check;
        if (!image->file.empty() && !decodePng(image->data.data(), image->data.size(), check)) {
            error = "an image could not be decoded";
            return false;
        }
    }

    // Write the new skin next to the old one, then swap, so a failure keeps the old skin.
    const std::string dir = folder(), fresh = dir + ".new", old = dir + ".old";
    app::removeTree(fresh);
    app::removeTree(old);
    if (!app::makeDirs(fresh)) { error = "the images could not be saved"; return false; }
    for (const osk::Image* image : {&found.cursor, &found.trail}) {
        if (image->file.empty()) continue;
        if (!writeFile(fresh + "/" + image->file, image->data.data(), image->data.size())) {
            app::removeTree(fresh);
            error = "the images could not be saved";
            return false;
        }
    }
    std::string name = app::baseName(oskPath);
    writeFile(fresh + "/name.txt", name.data(), name.size());

    struct stat st;
    if (stat(dir.c_str(), &st) == 0 && std::rename(dir.c_str(), old.c_str()) != 0) {
        app::removeTree(fresh);
        error = "the images could not be saved";
        return false;
    }
    if (std::rename(fresh.c_str(), dir.c_str()) != 0) {
        std::rename(old.c_str(), dir.c_str());  // put the old one back
        app::removeTree(fresh);
        error = "the images could not be saved";
        return false;
    }
    app::removeTree(old);
    return true;
}

std::shared_ptr<const trail::Skin> load() {
    auto result = std::make_shared<trail::Skin>();
    auto take = [&](const char* base, trail::Sprite& sprite) {
        for (int density : {2, 1}) {
            std::vector<uint8_t> png =
                readFile(folder() + "/" + base + (density == 2 ? "@2x.png" : ".png"));
            if (!png.empty() && decodePng(png.data(), png.size(), sprite)) {
                sprite.density = (float)density;
                return;
            }
        }
    };
    take("cursor", result->cursor);
    take("cursortrail", result->trail);
    if (result->cursor.empty() && result->trail.empty()) return nullptr;
    std::vector<uint8_t> name = readFile(folder() + "/name.txt");
    result->name.assign(name.begin(), name.begin() + std::min<size_t>(name.size(), 200));
    return result;
}

}  // namespace skin
