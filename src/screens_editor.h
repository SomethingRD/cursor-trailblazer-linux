// The Workshop editors: Color, Style and Full Custom, their metadata and
// validation pages. Part of ui.h.
#pragma once

namespace ui {

inline Color fromHsv(float h, float s, float v) {
    float c[3];
    fx::hsv(h, s, v, c);
    return {(int)c[0], (int)c[1], (int)c[2]};
}

inline void Ui::pageTitle(Gfx& g, const icons::Icon& art, const std::string& name) {
    icon(g, art, 430, 40, 36, WHITE);
    text(g, 480, 58, name, 30, 800, WHITE);
}

// The square-ish preview on the right of the editor tabs: a figure of eight,
// or the pointer while it is inside.
inline void Ui::previewBox(Gfx& g, float x, float y, float w, float h, const fx::Look& look) {
    rect(g, x, y, w, h, 18, BOX);
    const double life = look.lifetime();
    auto eight = [w, h](double pt) {
        return Pt{w / 2 + w * 0.33f * (float)std::sin(pt * 2.4), h / 2 + h * 0.27f * (float)std::sin(pt * 4.8)};
    };
    g.save();
    g.clip(x, y, w, h, 18);
    Pt at = eight(t_);
    const bool follow = over(hid(BIG)) && !trail_.empty();
    if (follow) at = {trail_.back().x - ox_ - x, trail_.back().y - oy_ - y};
    const float px = at.x * ps_, py = at.y * ps_;
    boxSparks_.step(dt_, px, py, std::hypot(px - boxLast_[0], py - boxLast_[1]), true, look, ps_ * 0.65f);
    boxLast_[0] = px;
    boxLast_[1] = py;
    if (follow) {
        std::vector<trail::Point> pts;
        for (const Move& v : trail_)
            if (t_ - v.t < life) pts.push_back({(v.x - ox_ - x) * ps_, (v.y - oy_ - y) * ps_, v.t});
        previewTrail(g, x, y, w, h, look, pts, t_, 1, &boxSparks_);
    } else {
        preview(g, x, y, w, h, look, eight, t_, life, 1, &boxSparks_);
    }
    head(g, x + at.x, y + at.y, look, true, h < 200 ? 0.75f : 1, 1);
    g.restore();
    hit(x, y, w, h, hid(BIG));
}

// The image upload area and its states: empty, filled, or a refused file.
inline void Ui::uploader(Gfx& g, int slot, const std::string& label) {
    icon(g, icons::IMAGE_UPLOAD(), 431, 112, 30, WHITE);
    text(g, 474, 127, label, 16.5f, 800, WHITE);
    const wk::Picture& p = slotPicture(slot);

    if (errorSlot_ == slot) {
        rect(g, 429, 160, 395, 135, 46, BOX);
        outline(g, 429, 160, 395, 135, 46, 3, RED);
        centered(g, 626, 213, "Drag and drop...", 19, 800, WHITE);
        centered(g, 626, 240, "or click to select", 19, 800, WHITE);
        hit(429, 160, 395, 135, hid(UPLOAD, slot));
        lift(g, hid(UPLOAD, slot), 429, 160, 395, 135, 46);
        icon(g, icons::VALIDATION_PROBLEM(), 852, 178, 30, GOLD);
        text(g, 892, 193, fit(g, error_[0], 19, 800, 360), 19, 800, WHITE);
        text(g, 852, 232, fit(g, error_[1], 15, 400, 390), 15, 400, WHITE);
        text(g, 852, 254, fit(g, error_[2], 15, 400, 390), 15, 400, WHITE);
        button(g, hid(UPLOAD, slot + 10), 852, 274, 136, 40, "Pick another", 14, BOX);
        return;
    }
    if (p.empty()) {
        rect(g, 429, 160, 395, 135, 46, BOX);
        centered(g, 626, 213, "Drag and drop...", 19, 800, WHITE);
        centered(g, 626, 240, "or click to select", 19, 800, WHITE);
        hit(429, 160, 395, 135, hid(UPLOAD, slot));
        lift(g, hid(UPLOAD, slot), 429, 160, 395, 135, 46);
        return;
    }
    rect(g, 429, 160, 395, 135, 46, BOX);
    rect(g, 432, 163, 138, 129, 43, OFFTAB);
    if (auto sprite = host_.model().art.sprite(p)) {
        const int n = std::min(512, (int)std::ceil(90 * ps_));
        std::vector<uint32_t> px((size_t)n * n);
        trail::Canvas c{px.data(), n, n, n, 0, 0};
        sprite->draw(c, n / 2.f, n / 2.f, n * 0.98f, 0, 1);
        g.image(px.data(), n, n, 456, 182, 90, 90, 1);
    }
    text(g, 586, 206, fit(g, p.name, 16.5f, 800, 222), 16.5f, 800, WHITE);
    text(g, 586, 230, sizeText(p.bytes.size()), 16.5f, 800, WHITE);
    text(g, 586, 250, std::to_string(p.w) + "x" + std::to_string(p.h), 16.5f, 800, WHITE);
    button(g, hid(DROPIMG, slot), 833, 160, 136, 60, "Discard", 22, BOX);
    button(g, hid(UPLOAD, slot), 833, 236, 136, 60, "Change", 22, BOX);
}

// The number at the right of a slider's name. Double-click it to type an exact
// value, decimals included; Enter keeps it and Esc drops it.
inline void Ui::valueLabel(Gfx& g, int n, float rx, float cy, float value, int format) {
    const bool editing = focus_ == F_NUMBER && numId_ == hid(PARAM, n);
    const std::string unit = unitOf(format);
    const std::string shown = editing ? numText_ + unit : valueText(value, format);
    const float wide = g.textWidth(shown.c_str(), 16.5f, 800), unitWide = g.textWidth(unit.c_str(), 16.5f, 800);
    const float bx = rx - wide - 12, bw = wide + 24;
    if (editing) {
        rect(g, bx, cy - 16, bw, 32, 10, OFFTAB);
        outline(g, bx, cy - 16, bw, 32, 10, 2, CYAN);
        if (numFresh_ && wide > unitWide) rect(g, rx - wide - 2, cy - 11, wide - unitWide + 4, 22, 5, PURPLE);
    }
    right(g, rx, cy, shown, 16.5f, 800, WHITE);
    if (editing && !numFresh_ && std::fmod(t_, 1.0) < 0.55) rect(g, rx - unitWide + 1, cy - 11, 2, 22, 1, CYAN);
    hit(bx, cy - 16, bw, 32, hid(VALUE, n));
    if (!editing) lift(g, hid(VALUE, n), bx, cy - 16, bw, 32, 10);
}

// An icon, a name, the value, and a track with three marks under it.
inline void Ui::param(Gfx& g, int n, float x, float y, float w, const icons::Icon& art, const std::string& label,
                      float* value, float lo, float mid, float hi, int format) {
    icon(g, art, x + 2, y - 14, 28, WHITE);
    text(g, x + 45, y, label, 16.5f, 800, WHITE);
    valueLabel(g, n, x + w, y + 2, *value, format);
    track(g, hid(PARAM, n), x, y + 45, w, value, lo, mid, hi, false, format);
    text(g, x + 3, y + 81, valueText(lo, format), 11, 800, WHITE);
    centered(g, x + w / 2, y + 81, valueText(mid, format), 11, 800, WHITE);
    right(g, x + w, y + 81, valueText(hi, format), 11, 800, WHITE);
}

// Spin is either a fixed angle or a speed; the little switch picks which.
inline void Ui::spinParam(Gfx& g, int n, float x, float y, float w, float* value, int* speed) {
    const bool moving = *speed != 0;
    const int format = moving ? AS_SPEED : AS_DEGREES;
    icon(g, icons::SPIN(), x + 2, y - 14, 28, WHITE);
    text(g, x + 45, y, "Spin", 16.5f, 800, WHITE);
    valueLabel(g, 20 + n, x + w, y + 2, *value, format);  // before the switch, which wins where they meet
    const float v = tw(dSpin_[n], moving ? 1.f : 0.f, .18);
    rect(g, x + 92, y - 12, 80, 24, 12, BOX);
    rect(g, x + 92 + 40 * v, y - 12, 40, 24, 12, CYAN);
    centered(g, x + 112, y, "Angle", 12, 800, moving ? FAINT : DARK);
    centered(g, x + 152, y, "Speed", 12, 800, moving ? DARK : FAINT);
    hit(x + 92, y - 14, 40, 28, hid(SPINMODE, n * 2));
    hit(x + 132, y - 14, 40, 28, hid(SPINMODE, n * 2 + 1));
    lift(g, hid(SPINMODE, n * 2), x + 92, y - 12, 40, 24, 12);
    lift(g, hid(SPINMODE, n * 2 + 1), x + 92 + 40, y - 12, 40, 24, 12);
    track(g, hid(PARAM, 20 + n), x, y + 45, w, value, -360, 0, 360, false, format);
    text(g, x + 3, y + 81, valueText(-360, format), 11, 800, WHITE);
    centered(g, x + w / 2, y + 81, valueText(0, format), 11, 800, WHITE);
    right(g, x + w, y + 81, valueText(360, format), 11, 800, WHITE);
}

// A switch with a name, like the one beside "Particles".
inline void Ui::switchRow(Gfx& g, Tween& tween, int id, float x, float y, bool on, const std::string& label,
                          float labelWidth) {
    toggle(g, tween, x, y, on, BOX, 1);
    text(g, x + 76, y + 13, label, 15, 800, on ? WHITE : FAINT);
    hit(x, y - 4, 76 + labelWidth, 34, id);
}

// Image | Color, for a Full Custom trail that doesn't want a picture.
inline void Ui::sourceSwitch(Gfx& g, float x, float y) {
    const bool colors = draft_.trailColors != 0;
    const float v = tw(dSpin_[9], colors ? 1.f : 0.f, .18);
    rect(g, x, y, 240, 42, 21, BOX);
    rect(g, x + 4 + 116 * v, y + 4, 116, 34, 17, CYAN);
    centered(g, x + 62, y + 21, "Image", 15, 800, colors ? FAINT : DARK);
    centered(g, x + 178, y + 21, "Color", 15, 800, colors ? DARK : FAINT);
    hit(x, y, 120, 42, hid(SOURCE, 0));
    hit(x + 120, y, 120, 42, hid(SOURCE, 1));
    lift(g, hid(SOURCE, 0), x + 4, y + 4, 116, 34, 17);
    lift(g, hid(SOURCE, 1), x + 120, y + 4, 116, 34, 17);
}

// Dotted, Tiled and Stretched: how a trail picture follows the path.
inline void Ui::modeTiles(Gfx& g, float x, float y, float w, float h, float gap) {
    static const char* names[3] = {"Dotted", "Tiled", "Stretched"};
    const float tile = (w - 2 * gap) / 3;
    for (int i = 0; i < 3; ++i) {
        const float tx = x + i * (tile + gap), cx = tx + tile / 2, cy = y + h * 0.42f;
        rect(g, tx, y, tile, h, 24, BOX);
        if (draft_.trailMode == i) outline(g, tx, y, tile, h, 24, 3, CYAN);
        const float u = std::min(tile / 125.f, h / 90.f);  // everything below is drawn for 125 x 90
        if (i == wk::DOTTED) {
            for (int k = 0; k < 4; ++k) circle(g, cx - 39 * u + k * 26 * u, cy, (11 - k * 1.5f) * u, fade(WHITE, 1 - k * 0.2f));
        } else if (i == wk::TILED) {
            for (int k = 0; k < 3; ++k) rect(g, cx - 39 * u + k * 27 * u, cy - 13 * u, 24 * u, 26 * u, 6 * u, fade(WHITE, 1 - k * 0.22f));
        } else {
            const Pt band[6] = {{cx - 42 * u, cy - 3 * u}, {cx + 2 * u, cy - 9 * u}, {cx + 42 * u, cy - 14 * u},
                                {cx + 42 * u, cy + 14 * u}, {cx + 2 * u, cy + 9 * u}, {cx - 42 * u, cy + 3 * u}};
            g.fillPoly(band, 6, WHITE);
        }
        centered(g, cx, y + h - 14, names[i], 13, 800, WHITE);
        hit(tx, y, tile, h, hid(TRAILMODE, i));
        lift(g, hid(TRAILMODE, i), tx, y, tile, h, 24);
    }
}

inline void Ui::colorBody(Gfx& g, const fx::Look& look) {
    wk::Creation& c = draft_;
    const Color pure = fromHsv(c.hue, c.sat / 100.f, 1);

    auto rainbowTrack = [&](float y) {
        rect(g, 429, y, 10, 10, 5, fromHsv(0, .73f, 1));
        rect(g, 759, y, 10, 10, 5, fromHsv(360, .73f, 1));
        for (int i = 0; i < 6; ++i)
            g.gradient(434 + i * 55.f, y, 55.4f, 10, fromHsv(i * 60.f, .73f, 1), fromHsv((i + 1) * 60.f, .73f, 1));
    };
    auto blendTrack = [&](float y, Color a, Color b) {
        rect(g, 429, y, 10, 10, 5, a);
        rect(g, 759, y, 10, 10, 5, b);
        g.gradient(434, y, 330, 10, a, b);
    };
    auto line = [&](int n, float y, const char* label, float* v, float lo, float mid, float hi, int format,
                    bool painted) {
        text(g, 429, y, label, 16.5f, 800, WHITE);
        valueLabel(g, n, 769, y, *v, format);
        track(g, hid(PARAM, n), 429, y + 28, 340, v, lo, mid, hi, painted, format);
    };
    rainbowTrack(158);
    line(0, 130, "Hue", &c.hue, 0, 180, 360, AS_DEGREES, true);
    blendTrack(233, {150, 150, 150}, fromHsv(c.hue, 1, 1));
    line(1, 205, "Saturation", &c.sat, 0, 50, 100, AS_PERCENT, true);
    blendTrack(308, {0, 0, 0}, pure);
    line(2, 280, "Brightness", &c.bri, 20, 60, 100, AS_PERCENT, true);
    line(3, 355, "Glow", &c.colorGlow, 0, 100, 200, AS_PERCENT, false);

    toggle(g, dTwo_, 429, 436, c.twoTone != 0, BOX, 1);
    text(g, 505, 449, "Second tail color", 15, 800, WHITE);
    hit(429, 432, 260, 34, hid(TWOTONE));
    if (c.twoTone) {
        rainbowTrack(518);
        line(4, 490, "Tail hue", &c.tailHue, 0, 180, 360, AS_DEGREES, true);
    }
    previewBox(g, 844, 130, 405, 385, look);
    text(g, 862, 492, "Preview", 16.5f, 800, WHITE);
}

inline void Ui::colorTab(Gfx& g) {
    pageTitle(g, icons::TRIO(), "Color");
    colorBody(g, host_.model().art.look(host_.model().s, &draft_, nullptr, nullptr));
}

// The four built-in shapes, as a 2 x 2 block.
inline void Ui::shapeTiles(Gfx& g, float x, float y, float w, float h, float gap) {
    const float tw_ = (w - gap) / 2, th = (h - gap) / 2;
    for (int i = 0; i < 4; ++i) {
        const float tx = x + (i % 2) * (tw_ + gap), ty = y + (i / 2) * (th + gap), cx = tx + 31, cy = ty + th / 2;
        rect(g, tx, ty, tw_, th, 18, BOX);
        if (draft_.shape == i) outline(g, tx, ty, tw_, th, 18, 3, CYAN);
        if (i == wk::RIBBON) {
            stroke(g, {{cx - 14, cy + 11}, {cx + 14, cy - 11}}, 7, WHITE);
        } else if (i == wk::DOTS) {
            circle(g, cx, cy, 10, WHITE);
        } else {
            const int n = 64;
            std::vector<uint32_t> px((size_t)n * n);
            trail::Canvas canvas{px.data(), n, n, n, 0, 0};
            const float white[3] = {255, 255, 255};
            fx::shapeSprite(i).draw(canvas, n / 2.f, n / 2.f, n * 0.98f, 0, 1, white);
            g.image(px.data(), n, n, cx - 16, cy - 16, 32, 32, 1);
        }
        text(g, tx + 54, cy, styleName(i), 13, 800, WHITE);
        hit(tx, ty, tw_, th, hid(SHAPEBTN, i));
        lift(g, hid(SHAPEBTN, i), tx, ty, tw_, th, 18);
    }
}

inline void Ui::styleTab(Gfx& g) {
    pageTitle(g, icons::DOTTRAIL(), "Style");
    wk::Creation& c = draft_;
    Model& m = host_.model();
    const bool pic = !c.trailImage.empty();
    uploader(g, 1, "Image upload");

    // Beside the picture: the built-in shapes, or with a picture, how it follows the path.
    if (errorSlot_ != 1) {
        icon(g, pic ? icons::DOTTRAIL() : icons::SPARKLE(), 986, 112, 30, WHITE);
        text(g, 1029, 127, pic ? "Layout" : "Shape", 16.5f, 800, WHITE);
        if (pic) modeTiles(g, 985, 160, 264, 135, 10);
        else shapeTiles(g, 985, 160, 264, 135, 11);
    }

    // The sliders. A ribbon has a thickness; everything else has a size.
    const bool ribbon = !pic && c.shape == wk::RIBBON;
    const bool spaced = pic ? c.trailMode != wk::STRETCHED : c.shape != wk::RIBBON;
    struct Row { int n; const icons::Icon& art; const char* label; float* v; float lo, mid, hi; int format; };
    std::vector<Row> rows;
    if (ribbon) rows.push_back({0, icons::SIZE(), "Thickness", &c.thickness, 40, 100, 250, AS_PERCENT});
    else rows.push_back({0, icons::SIZE(), "Size", &c.thickness, 40, 100, 250, AS_TIMES});
    if (spaced) rows.push_back({1, icons::SPACING(), "Spacing", &c.spacing, 65, 100, 175, AS_PERCENT});
    rows.push_back({2, icons::SIZE(), "Taper", &c.taper, 25, 100, 200, AS_PERCENT});
    rows.push_back({3, icons::FADE(), "Fade", &c.fade, 50, 100, 145, AS_PERCENT});
    if (!pic) rows.push_back({4, icons::SPARKLE(), "Glow", &c.styleGlow, 0, 100, 200, AS_PERCENT});
    static const float colX[3] = {429, 726, 1022}, colW[3] = {227, 226, 227};
    for (size_t i = 0; i < rows.size(); ++i)
        param(g, rows[i].n, colX[i % 3], i < 3 ? 356.f : 494.f, colW[i % 3], rows[i].art, rows[i].label, rows[i].v,
              rows[i].lo, rows[i].mid, rows[i].hi, rows[i].format);
    // The preview takes whatever room the sliders leave.
    const size_t used = rows.size();
    const float px = used <= 3 ? 429.f : colX[used % 3];
    previewBox(g, px, 470, 1249 - px, 190, m.art.look(m.s, m.find(m.colorId), &draft_, nullptr));
    text(g, px + 18, 638, "Preview", 16.5f, 800, WHITE);
}

inline void Ui::cursorTab(Gfx& g) {
    pageTitle(g, icons::TAB_CURSOR(), "Cursor");
    uploader(g, 0, "Image upload");
    param(g, 0, 429, 351, 309, icons::SIZE(), "Size", &draft_.cursorSize, 25, 100, 200, AS_TIMES);
    spinParam(g, 0, 844, 351, 309, &draft_.cursorSpin, &draft_.cursorSpeed);
    // What the pointer will look like.
    Model& m = host_.model();
    previewBox(g, 429, 494, 724, 170, m.art.look(m.s, nullptr, nullptr, &draft_));
    text(g, 447, 642, "Preview", 16.5f, 800, WHITE);
}

inline void Ui::trailTab(Gfx& g) {
    pageTitle(g, icons::TAB_TRAIL(), "Trail");
    sourceSwitch(g, 780, 37);
    Model& m = host_.model();
    if (draft_.trailColors) {  // no picture: just the color mixer
        colorBody(g, m.art.look(m.s, nullptr, nullptr, &draft_));
        return;
    }
    wk::Creation& c = draft_;
    uploader(g, 1, "Image upload");
    if (errorSlot_ != 1) {
        icon(g, icons::DOTTRAIL(), 986, 112, 30, WHITE);
        text(g, 1029, 127, "Layout", 16.5f, 800, WHITE);
        modeTiles(g, 985, 160, 264, 135, 10);
    }
    const bool stretched = c.trailMode == wk::STRETCHED;
    param(g, 0, 429, 351, 309, icons::SIZE(), "Size", &c.trailSize, 25, 100, 200, AS_TIMES);
    if (stretched) param(g, 2, 844, 351, 309, icons::SIZE(), "Taper", &c.taper, 25, 100, 200, AS_PERCENT);
    else spinParam(g, 1, 844, 351, 309, &c.trailSpin, &c.trailSpeed);
    if (!stretched) param(g, 1, 429, 494, 309, icons::SPACING(), "Spacing", &c.spacing, 65, 100, 175, AS_PERCENT);
    param(g, 3, stretched ? 429 : 844, 494, 309, icons::FADE(), "Fade", &c.fade, 50, 100, 145, AS_PERCENT);
}

inline void Ui::particlesTab(Gfx& g) {
    pageTitle(g, icons::TAB_PARTICLES(), "Particles");
    wk::Creation& c = draft_;
    switchRow(g, dParticles_, hid(PARTICLESON), 660, 45, c.particles != 0, c.particles ? "On" : "Off", 44);
    switchRow(g, dBurst_, hid(BURSTSW, 0), 852, 45, c.bursts != 0, "Click bursts", 108);
    uploader(g, 2, "Image upload");

    // The preview, with its "Still / Moving / Burst" tabs.
    if (errorSlot_ != 2) {
        static const char* names[3] = {"Still", "Moving", "Burst"};
        for (int i = 0; i < 3; ++i) {
            const float x = 985 + i * 90.f, lower = ptab_ == i ? 0.f : 8.f;
            rect(g, x, 111 + lower, 84, 62, 20, OFFTAB);
            centered(g, x + 42, 137 + lower / 2, names[i], 15, 800, ptab_ == i ? WHITE : PURPLE);
            hit(x, 111, 84, 49, hid(PTAB, i));
            lift(g, hid(PTAB, i), x, 111 + lower, 84, 49 - lower, 20);
        }

        fx::Look look = host_.model().art.look(host_.model().s, nullptr, nullptr, &draft_);
        const float x = 985, y = 160, w = 264, h = 135;
        rect(g, x, y, w, h, 18, BOX);
        g.save();
        g.clip(x, y, w, h, 18);
        const bool moving = ptab_ == 1, burst = ptab_ == 2;
        auto path = [&](double pt) {
            return moving ? Pt{w / 2 + w * 0.34f * (float)std::sin(pt * 3.1), h / 2 + 18 * (float)std::sin(pt * 6.2)}
                          : Pt{w / 2, h / 2};
        };
        const Pt at = path(t_);
        const float px = at.x * ps_, py = at.y * ps_;
        const float moved = std::hypot(px - boxLast_[0], py - boxLast_[1]);
        if (burst && c.bursts && t_ - burstAt_ > 1.2) {  // a left click, then a right click, and so on
            boxSparks_.click(px, py, burstSide_ != 0, look, ps_ * 0.65f);
            burstSide_ ^= 1;
            burstAt_ = t_;
        }
        boxSparks_.step(dt_, px, py, moving ? moved : 0, c.particles != 0, look, ps_ * 0.65f);
        boxLast_[0] = px;
        boxLast_[1] = py;
        preview(g, x, y, w, h, look, path, t_, moving ? look.lifetime() : 0.001, 1, &boxSparks_);
        head(g, x + at.x, y + at.y, look, true, 0.75f, 1);
        if (burst && !c.bursts) centered(g, x + w / 2, y + h - 22, "Turn on Click bursts to see them", 13, 800, FAINT);
        g.restore();
        text(g, 1000, 276, burst && burstAt_ > 0 ? (burstSide_ ? "Left click" : "Right click") : "Preview", 16.5f, 800, WHITE);
    }

    if (ptab_ == 2) {
        param(g, 5, 429, 356, 227, icons::SPARKLE(), "Burst", &c.burstAmount, 25, 100, 300, AS_PERCENT);
        param(g, 6, 726, 356, 226, icons::AMOUNT(), "Left click", &c.burstLeft, 0, 100, 200, AS_PERCENT);
        param(g, 7, 1022, 356, 227, icons::AMOUNT(), "Right click", &c.burstRight, 0, 100, 200, AS_PERCENT);
        param(g, 8, 429, 494, 227, icons::SPEED(), "Strength", &c.burstStrength, 25, 100, 300, AS_PERCENT);
        icon(g, icons::SPREAD(), 728, 480, 28, WHITE);
        text(g, 771, 494, "Ripple", 16.5f, 800, WHITE);
        switchRow(g, dRipple_, hid(BURSTSW, 1), 726, 530, c.ripple != 0, c.ripple ? "On" : "Off", 44);
    } else {
        param(g, 0, 429, 356, 227, icons::AMOUNT(), "Amount", &c.amount, 25, 100, 250, AS_PERCENT);
        param(g, 1, 726, 356, 226, icons::SPEED(), "Speed", &c.pSpeed, 25, 100, 300, AS_PERCENT);
        param(g, 2, 1022, 356, 227, icons::GRAVITY(), "Gravity", &c.gravity, 25, 100, 250, AS_PERCENT);
        param(g, 3, 429, 494, 227, icons::LIFETIME(), "Lifetime", &c.lifetime, 350, 1500, 3500, AS_SECONDS);
        param(g, 4, 726, 494, 226, icons::SPREAD(), "Spread", &c.spread, 30, 100, 225, AS_PERCENT);
        spinParam(g, 2, 1022, 494, 227, &c.pSpin, &c.pSpinSpeed);
    }
}

inline void Ui::metadataTab(Gfx& g) {
    pageTitle(g, icons::METADATA(), "Metadata");
    const bool full = draft_.kind == wk::FULL;
    float top = 112;
    if (full) {
        uploader(g, 3, "Tray icon");
        top = 344;
    }

    auto heading = [&](float x, float y, const icons::Icon& art, const char* name, const char* limit) {
        icon(g, art, x, y, 30, WHITE);
        text(g, x + 43, y + 6, name, 13, 800, WHITE);
        text(g, x + 43, y + 22, limit, 11, 400, WHITE);
    };
    auto box = [&](int which, float x, float y, float w, float h, const char* hint, const std::string& value) {
        rect(g, x, y, w, h, 14, BOX);
        const bool on = focus_ == which;
        if (on) outline(g, x, y, w, h, 14, 2, PURPLE);
        const float cy = y + h / 2;
        g.save();
        g.clip(x + 10, y, w - 20, h, 0);
        float caret = x + 15;
        if (value.empty() && !on) {
            text(g, x + 15, cy, hint, 16, 400, DIM);
        } else {
            const float wide = g.textWidth(value.c_str(), 16, 400);
            const float off = std::max(0.f, wide - (w - 34));
            text(g, x + 15 - off, cy, value, 16, 400, WHITE);
            caret = x + 16 - off + wide;
        }
        if (on && std::fmod(t_, 1.0) < 0.55) rect(g, caret, cy - 10, 2, 20, 1, CYAN);
        g.restore();
        hit(x, y, w, h, hid(FIELD, which - F_NAME));
        if (!on) lift(g, hid(FIELD, which - F_NAME), x, y, w, h, 14);
    };

    heading(431, top, icons::FIELD_TITLE(), "Creation name", "32 characters");
    box(F_NAME, 429, top + 37, 226, 44, "What\xE2\x80\x99s the name?", draft_.name);
    heading(431, top + 98, icons::FIELD_ARTIST(), "Your name", "16 characters");
    box(F_AUTHOR, 429, top + 146, 226, 50, "Sign your name...", draft_.author);

    // The description, wrapped, scrolling to stay with the caret.
    const float x = 684, y = top + 35, w = 558, h = full ? 281.f : 420.f;
    icon(g, icons::FIELD_DESCRIPTION(), x + 3, top - 2, 30, WHITE);
    text(g, x + 45, top + 13, "Description", 16.5f, 800, WHITE);
    right(g, x + w, top + 13, std::to_string(wk::charCount(draft_.description)) + " / " +
                                  std::to_string(wk::kMaxDescription), 11, 400, FAINT);
    rect(g, x, y, w, h, 14, BOX);
    const bool on = focus_ == F_DESC;
    if (on) outline(g, x, y, w, h, 14, 2, PURPLE);
    if (draft_.description.empty() && !on) {
        text(g, x + 15, y + 24, "Describe and write ANYTHING!", 16, 400, DIM);
    } else {
        const std::vector<std::string> lines = wrap(g, draft_.description, 16, 400, w - 34);
        const float most = std::max(0.f, lines.size() * 23.f - (h - 24));
        descScroll_ = std::clamp(descScroll_, 0.f, most);
        g.save();
        g.clip(x, y + 8, w, h - 16, 0);
        for (size_t i = 0; i < lines.size(); ++i) {
            const float cy = y + 24 + i * 23 - descScroll_;
            if (cy > y - 10 && cy < y + h + 10) text(g, x + 15, cy, lines[i], 16, 400, WHITE);
        }
        if (on && std::fmod(t_, 1.0) < 0.55)
            rect(g, x + 16 + g.textWidth(lines.back().c_str(), 16, 400),
                 y + 14 + (lines.size() - 1) * 23.f - descScroll_, 2, 20, 1, CYAN);
        g.restore();
    }
    hit(x, y, w, h, hid(FIELD, 2));
    if (!on) lift(g, hid(FIELD, 2), x, y, w, h, 14);
}

inline void Ui::checkTab(Gfx& g) {
    const std::vector<wk::Issue> issues = wk::validate(draft_);
    int problems = 0;
    for (const wk::Issue& i : issues) problems += i.problem;
    const int warnings = (int)issues.size() - problems;

    icon(g, icons::VALIDATION_OK_OUTLINE(), 430, 42, 36, WHITE);
    text(g, 478, 49, "Validation", 30, 800, WHITE);
    text(g, 478, 77, std::to_string(problems) + (problems == 1 ? " issue, " : " issues, ") +
                         std::to_string(warnings) + (warnings == 1 ? " warning" : " warnings"), 18, 400, WHITE);

    if (issues.empty()) {
        circle(g, 845, 271, 75, BOX);
        icon(g, icons::VALIDATION_OK(), 805, 231, 80, GREEN);
        centered(g, 845, 388, "All good!", 32, 800, WHITE);
        centered(g, 845, 424, "Your creation is ready to save and share.", 17, 400, WHITE);
        button(g, hid(EXPORTBTN), 747, 456, 196, 51, "Export", 17, PURPLE);
    } else {
        std::vector<int> shown;
        const bool any = showProblems_ || showWarnings_;
        for (size_t i = 0; i < issues.size(); ++i)
            if (!any || (issues[i].problem ? showProblems_ : showWarnings_)) shown.push_back((int)i);
        const float top = 103, room = 512;
        const float most = std::max(0.f, shown.size() * 51.f - room);
        listScroll_ = std::clamp(listScroll_, 0.f, most);
        g.save();
        g.clip(420, top, 844, room, 0);
        cy0_ = top + oy_;
        cy1_ = top + room + oy_;
        static const char* tabNames[6] = {"Look", "Cursor", "Trail", "Particles", "Metadata", "Validation"};
        for (size_t n = 0; n < shown.size(); ++n) {
            const wk::Issue& issue = issues[shown[n]];
            const float y = top + n * 51.f - listScroll_;
            if (y > top + room || y + 48 < top) continue;
            rect(g, 426, y, 832, 48, 24, BOX);
            text(g, 444, y + 24, issue.problem ? "Problem" : "Warning", 15, 800, issue.problem ? RED : GOLD);
            text(g, 585, y + 25, issue.text, 15, 800, WHITE);
            const char* where = draft_.kind != wk::FULL && issue.tab != wk::TAB_META
                                    ? (draft_.kind == wk::COLOR ? "Color" : "Style")
                                    : tabNames[issue.tab];
            right(g, 1242, y + 25, where, 15, 800, WHITE);
            hit(426, y, 832, 48, hid(ROW, shown[n]));
            lift(g, hid(ROW, shown[n]), 426, y, 832, 48, 24);
        }
        g.restore();
        cy0_ = -1e6f;
        cy1_ = 1e6f;
        if (shown.empty()) centered(g, 842, 300, "Nothing of that kind.", 17, 400, FAINT);
    }

    rect(g, 426, 625, 832, 48, 24, BOX);
    text(g, 444, 649, "Filters", 15, 800, {125, 115, 200});
    for (int i = 0; i < 2; ++i) {
        const float x = i ? 661.f : 531.f;
        const bool on = i ? showWarnings_ : showProblems_;
        outline(g, x, 634, 30, 30, 15, 3, on ? CYAN : EDGE);
        if (on) circle(g, x + 15, 649, 7, CYAN);
        text(g, x + 41, 650, i ? "Warning" : "Problem", 15, 800, WHITE);
        hit(x - 4, 631, 124, 36, hid(FILTER, i));
        lift(g, hid(FILTER, i), x - 4, 631, 122, 36, 18);
    }
}

inline void Ui::editorScreen(Gfx& g) {
    Model& m = host_.model();
    const bool full = draft_.kind == wk::FULL;

    // --- the sidebar ---
    icon(g, full ? icons::COMET() : draft_.kind == wk::COLOR ? icons::TRIO() : icons::DOTTRAIL(), 30, 26, 50,
         WHITE);
    text(g, 92, 40, "Editing", 17, 400, WHITE);
    text(g, 92, 62, fit(g, title(draft_), 20, 800, 290), 20, 800, WHITE);
    splitPill(g, 27, 86, 305, 57, 134, "Discard", hid(DISCARD), "Save!", hid(SAVE), 0);

    const fx::Look look = draft_.kind == wk::COLOR ? m.art.look(m.s, &draft_, m.find(m.styleId), nullptr)
                          : draft_.kind == wk::STYLE ? m.art.look(m.s, m.find(m.colorId), &draft_, nullptr)
                                                     : m.art.look(m.s, nullptr, nullptr, &draft_);
    livePreview(g, 27, 150, 305, 291 + dy(), look, false, true);
    const std::string by = wk::trimmed(draft_.author).empty() ? "nobody yet" : draft_.author;
    sidebarControls(g, m, "Your creation", title(draft_) + " by " + by);

    // --- the tab pills ---
    auto tab = [&](int which, const icons::Icon& art, const std::string& name, float y0, float y1) {
        const bool on = tab_ == which;
        const float y = y0, h = y1 - y0;
        rect(g, 340, y, 46, h, 23, on ? BOX : OFFTAB);
        const Color ink = on ? WHITE : DIM;
        icon(g, art, 352, y + 14, 22, ink, 90);
        const float cy = (y + 40 + y1 - 8) / 2, wide = g.textWidth(name.c_str(), 16.5f, 800);
        g.save();
        g.translate(363, cy);
        g.rotate(90);
        text(g, -wide / 2, 0, name, 16.5f, 800, ink);
        g.restore();
        hit(340, y, 46, h, hid(TAB, which));
        lift(g, hid(TAB, which), 340, y, 46, h, 23);
    };
    if (full) {
        tab(wk::TAB_CURSOR, icons::TAB_CURSOR(), "Cursor", 19, 143);
        tab(wk::TAB_TRAIL, icons::TAB_TRAIL(), "Trail", 151, 251);
        tab(wk::TAB_PARTICLES, icons::TAB_PARTICLES(), "Particles", 259, 401);
        tab(wk::TAB_META, icons::METADATA(), "Metadata", 409, 557);
    } else {
        tab(wk::TAB_LOOK, icons::TAB_TRAIL(), draft_.kind == wk::COLOR ? "Color" : "Style", 19, 143);
        tab(wk::TAB_META, icons::METADATA(), "Metadata", 151, 299);
    }
    // Export, then validation.
    rect(g, 340, 583, 46, 46, 23, BOX);
    stroke(g, {{363, 606}, {363, 596}}, 2.6f, WHITE);
    stroke(g, {{358, 601}, {363, 596}, {368, 601}}, 2.6f, WHITE);
    stroke(g, {{355, 608}, {355, 612}, {357, 614}, {369, 614}, {371, 612}, {371, 608}}, 2.6f, WHITE);
    hit(340, 583, 46, 46, hid(EXPORTBTN));
    lift(g, hid(EXPORTBTN), 340, 583, 46, 46, 23);
    const bool checking = tab_ == wk::TAB_CHECK;
    rect(g, 340, 640, 46, 46, 23, checking ? CYAN : BOX);
    icon(g, icons::VALIDATION_OK_OUTLINE(), 349, 649, 28, checking ? BG : WHITE);
    hit(340, 640, 46, 46, hid(CHECK));
    lift(g, hid(CHECK), 340, 640, 46, 46, 23);

    rect(g, 394, 14, 6, height - 30, 3, LINE);

    // --- the page, which eases in when the tab changes ---
    const float in = tw(dTab_, 1, .18);
    const float cx = dx() / 2, cy = dy() / 2 + (1 - in) * 14;
    g.save();
    g.clip(400, 0, width - 400, height, 0);
    g.translate(cx, cy);
    ox_ = cx;
    oy_ = cy;
    switch (tab_) {
    case wk::TAB_LOOK: draft_.kind == wk::COLOR ? colorTab(g) : styleTab(g); break;
    case wk::TAB_CURSOR: cursorTab(g); break;
    case wk::TAB_TRAIL: trailTab(g); break;
    case wk::TAB_PARTICLES: particlesTab(g); break;
    case wk::TAB_META: metadataTab(g); break;
    default: checkTab(g); break;
    }
    ox_ = oy_ = 0;
    g.restore();
}

}  // namespace ui
