#include "images.h"
#include <cairo.h>
#include <jpeglib.h>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include "common.h"
#include "osk.h"

namespace images {
namespace {

struct PngReader {
    const uint8_t* p;
    size_t n, pos;
};

cairo_status_t readPng(void* closure, unsigned char* out, unsigned int length) {
    PngReader* r = (PngReader*)closure;
    if (r->n - r->pos < length) return CAIRO_STATUS_READ_ERROR;
    std::memcpy(out, r->p + r->pos, length);
    r->pos += length;
    return CAIRO_STATUS_SUCCESS;
}

cairo_status_t writePng(void* closure, const unsigned char* data, unsigned int length) {
    std::vector<uint8_t>* out = (std::vector<uint8_t>*)closure;
    if (out->size() + length > (size_t)wk::kMaxImageBytes * 2) return CAIRO_STATUS_WRITE_ERROR;
    out->insert(out->end(), data, data + length);
    return CAIRO_STATUS_SUCCESS;
}

// A decoded picture as a cairo surface, up to maxSide pixels either way.
cairo_surface_t* pngSurface(const std::vector<uint8_t>& bytes, int maxSide) {
    PngReader reader{bytes.data(), bytes.size(), 0};
    cairo_surface_t* s = cairo_image_surface_create_from_png_stream(readPng, &reader);
    const int w = cairo_image_surface_get_width(s), h = cairo_image_surface_get_height(s);
    const cairo_format_t f = cairo_image_surface_get_format(s);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS || w <= 0 || h <= 0 || w > maxSide || h > maxSide ||
        (f != CAIRO_FORMAT_ARGB32 && f != CAIRO_FORMAT_RGB24)) {
        cairo_surface_destroy(s);
        return nullptr;
    }
    return s;
}

bool copyOut(cairo_surface_t* s, fx::Pixels& out) {
    cairo_surface_flush(s);
    const int w = cairo_image_surface_get_width(s), h = cairo_image_surface_get_height(s);
    const int stride = cairo_image_surface_get_stride(s);
    const bool opaque = cairo_image_surface_get_format(s) == CAIRO_FORMAT_RGB24;
    const unsigned char* base = cairo_image_surface_get_data(s);
    out.w = w;
    out.h = h;
    out.px.resize((size_t)w * h);
    for (int y = 0; y < h; ++y) {
        const uint32_t* row = (const uint32_t*)(base + (ptrdiff_t)y * stride);
        for (int x = 0; x < w; ++x) out.px[(size_t)y * w + x] = opaque ? row[x] | 0xFF000000u : row[x];
    }
    return true;
}

struct JpegError {
    jpeg_error_mgr mgr;
    jmp_buf jump;
};

bool decodeJpeg(const std::vector<uint8_t>& bytes, fx::Pixels& out) {
    jpeg_decompress_struct info;
    JpegError err;
    info.err = jpeg_std_error(&err.mgr);
    err.mgr.error_exit = [](j_common_ptr c) { longjmp(((JpegError*)c->err)->jump, 1); };
    err.mgr.output_message = [](j_common_ptr) {};
    if (setjmp(err.jump)) {
        jpeg_destroy_decompress(&info);
        return false;
    }
    jpeg_create_decompress(&info);
    jpeg_mem_src(&info, bytes.data(), (unsigned long)bytes.size());
    jpeg_read_header(&info, TRUE);
    if (info.image_width == 0 || info.image_height == 0 || info.image_width > (unsigned)wk::kMaxImageSide ||
        info.image_height > (unsigned)wk::kMaxImageSide ||
        (info.jpeg_color_space != JCS_GRAYSCALE && info.jpeg_color_space != JCS_YCbCr && info.jpeg_color_space != JCS_RGB)) {
        jpeg_destroy_decompress(&info);
        return false;
    }
    info.out_color_space = JCS_RGB;
    jpeg_start_decompress(&info);
    const int w = (int)info.output_width, h = (int)info.output_height;
    out.w = w;
    out.h = h;
    out.px.assign((size_t)w * h, 0);
    std::vector<uint8_t> row((size_t)w * 3);
    while (info.output_scanline < info.output_height) {
        uint8_t* line = row.data();
        const int y = (int)info.output_scanline;
        jpeg_read_scanlines(&info, &line, 1);
        for (int x = 0; x < w; ++x)
            out.px[(size_t)y * w + x] = 0xFF000000u | (uint32_t)row[x * 3] << 16 | (uint32_t)row[x * 3 + 1] << 8 | row[x * 3 + 2];
    }
    jpeg_finish_decompress(&info);
    jpeg_destroy_decompress(&info);
    return true;
}

// One skin image as a picture the Workshop accepts: the original file when it
// fits the limits, otherwise a copy scaled down to fit.
bool toPicture(const osk::Image& image, wk::Picture& out) {
    if (image.file.empty()) return false;
    int w = 0, h = 0;
    if (wk::checkImage(image.data, w, h) == wk::IMAGE_OK) {
        out.name = wk::cleanText(image.file, 80);
        out.bytes = image.data;
        out.w = w;
        out.h = h;
        return true;
    }
    cairo_surface_t* src = pngSurface(image.data, (int)osk::kMaxSide);
    if (!src) return false;
    const int sw = cairo_image_surface_get_width(src), sh = cairo_image_surface_get_height(src);
    const double k = std::min(1.0, (double)wk::kMaxImageSide / std::max(sw, sh));
    const int nw = std::max(1, (int)(sw * k)), nh = std::max(1, (int)(sh * k));
    cairo_surface_t* dst = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, nw, nh);
    cairo_t* cr = cairo_create(dst);
    cairo_scale(cr, (double)nw / sw, (double)nh / sh);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BEST);
    cairo_paint(cr);
    cairo_destroy(cr);
    std::vector<uint8_t> png;
    const bool ok = cairo_surface_write_to_png_stream(dst, writePng, &png) == CAIRO_STATUS_SUCCESS &&
                    png.size() <= wk::kMaxImageBytes;
    cairo_surface_destroy(dst);
    cairo_surface_destroy(src);
    if (!ok) return false;
    out.name = wk::cleanText(image.file, 80);
    out.bytes = std::move(png);
    out.w = nw;
    out.h = nh;
    return true;
}

}  // namespace

