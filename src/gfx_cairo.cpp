#include "gfx_cairo.h"
#include <fontconfig/fontconfig.h>
#include <algorithm>
#include <cstring>

namespace gfx {

void loadFonts(const std::string& dir) {
    static bool done = false;
    if (done) return;
    done = true;
    for (const char* file : {"Rubik-Regular.ttf", "Rubik-Bold.ttf", "Rubik-ExtraBold.ttf"}) {
        std::string path = dir + "/fonts/" + file;
        FcConfigAppFontAddFile(nullptr, (const FcChar8*)path.c_str());
    }
}

CairoGfx::CairoGfx() {
    PangoFontMap* map = pango_cairo_font_map_get_default();
    context_ = pango_font_map_create_context(map);
    // Sizes must not snap to whole pixels, or text shifts as the window scales.
    cairo_font_options_t* options = cairo_font_options_create();
    cairo_font_options_set_antialias(options, CAIRO_ANTIALIAS_GRAY);
    cairo_font_options_set_hint_style(options, CAIRO_HINT_STYLE_NONE);
    cairo_font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_OFF);
    pango_cairo_context_set_font_options(context_, options);
    cairo_font_options_destroy(options);
    layout_ = pango_layout_new(context_);
}

CairoGfx::~CairoGfx() {
    end();
    if (layout_) g_object_unref(layout_);
    if (context_) g_object_unref(context_);
}

void CairoGfx::begin(uint32_t* px, int w, int h, int stride) {
    end();
    surface_ = cairo_image_surface_create_for_data((unsigned char*)px, CAIRO_FORMAT_ARGB32, w, h,
                                                   stride * 4);
    cr_ = cairo_create(surface_);
    cairo_set_antialias(cr_, CAIRO_ANTIALIAS_DEFAULT);
    depth_ = 0;
}

void CairoGfx::end() {
    if (cr_) cairo_destroy(cr_);
    if (surface_) {
        cairo_surface_flush(surface_);
        cairo_surface_destroy(surface_);
    }
    cr_ = nullptr;
    surface_ = nullptr;
}

void CairoGfx::save() {
    cairo_save(cr_);
    ++depth_;
}

void CairoGfx::restore() {
    if (depth_ <= 0) return;  // the UI never does this, but a stray restore must not crash
    --depth_;
    cairo_restore(cr_);
}

void CairoGfx::translate(float x, float y) { cairo_translate(cr_, x, y); }
void CairoGfx::scale(float s) { cairo_scale(cr_, s, s); }
void CairoGfx::rotate(float degrees) { cairo_rotate(cr_, degrees * 3.14159265358979 / 180.0); }

void CairoGfx::path(const ui::Pt* p, int n, bool closed) {
    cairo_new_path(cr_);
    if (n <= 0) return;
    cairo_move_to(cr_, p[0].x, p[0].y);
    for (int i = 1; i < n; ++i) cairo_line_to(cr_, p[i].x, p[i].y);
    if (closed) cairo_close_path(cr_);
}

void CairoGfx::clip(float x, float y, float w, float h, float r) {
    if (r <= 0) {  // a plain rectangle is much cheaper than a path
        cairo_new_path(cr_);
        cairo_rectangle(cr_, x, y, w, h);
    } else {
        std::vector<ui::Pt> p = ui::roundRect(x, y, w, h, r);
        path(p.data(), (int)p.size(), true);
    }
    cairo_clip(cr_);
}

static void source(cairo_t* cr, ui::Color c) {
    cairo_set_source_rgba(cr, c.r / 255.0, c.g / 255.0, c.b / 255.0, std::clamp(c.a, 0.f, 1.f));
}

void CairoGfx::fillPoly(const ui::Pt* p, int n, ui::Color c) {
    path(p, n, true);
    source(cr_, c);
    cairo_fill(cr_);
}

void CairoGfx::fillShape(const std::vector<std::vector<ui::Pt>>& parts, ui::Color c) {
    cairo_new_path(cr_);
    for (const std::vector<ui::Pt>& part : parts) {
        if (part.empty()) continue;
        cairo_move_to(cr_, part[0].x, part[0].y);
        for (size_t i = 1; i < part.size(); ++i) cairo_line_to(cr_, part[i].x, part[i].y);
        cairo_close_path(cr_);
    }
    cairo_set_fill_rule(cr_, CAIRO_FILL_RULE_EVEN_ODD);
    source(cr_, c);
    cairo_fill(cr_);
    cairo_set_fill_rule(cr_, CAIRO_FILL_RULE_WINDING);
}

