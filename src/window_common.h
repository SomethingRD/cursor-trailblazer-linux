// What both window backends share: the page the UI is drawn on.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "common.h"
#include "gfx_cairo.h"
#include "ui.h"

namespace window {

constexpr double kOpenTime = 0.42, kCloseTime = 0.28;

// The window's content, drawn at device resolution.
struct Page {
    std::unique_ptr<ui::Ui> ui;
    gfx::CairoGfx gfx;
    std::vector<uint32_t> px;  // w * h premultiplied BGRA
    int w = 0, h = 0;

    void init(Host& host) {
        gfx::loadFonts(app::resourceDir());
        ui.reset(new ui::Ui(host));
        ui->animations = app::env("CURSOR_TRAILBLAZER_NO_ANIM").empty();
    }

    // scale: device pixels per design unit.
    void render(int pw, int ph, float scale, double t) {
        if (pw != w || ph != h) {
            w = pw;
            h = ph;
            px.assign((size_t)w * h, 0);
        } else {
            std::fill(px.begin(), px.end(), 0u);
        }
        gfx.begin(px.data(), w, h, w);
        gfx.scale(scale);
        ui->draw(gfx, t, scale);
        gfx.end();
    }
};

// Decodes the first character of UTF-8 text; 0 if there is none.
inline unsigned firstCodepoint(const char* s) {
    const unsigned char* u = (const unsigned char*)s;
    if (!u[0]) return 0;
    if (u[0] < 0x80) return u[0];
    if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) return (u[0] & 0x1F) << 6 | (u[1] & 0x3F);
    return 0x250;  // anything longer is outside what the search box accepts
}

}  // namespace window