bool decode(const std::vector<uint8_t>& bytes, fx::Pixels& out) {
    if (bytes.empty() || bytes.size() > wk::kMaxImageBytes) return false;
    static const uint8_t png[8] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    if (bytes.size() >= 8 && std::memcmp(bytes.data(), png, 8) == 0) {
        cairo_surface_t* s = pngSurface(bytes, wk::kMaxImageSide);
        if (!s) return false;
        copyOut(s, out);
        cairo_surface_destroy(s);
        return true;
    }
    return decodeJpeg(bytes, out);
}

bool importOsk(const std::string& path, wk::Creation& out, std::string& why) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { why = "The file couldn't be opened."; return false; }
    osk::Result found = osk::read(f);
    std::fclose(f);
    if (!found.error.empty()) { why = "That skin couldn't be read: " + found.error + "."; return false; }
    wk::Creation c;
    c.kind = wk::FULL;
    c.name = wk::cleanText(app::baseName(path), wk::kMaxName);
    if (wk::trimmed(c.name).empty()) c.name = "osu! skin";
    c.description = "Cursor and trail from an osu! skin.";
    const bool hasCursor = toPicture(found.cursor, c.cursorImage);
    const bool hasTrail = toPicture(found.trail, c.trailImage);
    if (!found.cursor.file.empty() && !hasCursor) { why = "The skin's cursor picture couldn't be used."; return false; }
    if (!found.trail.file.empty() && !hasTrail) { why = "The skin's trail picture couldn't be used."; return false; }
    if (!hasCursor && !hasTrail) { why = "That skin has no cursor or trail picture."; return false; }
    c.trailColors = hasTrail ? 0 : 1;
    out = std::move(c);
    return true;
}

}  // namespace images
