// ui::Gfx on Cairo and Pango, drawing into premultiplied BGRA memory.
#pragma once
#include <cairo.h>
#include <pango/pangocairo.h>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "ui.h"

namespace gfx {

// Makes the bundled Rubik fonts visible to Pango. Safe to call more than once.
void loadFonts(const std::string& dir);

class CairoGfx : public ui::Gfx {
public:
    CairoGfx();
    ~CairoGfx() override;

    // Draw into these pixels (w*h premultiplied BGRA, `stride` pixels per row) until end().
    void begin(uint32_t* px, int w, int h, int stride);
    void end();

    void save() override;
    void restore() override;
    void translate(float x, float y) override;
    void scale(float s) override;
    void rotate(float degrees) override;
    void fillShape(const std::vector<std::vector<ui::Pt>>& parts, ui::Color c) override;
    void gradient(float x, float y, float w, float h, ui::Color left, ui::Color right) override;
    void beginGroup() override;
    void endGroup(float alpha) override;
    void clip(float x, float y, float w, float h, float r) override;
    void fillPoly(const ui::Pt* p, int n, ui::Color c) override;
    void line(const ui::Pt* p, int n, float width, ui::Color c, bool closed) override;
    void text(float x, float y, const char* utf8, float size, int weight, ui::Color c) override;
    float textWidth(const char* utf8, float size, int weight) override;
    void image(const uint32_t* px, int pw, int ph, float x, float y, float w, float h,
               float alpha) override;

private:
    cairo_surface_t* surface_ = nullptr;
    cairo_t* cr_ = nullptr;
    PangoContext* context_ = nullptr;
    PangoLayout* layout_ = nullptr;
    int depth_ = 0;

    void path(const ui::Pt* p, int n, bool closed);
    void setFont(float size, int weight);
};

}  // namespace gfx