void CairoGfx::gradient(float x, float y, float w, float h, ui::Color left, ui::Color right) {
    cairo_pattern_t* g = cairo_pattern_create_linear(x, 0, x + w, 0);
    cairo_pattern_add_color_stop_rgba(g, 0, left.r / 255.0, left.g / 255.0, left.b / 255.0, std::clamp(left.a, 0.f, 1.f));
    cairo_pattern_add_color_stop_rgba(g, 1, right.r / 255.0, right.g / 255.0, right.b / 255.0, std::clamp(right.a, 0.f, 1.f));
    cairo_new_path(cr_);
    cairo_rectangle(cr_, x, y, w, h);
    cairo_set_source(cr_, g);
    cairo_fill(cr_);
    cairo_pattern_destroy(g);
}

void CairoGfx::beginGroup() { cairo_push_group(cr_); }

void CairoGfx::endGroup(float alpha) {
    cairo_pop_group_to_source(cr_);
    cairo_paint_with_alpha(cr_, std::clamp(alpha, 0.f, 1.f));
}

void CairoGfx::line(const ui::Pt* p, int n, float width, ui::Color c, bool closed) {
    path(p, n, closed);
    source(cr_, c);
    cairo_set_line_width(cr_, width);
    cairo_set_line_cap(cr_, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr_, CAIRO_LINE_JOIN_ROUND);
    cairo_stroke(cr_);
}

void CairoGfx::setFont(float size, int weight) {
    static std::map<int, PangoFontDescription*> cache;  // keyed by weight class
    int cls = weight >= 800 ? 2 : weight >= 700 ? 1 : 0;
    PangoFontDescription*& fd = cache[cls];
    if (!fd) {
        fd = pango_font_description_new();
        pango_font_description_set_family(fd, "Rubik Light,Rubik,Noto Sans,DejaVu Sans,Sans");
        pango_font_description_set_weight(fd, cls == 2 ? PANGO_WEIGHT_ULTRABOLD
                                                       : cls == 1 ? PANGO_WEIGHT_BOLD
                                                                  : PANGO_WEIGHT_NORMAL);
    }
    pango_font_description_set_absolute_size(fd, size * PANGO_SCALE);
    pango_layout_set_font_description(layout_, fd);
}

// Text from a skin name or the search box may hold half a character; show the rest.
static void setText(PangoLayout* layout, const char* utf8) {
    if (g_utf8_validate(utf8, -1, nullptr)) {
        pango_layout_set_text(layout, utf8, -1);
    } else {
        gchar* fixed = g_utf8_make_valid(utf8, -1);
        pango_layout_set_text(layout, fixed, -1);
        g_free(fixed);
    }
}

void CairoGfx::text(float x, float y, const char* utf8, float size, int weight, ui::Color c) {
    setFont(size, weight);
    setText(layout_, utf8);
    pango_cairo_update_context(cr_, context_);
    pango_layout_context_changed(layout_);
    source(cr_, c);
    cairo_move_to(cr_, x, y);
    pango_cairo_show_layout(cr_, layout_);
}

float CairoGfx::textWidth(const char* utf8, float size, int weight) {
    setFont(size, weight);
    setText(layout_, utf8);
    pango_cairo_update_context(cr_, context_);
    pango_layout_context_changed(layout_);
    PangoRectangle logical;
    pango_layout_get_extents(layout_, nullptr, &logical);
    return (float)logical.width / PANGO_SCALE;
}

void CairoGfx::image(const uint32_t* px, int pw, int ph, float x, float y, float w, float h,
                     float alpha) {
    cairo_surface_t* s = cairo_image_surface_create_for_data(
        (unsigned char*)px, CAIRO_FORMAT_ARGB32, pw, ph, pw * 4);
    cairo_save(cr_);
    cairo_translate(cr_, x, y);
    cairo_scale(cr_, w / pw, h / ph);
    cairo_set_source_surface(cr_, s, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr_), CAIRO_FILTER_BILINEAR);
    cairo_pattern_set_extend(cairo_get_source(cr_), CAIRO_EXTEND_PAD);
    cairo_rectangle(cr_, 0, 0, pw, ph);
    cairo_clip(cr_);
    cairo_paint_with_alpha(cr_, std::clamp(alpha, 0.f, 1.f));
    cairo_restore(cr_);
    cairo_surface_destroy(s);
}

}  // namespace gfx
