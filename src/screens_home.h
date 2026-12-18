// The home page, the details page, the view-all page, the Workshop banner, the
// loading screen and the dialogs. Part of ui.h.
#pragma once

namespace ui {

inline const char* kLengthNames[3] = {"Short", "Medium", "Long"};
inline const char* kSizeNames[3] = {"Small", "Medium", "Large"};

// Where the cards and the top row sit (design units).
constexpr float kLeft = 401.4f, kPitch = 277.8f, kCardW = 256, kCardH = 72, kRight = 38;
constexpr float kBarY = 30.5f, kBarH = 54, kSection = 216.6f;

// ---------- previews ----------

// Draws a trail (points already in buffer pixels) through the same code as the
// desktop overlay. `zoom` makes everything bigger, for the big panels.
inline void Ui::previewTrail(Gfx& g, float x, float y, float w, float h, const fx::Look& look,
                             const std::vector<trail::Point>& pts, double now, float alpha,
                             const fx::Particles* sparks, float zoom) {
    const int pw = (int)std::ceil(w * ps_), ph = (int)std::ceil(h * ps_);
    if (pw <= 0 || ph <= 0) return;
    trail::Trail tr;
    for (const trail::Point& p : pts) tr.add(p.x, p.y, p.t);
    const bool trailing = tr.visible(now, look.base);
    if (!trailing && (!sparks || sparks->empty())) return;
    buf_.assign((size_t)pw * ph, 0);
    trail::Canvas c{buf_.data(), pw, pw, ph, 0, 0};
    fx::drawTrail(c, tr, now, look, ps_ * 0.65f * zoom);
    if (sparks) sparks->draw(c, look, ps_ * 0.65f * zoom);
    g.image(buf_.data(), pw, ph, x, y, pw / ps_, ph / ps_, alpha);
}

template <class F>
void Ui::preview(Gfx& g, float x, float y, float w, float h, const fx::Look& look, F path, double now,
                 double life, float alpha, const fx::Particles* sparks, float zoom) {
    std::vector<trail::Point> pts;
    for (int i = 0; i <= 48; ++i) {
        const double pt = now - life * (1 - i / 48.0);
        const Pt p = path(pt);
        pts.push_back({p.x * ps_, p.y * ps_, pt});
    }
    previewTrail(g, x, y, w, h, look, pts, now, alpha, sparks, zoom);
}

// The cursor at the head of a preview: the creation's picture, the dot, or a
// normal arrow.
inline void Ui::head(Gfx& g, float x, float y, const fx::Look& look, bool dot, float scale, float alpha) {
    if (look.cursorImage) {
        const float base[3] = {34, 48, 66};
        const float side = base[look.base.size] * look.cursorScale * 0.8f * scale;
        const int n = std::min(512, (int)std::ceil(side * 1.5f * ps_) + 2);
        std::vector<uint32_t> px((size_t)n * n);
        trail::Canvas c{px.data(), n, n, n, 0, 0};
        look.cursorImage->draw(c, n / 2.f, n / 2.f, side * ps_,
                               look.angleAt(t_, look.cursorSpin, look.cursorSpinning), 1);
        g.image(px.data(), n, n, x - n / ps_ / 2, y - n / ps_ / 2, n / ps_, n / ps_, alpha);
    } else if (dot) {
        const float radius = look.radius() * 0.65f * 1.7f * look.cursorScale * scale;
        const int n = std::min(512, 2 * ((int)std::ceil(radius * ps_) + 1));
        std::vector<uint32_t> px((size_t)n * n);
        trail::dot(px.data(), n, std::min(radius * ps_, n / 2.f - 1), look.head, look.rainbow);
        for (uint32_t& v : px) {  // the rasterizer's dot has straight alpha
            const uint32_t a = v >> 24, r = (v >> 16 & 255) * a / 255, gr = (v >> 8 & 255) * a / 255,
                           b = (v & 255) * a / 255;
            v = a << 24 | r << 16 | gr << 8 | b;
        }
        g.image(px.data(), n, n, x - n / ps_ / 2, y - n / ps_ / 2, n / ps_, n / ps_, alpha);
    } else {
        const float v[7][2] = {{0, 0}, {0, 19}, {4.5f, 15}, {8, 22}, {11, 20.5f}, {8, 14}, {14, 14}};
        Pt p[7];
        for (int i = 0; i < 7; ++i) p[i] = {x + v[i][0] * scale, y + v[i][1] * scale};
        g.fillPoly(p, 7, fade(WHITE, alpha));
        g.line(p, 7, 1.2f, fade({0, 0, 0}, alpha), true);
    }
}

// The circling preview in the sidebar, with its particles.
inline void Ui::livePreview(Gfx& g, float x, float y, float w, float h, const fx::Look& look, bool paused,
                            bool dot) {
    rect(g, x, y, w, h, 14, BOX);
    const float ry = 72 * h / 291;
    auto circle = [w, h, ry](double pt) {
        return Pt{w / 2 - 0.5f + 82 * (float)std::cos(pt * 5.2), h / 2 - 0.5f + ry * (float)std::sin(pt * 5.2)};
    };
    const double pt = paused ? 0 : t_;
    const Pt at = circle(pt);
    if (!paused) {
        const float px = at.x * ps_, py = at.y * ps_;
        const float moved = sideSparks_.empty() ? 0 : std::hypot(px - sideLast_[0], py - sideLast_[1]);
        sideLast_[0] = px;
        sideLast_[1] = py;
        sideSparks_.step(dt_, px, py, moved, true, look, ps_ * 0.65f);
        g.save();
        g.clip(x, y, w, h, 14);
        preview(g, x, y, w, h, look, circle, pt, look.lifetime(), 1, &sideSparks_);
        g.restore();
    }
    head(g, x + at.x, y + at.y, look, dot && !paused, 1, 1);
}

// The part of the sidebar that the home page and the editor share.
inline void Ui::sidebarControls(Gfx& g, Model& m, const std::string& heading, const std::string& caption) {
    const float down = dy();
    centered(g, 174.6f, 462 + down, heading, 20.5f, 400, WHITE);
    centered(g, 174.1f, 483.8f + down, fit(g, caption, 15, 400, 340), 15, 400, WHITE);

    auto slider = [&](float cy, const char* label, const char* const* names, int v, Kind k) {
        text(g, 19.5f, cy + down - 1.2f, label, 14, 800, WHITE);
        right(g, 327.5f, cy + down - 1.2f, names[v], 14, 400, WHITE);
        rect(g, 19.5f, cy + down + 21, 308.5f, 10, 5, BOX);
        circle(g, 28.5f + 145.5f * v, cy + down + 26, drag_ == hid(k) ? 11.5f : 9.3f, WHITE);
        text(g, 19.5f, cy + down + 42.6f, names[0], 12, 400, WHITE);
        right(g, 327.5f, cy + down + 42.6f, names[2], 12, 400, WHITE);
        hit(19, cy + down + 12, 309, 28, hid(k));
    };
    slider(516.3f, "Length", kLengthNames, m.s.length, LEN);
    slider(587.5f, "Size", kSizeNames, m.s.size, SIZE_);

    toggle(g, dDot_, 20, 648 + down, m.dot, BOX, 1);
    text(g, 91.3f, 660.5f + down, "Dot Cursor", 12, 400, WHITE);
    hit(19, 643 + down, 150, 34, hid(DOT));
}

// Two buttons sharing one pill. With solo = 1 only the first is left.
inline void Ui::splitPill(Gfx& g, float x, float y, float w, float h, float cut, const std::string& a, int ida,
                          const std::string& b, int idb, float solo) {
    const float cy = y + h / 2, r = h / 2;
    rect(g, x, y, w, h, r, BOX);
    const float aw = cut - x + (x + w - cut) * solo;
    const float shown = std::clamp(1 - solo * 1.5f, 0.f, 1.f);
    const float bar = h * 0.72f;
    if (shown > 0) {
        centered(g, (cut + 3 + x + w) / 2 + 30 * solo, cy - 1.2f, b, 20, 800, fade(WHITE, shown));
        rect(g, cut - 2 + 30 * solo, cy - bar / 2, 5, bar, 2.5f, fade(BG, shown));
    }
    centered(g, x + aw / 2, cy - 1.2f, a, 20, 800, WHITE);
    if (solo < 0.5f) {
        hit(x, y, cut - x, h, ida);
        hit(cut + 1, y, x + w - cut - 1, h, idb);
        lift(g, ida, x + 1, y + 1, cut - x - 4, h - 2, r - 1);
        lift(g, idb, cut + 4, y + 1, x + w - cut - 5, h - 2, r - 1);
    } else {
        hit(x, y, w, h, ida);
        lift(g, ida, x + 1, y + 1, w - 2, h - 2, r - 1);
    }
}

inline void Ui::homeSidebar(Gfx& g, Model& m) {
    {  // the comet icon: a solid tapered capsule, brighter at the head, with a soft glow
        const float box = 84, ox = 14, oy = 14;
        const int n = (int)std::ceil(box * ps_);
        if (iconN_ != n) {
            iconN_ = n;
            iconPx_.assign((size_t)n * n, 0);
            const float hx = 57, hy = 47, hr = 14, tx = 36, ty = 67, tr = 5;
            const float ax = hx - tx, ay = hy - ty, len2 = ax * ax + ay * ay;
            const float tail[3] = {64, 128, 160}, tip[3] = {180, 235, 255}, halo[3] = {110, 200, 245};
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    const float X = ox + (x + 0.5f) * box / n, Y = oy + (y + 0.5f) * box / n;
                    const float t = std::clamp(((X - tx) * ax + (Y - ty) * ay) / len2, 0.f, 1.f);
                    const float r = tr + (hr - tr) * t;
                    const float sd = std::hypot(X - (tx + ax * t), Y - (ty + ay * t)) - r;
                    const float cover = std::clamp(0.5f - sd * ps_, 0.f, 1.f);
                    const float glow = sd > 0 ? 0.34f * (0.55f + 0.45f * t) * std::exp(-sd / 4.6f) : 0.f;
                    const float body = std::pow(t, 1.15f);
                    float out[4] = {0, 0, 0, cover + glow * (1 - cover)};
                    for (int k = 0; k < 3; ++k)
                        out[k] = (tail[k] + (tip[k] - tail[k]) * body) * cover + halo[k] * glow * (1 - cover);
                    const uint32_t a = (uint32_t)(std::clamp(out[3], 0.f, 1.f) * 255 + 0.5f);
                    iconPx_[(size_t)y * n + x] = a << 24 | (uint32_t)std::min(255.f, out[0]) << 16 |
                                                 (uint32_t)std::min(255.f, out[1]) << 8 |
                                                 (uint32_t)std::min(255.f, out[2]);
                }
        }
        g.image(iconPx_.data(), n, n, ox, oy, box, box, 1);
    }
    text(g, 92.3f, 41.7f, "Cursor Trailblazer", 22, 800, CYAN);
    text(g, 93.2f, 65.9f, "meow meow meow", 17.5f, 400, CYAN);

    // Exit is redundant when closing already quits.
    const float solo = tw(dSolo_, m.toTray ? 0.f : 1.f, .22, EASE_BACK);
    splitPill(g, 22.4f, 94.4f, 304.7f, 64.2f, 173.4f, m.paused ? "Resume" : "Pause", hid(PAUSE), "Exit", hid(EXIT), solo);

    const fx::Look look = m.look();
    livePreview(g, 22.4f, 179.4f, 304.7f, 263 + dy(), look, m.paused, m.dot);

    auto nameOf = [&](const std::string& id, const char* builtin) {
        const wk::Creation* c = m.find(id);
        return c ? title(*c) : std::string(builtin);
    };
    std::string caption;
    if (const wk::Creation* full = m.find(m.fullId)) {
        caption = title(*full) + ", " + kLengthNames[m.s.length] + ", " + kSizeNames[m.s.size];
    } else {
        caption = nameOf(m.colorId, kItems[m.s.color].name) + ", " + kLengthNames[m.s.length] + ", " +
                  kSizeNames[m.s.size] + ", " + nameOf(m.styleId, kItems[6 + m.s.style].name);
    }
    sidebarControls(g, m, "Cursor preview", caption);
}

// One of the right-hand pages, zoomed and faded for transitions.
inline void Ui::layer(Gfx& g, float zoom, float alpha, bool active, int page) {
    g.save();
    g.clip(372, 0, width - 372, height, 0);
    const float cx = (kLeft + width - kRight) / 2, cy = height / 2;
    g.translate(cx, cy);
    g.scale(zoom);
    g.translate(-cx, -cy);
    const size_t before = hits_.size();
    if (page == 2) detailsPage(g, alpha);
    else if (page == 1) listingPage(g, alpha);
    else homePage(g, alpha);
    if (!active) hits_.resize(before);
    g.restore();
}

// The sidebar and the three pages that live beside it.
inline void Ui::homeScreen(Gfx& g, Model& m) {
    homeSidebar(g, m);
    rect(g, 363.5f, 15.5f, 7, height - 31, 3.5f, DIVIDER);
    const int now = homeView_ == DETAILS ? 2 : homeView_ == LISTING ? 1 : 0;
    if (now != page_) {
        pageFrom_ = page_;
        page_ = now;
    }
    for (int i = 0; i < 3; ++i) {
        const float p = tw(dPage_[i], i == now ? 1.f : 0.f, .25);
        if (p <= 0.001f) continue;
        float zoom;  // pages deeper than the one in view shrink away, shallower ones grow past
        if (i == now) zoom = pageFrom_ < now ? 0.92f + 0.08f * p : 1 + 0.08f * (1 - p);
        else zoom = i < now ? 1 + 0.08f * (1 - p) : 0.92f + 0.08f * p;
        layer(g, zoom, p, i == now, i);
    }
    topBar(g, tw(dBar_, now ? 1.f : 0.f, .25), true);
}

// ---------- the five-pointed star ----------

inline void Ui::star(Gfx& g, float cx, float cy, float r, Color c, bool filled, float width) {
    std::vector<Pt> p;
    for (int i = 0; i < 10; ++i) {
        const float a = -1.5708f + i * 0.62832f, rr = i % 2 ? r * 0.44f : r;
        p.push_back({cx + rr * std::cos(a), cy + rr * std::sin(a)});
    }
    if (filled) g.fillPoly(p.data(), (int)p.size(), c);
    g.line(p.data(), (int)p.size(), width, c, true);
}

// ---------- home ----------

inline fx::Look Ui::builtinLook(int i) {
    Model& m = host_.model();
    trail::Settings s = m.s;
    if (i < 6) s.color = i;
    else s.style = i - 6;
    s.size = 1;
    return m.art.look(s, i < 6 ? nullptr : m.find(m.colorId), i < 6 ? m.find(m.styleId) : nullptr, nullptr);
}

inline fx::Look Ui::creationLook(const wk::Creation& c) {
    Model& m = host_.model();
    trail::Settings s = m.s;
    s.size = 1;
    if (c.kind == wk::FULL) return m.art.look(s, nullptr, nullptr, &c);
    return m.art.look(s, c.kind == wk::COLOR ? &c : m.find(m.colorId),
                      c.kind == wk::STYLE ? &c : m.find(m.styleId), nullptr);
}

inline bool Ui::matches(const std::string& name) const {
    std::string a = name, b = wk::trimmed(query_);
    for (char& c : a) c = (char)std::tolower((unsigned char)c);
    for (char& c : b) c = (char)std::tolower((unsigned char)c);
    return a.find(b) != std::string::npos;
}

inline bool Ui::isFav(const std::string& key) const {
    const auto& v = host_.model().favorites;
    return std::find(v.begin(), v.end(), key) != v.end();
}

inline void Ui::toggleFav(const std::string& key) {
    auto& v = host_.model().favorites;
    const auto found = std::find(v.begin(), v.end(), key);
    if (found != v.end()) v.erase(found);
    else v.push_back(key);
    host_.apply();
}

// The cards of one category, as they show on the home page and in view-all.
inline std::vector<Ui::Entry> Ui::entries(int group) {
    Model& m = host_.model();
    std::vector<Entry> out;
    if (group == 0) {
        for (const std::string& key : m.favorites) {
            if (key.size() < 2) continue;
            if (key[0] == 'b') {
                const int i = std::atoi(key.c_str() + 1);
                if (i >= 0 && i < 8 && matches(kItems[i].name)) out.push_back({false, i});
            } else if (key[0] == 'u') {
                const int i = indexOf(key.substr(1));
                if (i >= 0 && matches(title(m.creations[i]))) out.push_back({true, i});
            }
        }
    } else if (group == 1) {
        for (int i = (int)m.creations.size() - 1; i >= 0; --i)  // newest first
            if (matches(title(m.creations[i]))) out.push_back({true, i});
    } else {
        for (int i = group == 2 ? 0 : 6; i < (group == 2 ? 6 : 8); ++i)
            if (matches(kItems[i].name)) out.push_back({false, i});
    }
    return out;
}

inline void Ui::card(Gfx& g, const fx::Look& look, float x, float y, const std::string& name,
                     const std::string& by, bool on, int id, int moreId, int starId, bool fav, float alpha) {
    const bool hovering = over(id) || over(moreId) || over(starId);
    const float more = tw(dMore_[id], hovering ? 1.f : 0.f, .15);
    const float w = kCardW, h = kCardH;
    rect(g, x, y, w, h, 14, fade(BOX, alpha));

    fx::Look l = look;
    g.save();
    g.clip(x, y, w, h, 14);
    Pt at{w - 48, h / 2};
    if (hovering) {
        // Glides to the right, waits for the tail to catch up, repeats. The
        // particles run live, the same as on the big preview.
        if (hoverCard_ != id) {
            hoverCard_ = id;
            hoverSparks_.clear();
            hoverLast_[0] = hoverLast_[1] = -1;
        }
        hoveredAny_ = true;
        const double phase = std::fmod(t_, 1.2);
        auto glide = [&](double pt) {
            const double moved = std::clamp((phase - (t_ - pt)) / 0.8, 0.0, 1.0);
            return Pt{28 + (w - 76) * (float)moved, h / 2};
        };
        at = glide(t_);
        const float px = at.x * ps_, py = at.y * ps_;
        const float moved = hoverLast_[0] < 0 ? 0 : std::hypot(px - hoverLast_[0], py - hoverLast_[1]);
        hoverLast_[0] = px;
        hoverLast_[1] = py;
        hoverSparks_.step(dt_, px, py, moved, true, l, ps_ * 0.65f);
        preview(g, x, y, w, h, l, glide, t_, l.lifetime(), alpha, &hoverSparks_);
    } else {
        l.base.length = 2;
        auto straight = [at](double pt) { return Pt{at.x + (float)pt * 370, at.y}; };
        fx::Particles sparks;  // the same every frame, so they hold still
        if (l.particles) {
            float last = 40 * ps_;
            for (int i = 0; i < 36; ++i) {
                const float px = (40 + (at.x - 40) * (i + 1) / 36.f) * ps_;
                sparks.step(0.03f, px, at.y * ps_, px - last, true, l, ps_ * 0.65f);
                last = px;
            }
        }
        preview(g, x, y, w, h, l, straight, 0, 0.42, alpha, &sparks);
    }
    head(g, x + at.x, y + at.y, l, host_.model().dot, 1, alpha);
    g.restore();

    if (on) outline(g, x - 2, y - 2, w + 4, h + 4, 16, 3, fade(CYAN, alpha));
    text(g, x, y + 91.6f, fit(g, name, 20, 800, w), 20, 800, fade(WHITE, alpha));
    text(g, x, y + 111.2f, fit(g, by, 13, 400, w), 13, 400, fade(WHITE, alpha));
    hit(x, y, w, 122, id);
    lift(g, id, x, y, w, h, 14, alpha);
    if (moreId) {
        if (more > 0.01f) {
            const float bw = 44, bh = 28, cx = x + w - 29, cy = y + 21;
            rect(g, cx - bw / 2, cy - bh / 2, bw, bh, bh / 2, fade(DARK, more * alpha));
            for (int k = -1; k <= 1; ++k) circle(g, cx + k * 8, cy, 2.6f, fade(WHITE, more * alpha));
            lift(g, moreId, cx - bw / 2, cy - bh / 2, bw, bh, bh / 2, alpha);
        }
        hit(x + w - 51, y + 7, 44, 28, moreId);
    }
    if (starId) {  // the favorite star, top left: shows on hover, stays when ticked
        const float pop = tw(dStar_[starId], fav ? 1.f : 0.f, .22, EASE_BACK);
        const float shown = std::max(more, fav ? 1.f : 0.f);
        if (shown > 0.01f) {
            const float cx = x + 21, cy = y + 21, grow = over(starId) ? 1.14f : 1.f;
            circle(g, cx, cy, 15, fade(DARK, 0.55f * shown * alpha));
            if (fav) star(g, cx, cy, 10.5f * grow * std::clamp(0.45f + 0.55f * pop, 0.f, 1.4f), fade(CYAN, alpha), true, 1.6f);
            else star(g, cx, cy, 10 * grow, fade(WHITE, 0.9f * shown * alpha), false, 1.9f);
        }
        hit(x + 4, y + 4, 34, 34, starId);
    }
}

// One card from an entry list.
inline void Ui::entryCard(Gfx& g, const Entry& e, float x, float y, bool inFav, float alpha) {
    Model& m = host_.model();
    if (e.mine) {
        const wk::Creation& c = m.creations[e.idx];
        const std::string by = !wk::trimmed(c.author).empty() ? "by " + c.author
                               : c.kind == wk::COLOR          ? "Color"
                               : c.kind == wk::STYLE          ? "Style"
                                                              : "Full custom";
        const bool ticked = picked_.count(c.id) != 0;
        card(g, creationLook(c), x, y, title(c), by, selecting_ ? ticked : selected(c),
             hid(inFav ? FMINE : MINE, e.idx), selecting_ ? 0 : hid(inFav ? FMINEMORE : MINEMORE, e.idx),
             hid(inFav ? FSTARU : STARU, e.idx), isFav(favKey(c)), alpha);
        if (selecting_) {
            circle(g, x + kCardW - 20, y + 22, 12, fade(ticked ? CYAN : BG, alpha));
            if (ticked) icon(g, icons::VALIDATION_OK_OUTLINE(), x + kCardW - 29, y + 13, 18, fade(DARK, alpha));
        }
    } else {
        card(g, builtinLook(e.idx), x, y, kItems[e.idx].name, "Built-in", selected(e.idx),
             hid(inFav ? FCARD : CARD, e.idx), selecting_ ? 0 : hid(inFav ? FMORE : MORE, e.idx),
             hid(inFav ? FSTARB : STARB, e.idx), isFav(favKey(e.idx)), alpha);
    }
}

// The title of a category: icon, name and a line under it, with the view-all
// arrow at the right end. `y` is where the block starts; the cards sit 70 below.
inline void Ui::sectionHead(Gfx& g, const icons::Icon* art, int group, float y, const std::string& name,
                            const std::string& sub, bool arrow, float alpha) {
    const float cy = y + 27.4f;
    if (art) icon(g, *art, 401, cy - 18, 36, fade(WHITE, alpha));
    else star(g, 419, cy, 14, fade(WHITE, alpha), true, 1.4f);
    text(g, 444.5f, y + 18, name, 20, 800, fade(WHITE, alpha));
    text(g, 444.5f, y + 38.2f, sub, 15.3f, 400, fade(WHITE, alpha));
    if (!arrow) return;
    const float x = width - kRight - 40, by = y + 9;
    rect(g, x, by, 40, 40, 20, fade(BOX, alpha));
    stroke(g, {{x + 16, by + 12.5f}, {x + 24, by + 20}, {x + 16, by + 27.5f}}, 3.2f, fade(WHITE, alpha));
    hit(x, by, 40, 40, hid(VIEWALL, group));
    lift(g, hid(VIEWALL, group), x, by, 40, 40, 20, alpha);
}

inline void Ui::packBar(Gfx& g, float alpha) {
    const float wide = dx(), by = height - 78;
    rect(g, kLeft, by, 840.6f + wide, 60, 30, fade(LILAC, alpha));
    hit(kLeft, by, 840.6f + wide, 60, hid(PANEL));
    const std::string info =
        picked_.empty() ? std::string("Tick the creations to put in the pack")
                        : std::to_string(picked_.size()) + (picked_.size() == 1 ? " creation" : " creations") +
                              "  \xC2\xB7  Creations.cstrpak  \xC2\xB7  " + sizeText(packBytes_);
    text(g, kLeft + 26, by + 30, info, 16, 700, fade(WHITE, alpha));
    button(g, hid(PACK), kLeft + 660 + wide, by + 6, 174, 48, "Export pack", 16, BG,
           picked_.empty() ? FAINT : WHITE, alpha);
}

inline void Ui::homePage(Gfx& g, float alpha) {
    Model& m = host_.model();
    const float wide = dx();
    scroll_ += (scrollGoal_ - scroll_) * (animations ? std::min(1.f, dt_ * 16) : 1.f);
    if (std::fabs(scroll_ - scrollGoal_) < 0.3f) scroll_ = scrollGoal_;

    g.save();
    g.clip(372, 92, width - 372, height - 92, 0);
    cx0_ = 372;
    cy0_ = 92;
    cx1_ = width;
    cy1_ = height;
    g.translate(0, -scroll_);
    oy_ = -scroll_;

    const bool searching = !wk::trimmed(query_).empty();
    float y = 106;
    if (!searching) {
        banner(g, kLeft, 102.9f, 617.2f + wide, alpha);
        const float ix = 1026.3f + wide, iy = 102.9f, iw = 215.8f, ih = 158.5f;
        const float cx = ix + iw / 2, cy = iy + ih / 2;
        rect(g, ix, iy, iw, ih, 14, fade(PURPLE, alpha));
        // The tray with the arrow, and the word, as one group around the middle.
        const float top = cy - 27.2f;
        const Color ink = fade(WHITE, alpha);
        stroke(g, {{cx, top + 1.6f}, {cx, top + 19}}, 3.2f, ink);
        stroke(g, {{cx - 8.5f, top + 11}, {cx, top + 19.5f}, {cx + 8.5f, top + 11}}, 3.2f, ink);
        stroke(g, {{cx - 12.3f, top + 19}, {cx - 12.3f, top + 25}, {cx - 8.5f, top + 29.5f}, {cx + 8.5f, top + 29.5f},
                   {cx + 12.3f, top + 25}, {cx + 12.3f, top + 19}}, 3.2f, ink);
        centered(g, cx, top + 47.2f, "Import", 19, 800, ink);
        hit(ix, iy, iw, ih, hid(IMPORT));
        lift(g, hid(IMPORT), ix, iy, iw, ih, 14, alpha);
        y = 273.4f;
    }

    auto rowRange = [&](int row, size_t count, float cards) {
        rowTop_[row] = cards - scroll_;
        rowMax_[row] = std::max(0.f, count * kPitch - (kPitch - kCardW) - (width - kLeft - kRight));
        rowScroll_[row] = std::min(rowScroll_[row], rowMax_[row]);
    };
    bool any = false;

    // One category: a head and a row of cards that scrolls sideways.
    auto section = [&](int group, const icons::Icon* art, const char* name, const std::string& sub,
                       const std::vector<Entry>& list) {
        any = true;
        sectionHead(g, art, group, y, name, sub, !list.empty(), alpha);
        rowRange(group, list.size(), y + 70);
        float x = kLeft - rowScroll_[group];
        for (const Entry& e : list) {
            if (x > -kCardW && x < width) entryCard(g, e, x, y + 70, group == 0, alpha);
            x += kPitch;
        }
        y += kSection;
    };
    auto count = [](size_t n, const char* one, const char* many) {
        return std::to_string(n) + " " + (n == 1 ? one : many);
    };

    const std::vector<Entry> favs = entries(0);
    if (!favs.empty()) section(0, nullptr, "Favorites", count(favs.size(), "favorite", "favorites"), favs);

    // Your creations, newest first.
    const std::vector<Entry> mine = entries(1);
    if (!mine.empty() || !searching) {
        const size_t n = m.creations.size();
        const std::string sub = selecting_ ? std::to_string(picked_.size()) + " of " + std::to_string(n) + " selected"
                                : n == 0   ? "Nothing here yet"
                                : n == 1   ? "1 awesome creation"
                                           : std::to_string(n) + " awesome creations";
        if (mine.empty()) {  // the header and a dashed invitation
            any = true;
            sectionHead(g, &icons::WAND(), 1, y, "Custom", sub, false, alpha);
            rowRange(1, 0, y + 70);
            const float top = y + 70;
            std::vector<Pt> ring = roundRect(kLeft + 1.5f, top + 1.5f, kCardW - 3, kCardH - 3, 13);
            ring.push_back(ring.front());
            float run = 0;
            for (size_t i = 0; i + 1 < ring.size(); ++i) {  // a dashed edge
                const Pt a = ring[i], b = ring[i + 1];
                const float len = std::hypot(b.x - a.x, b.y - a.y);
                for (float d = 0; d < len;) {
                    const float phase = std::fmod(run + d, 16.f);
                    const float step = std::min(len - d, phase < 9 ? 9 - phase : 16 - phase);
                    if (phase < 9 && step > 0.01f)
                        stroke(g, {{a.x + (b.x - a.x) * d / len, a.y + (b.y - a.y) * d / len},
                                   {a.x + (b.x - a.x) * (d + step) / len, a.y + (b.y - a.y) * (d + step) / len}},
                               3, fade(PURPLE, alpha));
                    d += std::max(step, 0.01f);
                }
                run += len;
            }
            centered(g, kLeft + kCardW / 2, top + kCardH / 2, "+ Make your first one", 16, 700, fade(CYAN, alpha));
            hit(kLeft, top, kCardW, kCardH, hid(FIRST));
            lift(g, hid(FIRST), kLeft, top, kCardW, kCardH, 14, alpha);
            y += kSection;
        } else {
            section(1, &icons::WAND(), "Custom", sub, mine);
            if (n)
                button(g, hid(SELECT), width - kRight - 40 - 10 - 116, y - kSection + 9, 116, 40,
                       selecting_ ? "Cancel" : "Select", 15, BOX, WHITE, alpha);
        }
    }

    // The built-ins.
    for (int group = 2; group < 4; ++group) {
        const std::vector<Entry> list = entries(group);
        if (list.empty()) continue;
        section(group, group == 3 ? &icons::COMET() : &icons::TRIO(), group == 3 ? "Styles" : "Colors",
                count(list.size(), group == 3 ? "style" : "color", group == 3 ? "styles" : "colors"), list);
    }
    if (!any)
        text(g, kLeft, 120, fit(g, "No matches for \"" + query_ + "\"", 21, 400, 800), 21, 400, fade(FAINT, alpha));

    g.restore();
    oy_ = 0;
    cx0_ = cy0_ = -1e6f;
    cx1_ = cy1_ = 1e6f;
    scrollMax_ = std::max(0.f, y - kSection + 126 - height + (selecting_ ? 90.f : 20.f));
    scrollGoal_ = std::min(scrollGoal_, scrollMax_);
    if (scrollMax_ > 0) {  // a slim scroll position marker
        const float room = height - 130, len = room * room / (room + scrollMax_);
        const float at = 104 + (room - len) * std::clamp(scroll_ / scrollMax_, 0.f, 1.f);
        rect(g, width - 12, at, 4, len, 2, fade(EDGE, alpha));
    }
    if (selecting_) packBar(g, alpha);
}

// ---------- view all ----------

inline void Ui::listingPage(Gfx& g, float alpha) {
    Model& m = host_.model();
    const float wide = dx();
    static const char* names[4] = {"Favorites", "Custom", "Colors", "Styles"};
    const std::vector<Entry> list = entries(listing_);

    // The top row: back, the name, and Select for creations.
    circleButton(g, hid(BACKBTN), kLeft, kBarY, alpha);
    stroke(g, {{kLeft + 31, kBarY + 17}, {kLeft + 22, kBarY + 27}, {kLeft + 31, kBarY + 37}}, 4.2f, fade(DIM, alpha));
    text(g, 468, kBarY + kBarH / 2, names[listing_], 20, 800, fade(WHITE, alpha));
    if (listing_ == 1 && !m.creations.empty())
        button(g, hid(SELECT), 785 + wide, kBarY + 7, 116, 40, selecting_ ? "Cancel" : "Select", 15, BOX, WHITE, alpha);

    listY_ += (listGoal_ - listY_) * (animations ? std::min(1.f, dt_ * 16) : 1.f);
    if (std::fabs(listY_ - listGoal_) < 0.3f) listY_ = listGoal_;
    const int cols = std::max(1, (int)((width - kLeft - kRight + (kPitch - kCardW)) / kPitch));
    const int rows = ((int)list.size() + cols - 1) / cols;

    g.save();
    g.clip(372, 92, width - 372, height - 92, 0);
    cx0_ = 372;
    cy0_ = 92;
    cx1_ = width;
    cy1_ = height;
    g.translate(0, -listY_);
    oy_ = -listY_;
    for (size_t i = 0; i < list.size(); ++i) {
        const float x = kLeft + (float)(i % cols) * kPitch, y = 107 + (float)(i / cols) * 132;
        if (y - listY_ > height || y - listY_ < 92 - 130) continue;
        entryCard(g, list[i], x, y, listing_ == 0, alpha);
    }
    g.restore();
    oy_ = 0;
    cx0_ = cy0_ = -1e6f;
    cx1_ = cy1_ = 1e6f;
    if (list.empty())
        centered(g, (kLeft + width - kRight) / 2, 300, listing_ == 0 ? "No favorites yet" : "Nothing here", 21, 400,
                 fade(FAINT, alpha));
    listMax_ = std::max(0.f, 107 + rows * 132 - height + (selecting_ ? 100.f : 20.f));
    listGoal_ = std::min(listGoal_, listMax_);
    if (listMax_ > 0) {
        const float room = height - 130, len = room * room / (room + listMax_);
        rect(g, width - 12, 104 + (room - len) * std::clamp(listY_ / listMax_, 0.f, 1.f), 4, len, 2, fade(EDGE, alpha));
    }
    if (selecting_) packBar(g, alpha);
}

// ---------- the Workshop banner ----------

inline void Ui::grid(Gfx& g, float x, float y, float w, float h, float cell, float alpha) {
    const Color c{255, 255, 255, alpha};
    for (float at = x + (float)std::fmod(t_ * 30, cell); at < x + w; at += cell) rect(g, at, y, 1.2f, h, 0, c);
    for (float at = y + cell / 2; at < y + h; at += cell) rect(g, x, at, w, 1.2f, 0, c);
}

inline float Ui::random01() {
    rnd_ ^= rnd_ << 13;
    rnd_ ^= rnd_ >> 17;
    rnd_ ^= rnd_ << 5;
    return (rnd_ & 0xFFFFFF) / 16777216.f;
}

// A right-angled route from the right edge to the left edge.
inline Pipe Ui::makeRoute(float w, float h, float k, float step) {
    Pipe p;
    const float edge = 9 * k;
    float px = w + 30 + 60 * random01();
    float py = edge + (h - 2 * edge) * (0.1f + 0.8f * random01());
    p.p.push_back({px, py});
    const float legs[4] = {2, 2, 3, 4}, turns[6] = {-2, -1, -1, 1, 1, 2};
    while (px > -step && p.p.size() < 60) {
        px -= step * legs[(int)(random01() * 4) & 3];
        p.p.push_back({px, py});
        float ny = py + step * turns[std::min(5, (int)(random01() * 6))];
        if (ny < edge || ny > h - edge) ny = 2 * py - ny;
        py = std::clamp(ny, edge, std::max(edge, h - edge));
        p.p.push_back({px, py});
    }
    p.p.push_back({px - step * 2, py});
    p.length = 0;
    for (size_t j = 1; j < p.p.size(); ++j) p.length += std::hypot(p.p[j].x - p.p[j - 1].x, p.p[j].y - p.p[j - 1].y);
    p.w = w;
    p.h = h;
    return p;
}

inline Pt Ui::routePoint(const Pipe& p, float d) {
    float run = 0;
    for (size_t j = 1; j < p.p.size(); ++j) {
        const Pt a = p.p[j - 1], b = p.p[j];
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        if (run + len >= d || j + 1 == p.p.size()) {
            const float f = len > 0 ? std::clamp((d - run) / len, 0.f, 1.f) : 0.f;
            return {a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f};
        }
        run += len;
    }
    return p.p.back();
}

// One cursor at a time crosses the panel, one of the ones installed here, drawn
// the way it really looks: its trail, its particles and its own picture.
inline void Ui::roam(Gfx& g, Roamer& r, float x, float y, float w, float h, float k, float step, float alpha) {
    Model& m = host_.model();
    const double pause = 0.3;
    if (!r.ready || r.route.w != w || r.route.h != h ||
        t_ >= r.start + r.duration + r.look.lifetime() + pause) {
        const int count = 8 + (int)m.creations.size();
        int pick = std::min(count - 1, (int)(random01() * count));
        if (pick == r.pick && count > 1) pick = (pick + 1 + (int)(random01() * (count - 1))) % count;
        r.pick = pick;
        r.look = pick < 8 ? builtinLook(pick) : creationLook(m.creations[pick - 8]);
        r.route = makeRoute(w, h, k, step);
        r.duration = r.route.length / (230 + 40 * random01());
        r.start = t_;
        r.sparks.clear();
        r.last[0] = r.last[1] = -1;
        r.ready = true;
    }
    auto path = [&r](double pt) {
        const float u = (float)std::clamp((pt - r.start) / r.duration, 0.0, 1.0);
        return routePoint(r.route, u * r.route.length);
    };
    const bool flying = t_ >= r.start && t_ <= r.start + r.duration;
    const Pt at = path(t_);
    const float px = at.x * ps_, py = at.y * ps_;
    const float moved = flying && r.last[0] >= 0 ? std::hypot(px - r.last[0], py - r.last[1]) : 0;
    r.last[0] = px;
    r.last[1] = py;
    r.sparks.step(dt_, px, py, moved, flying, r.look, ps_ * 0.65f * k);
    preview(g, x, y, w, h, r.look, path, t_, r.look.lifetime(), alpha, &r.sparks, k);
    if (flying) head(g, x + at.x, y + at.y, r.look, m.dot, k, alpha);
}

// Hovering drops the title away and lets the three editors fall into place,
// growing as they come.
inline void Ui::banner(Gfx& g, float x, float y, float w, float alpha) {
    const float h = 158.5f;
    bool want = over(hid(BANNER));
    for (int i = 0; i < 3; ++i) want = want || over(hid(WSCARD, i));
    const float u = tw(dWorkshop_, want ? 1.f : 0.f, .4, EASE_BACK);
    rect(g, x, y, w, h, 14, fade(PURPLE, alpha));
    hit(x, y, w, h, hid(BANNER));

    const float cx = x + w / 2, cy = y + h / 2;
    g.save();
    g.clip(x, y, w, h, 14);
    if (u < 0.995f && alpha > 0.5f) {
        g.save();
        g.translate(0, u * h * 1.01f);
        roam(g, bannerRoam_, x, y, w, h, 1.35f, 30, alpha);
        grid(g, x, y, w, h, 30, .14f);
        g.translate(cx, cy);
        g.scale(1 - 0.32f * u);
        g.translate(-cx, -cy);
        const float icon_ = 50, words = std::max(g.textWidth("Cursor Workshop", 23, 800),
                                               g.textWidth("What will you create today?", 15.5f, 400));
        const float left = cx - (icon_ + 10 + words) / 2;
        auto title = [&](float ox, float oy, Color ink) {
            icon(g, icons::PALETTE(), left + ox, cy - icon_ / 2 + oy, icon_, ink);
            text(g, left + icon_ + 10 + ox, cy - 8.2f + oy, "Cursor Workshop", 23, 800, ink);
            text(g, left + icon_ + 10 + ox, cy + 8.4f + oy, "What will you create today?", 15.5f, 400, ink);
        };
        for (float spread : {5.f, 2.5f})  // a soft shadow under the words
            for (int i = 0; i < 6; ++i)
                title(spread * std::cos(i * 1.0472f), 2 + spread * std::sin(i * 1.0472f),
                      {30, 24, 70, .07f * alpha});
        title(0, 0, fade(WHITE, alpha));
        g.restore();
    }
    if (u > 0.005f) {
        g.save();
        g.translate(0, -(1 - u) * h * 1.01f);
        g.translate(cx, cy);
        g.scale(0.82f + 0.18f * u);
        g.translate(-cx, -cy);
        const float k = w / 597;
        const struct { float x, w; const icons::Icon& art; const char* name; } cards[3] = {
            {5, 187, icons::TRIO(), "Color"}, {197, 203, icons::COMET(), "Full Custom"},
            {405, 187, icons::DOTTRAIL(), "Style"}};
        for (int i = 0; i < 3; ++i) {
            const float bx = x + cards[i].x * k, bw = cards[i].w * k;
            rect(g, bx, y + 5, bw, h - 10, 10, fade(LILAC, alpha));
            icon(g, cards[i].art, bx + bw / 2 - 20, y + 46, 40, fade(WHITE, alpha));
            centered(g, bx + bw / 2, y + 113, cards[i].name, 17, 700, fade(WHITE, alpha));
            if (u > 0.6f) hit(bx, y + 5, bw, h - 10, hid(WSCARD, i));
            lift(g, hid(WSCARD, i), bx, y + 5, bw, h - 10, 10, alpha);
        }
        g.restore();
    }
    g.restore();
}

// ---------- details ----------

inline void Ui::detailsPage(Gfx& g, float alpha) {
    Model& m = host_.model();
    const wk::Creation* mine = m.find(detailId_);
    if (!detailId_.empty() && !mine) {  // it was just deleted: nothing to show
        if (view_ == DETAILS) view_ = HOME;
        return;
    }
    const std::string name = mine ? title(*mine) : kItems[item_].name;
    circleButton(g, hid(BACKBTN), kLeft, kBarY, alpha);
    stroke(g, {{kLeft + 31, kBarY + 17}, {kLeft + 22, kBarY + 27}, {kLeft + 31, kBarY + 37}}, 4.2f, fade(DIM, alpha));
    text(g, 465.7f, kBarY + kBarH / 2 - 3.5f, fit(g, name, 20, 800, 440), 20, 800, fade(WHITE, alpha));

    // The big preview grows with the window, and the text below moves down.
    const float pw = 840 + dx(), ph = 184 + dy(), down = dy(), side = dx();
    rect(g, 402, 107, pw, ph, 14, fade(BOX, alpha));
    fx::Look look = mine ? creationLook(*mine) : builtinLook(item_);
    look.base.size = m.s.size;
    const double life = look.lifetime();
    g.save();
    g.clip(402, 107, pw, ph, 14);
    if (over(hid(BIG)) && !trail_.empty()) {
        std::vector<trail::Point> pts;
        for (const Move& v : trail_)
            if (t_ - v.t < life) pts.push_back({(v.x - 402) * ps_, (v.y - 107) * ps_, v.t});
        const float px = (trail_.back().x - 402) * ps_, py = (trail_.back().y - 107) * ps_;
        boxSparks_.step(dt_, px, py, std::hypot(px - boxLast_[0], py - boxLast_[1]), true, look, ps_ * 0.65f);
        boxLast_[0] = px;
        boxLast_[1] = py;
        previewTrail(g, 402, 107, pw, ph, look, pts, t_, alpha, &boxSparks_);
        head(g, trail_.back().x, trail_.back().y, look, m.dot, 1, alpha);
    } else {
        trail_.clear();
        auto eight = [pw, ph](double pt) {
            return Pt{pw / 2 + pw * 0.381f * (float)std::sin(pt * 2.4),
                      ph / 2 + ph * 0.315f * (float)std::sin(pt * 4.8)};
        };
        const Pt at = eight(t_);
        const float px = at.x * ps_, py = at.y * ps_;
        boxSparks_.step(dt_, px, py, std::hypot(px - boxLast_[0], py - boxLast_[1]), true, look, ps_ * 0.65f);
        boxLast_[0] = px;
        boxLast_[1] = py;
        preview(g, 402, 107, pw, ph, look, eight, t_, life, alpha, &boxSparks_);
        head(g, 402 + at.x, 107 + at.y, look, m.dot, 1, alpha);
    }
    g.restore();
    hit(402, 107, pw, ph, hid(BIG));

    const float room = (mine ? 325.f : 600.f) + side;
    float size = 35.5f;
    while (size > 22 && g.textWidth(name.c_str(), size, 800) > room) size -= 1;
    text(g, 402, 331 + down, fit(g, name, size, 800, room), size, 800, fade(WHITE, alpha));
    const std::string by = !mine ? "Built-in"
                           : wk::trimmed(mine->author).empty() ? "Unsigned" : "by " + mine->author;
    text(g, 402, 366 + down, by, 16.5f, 400, fade(WHITE, alpha));
    useButton(g, mine ? selected(*mine) : selected(item_), alpha);
    if (mine) {
        button(g, hid(EDIT), 880 + side, 314 + down, 129, 62, "Edit", 19, BOX, WHITE, alpha);
        button(g, hid(EXPORTONE), 741 + side, 314 + down, 129, 62, "Export", 19, BOX, WHITE, alpha);
    }

    text(g, 402, 422 + down, "Description", 22.5f, 800, fade(WHITE, alpha));
    const std::string about = !mine ? kItems[item_].desc
                              : wk::trimmed(mine->description).empty() ? "No description yet." : mine->description;
    std::vector<std::string> lines = wrap(g, about, 17, 400, 836 + side);
    if (lines.size() > 5) {
        lines.resize(5);
        lines.back() += "...";
    }
    for (size_t i = 0; i < lines.size(); ++i)
        text(g, 402, 453 + down + i * 25, lines[i], 17, 400, fade(WHITE, alpha));
    if (mine) {
        button(g, hid(DELETEONE), 402, 612 + down, 160, 48, "Delete", 16, BG, RED, alpha);
        outline(g, 402, 612 + down, 160, 48, 24, 3, fade(EDGE, alpha));
    }
}

inline void Ui::useButton(Gfx& g, bool used, float alpha) {
    const float x = 1019 + dx(), y = 314 + dy(), w = 223, h = 62;
    rect(g, x, y, w, h, h / 2, fade(BOX, alpha));

    double since = used && animations ? t_ - played_ : 100;
    if (since < 0 || since > 90) since = 100;
    if (!used) {
        centered(g, x + w / 2, y + 31, "Use", 26, 800, fade(WHITE, alpha));
    } else {
        if (since < 0.12)
            centered(g, x + w / 2, y + 31, "Use", 26, 800, fade(WHITE, alpha * (1 - (float)since / 0.12f)));
        g.save();
        g.clip(x, y, w, h, h / 2);
        auto wave = [&](double dur, float lead, Color c) {
            float u = (float)std::clamp(since / dur, 0.0, 1.0);
            u = u * u * (3 - 2 * u);
            const float front = x - 40 + (w + 60) * u + lead;
            std::vector<Pt> p{{x - 40, y}};
            for (int i = 0; i <= 24; ++i) {
                const float yy = y + h * i / 24.f;
                p.push_back({front + 9 * std::sin((yy - y) / 62.f * 6.2832f + (float)since * 12), yy});
            }
            p.push_back({x - 40, y + h});
            g.fillPoly(p.data(), (int)p.size(), fade(c, alpha));
        };
        if (since >= 0.5) {
            rect(g, x, y, w, h, h / 2, fade(CYAN, alpha));
        } else {
            wave(0.45, 18, {92, 196, 238});
            wave(0.5, 0, CYAN);
        }
        g.restore();

        const float pop = (float)std::clamp((since - 0.45) / 0.3, 0.0, 1.0);
        if (pop > 0) {
            const float v = pop - 1;
            const float sc = 0.6f + 0.4f * (1 + 2.7f * v * v * v + 1.7f * v * v);
            const float word = (float)std::clamp((since - 0.62) / 0.2, 0.0, 1.0);
            const float tickX = x + 62;
            g.save();
            g.translate(x + w / 2, y + h / 2);
            g.scale(sc);
            g.translate(-x - w / 2, -y - h / 2);
            const float drawn = (float)std::clamp((since - 0.48) / 0.22, 0.0, 1.0);
            const Pt a{tickX + 4, y + 32}, b{tickX + 11, y + 39}, c{tickX + 24, y + 24};
            const float first = std::min(1.f, drawn / 0.35f), second = std::max(0.f, (drawn - 0.35f) / 0.65f);
            std::vector<Pt> tick{a, {a.x + (b.x - a.x) * first, a.y + (b.y - a.y) * first}};
            if (second > 0) tick.push_back({b.x + (c.x - b.x) * second, b.y + (c.y - b.y) * second});
            if (drawn > 0) stroke(g, tick, 5, fade(DARK, alpha));
            text(g, tickX + 38 - 12 * (1 - word), y + 31, "In use", 26, 800, fade(DARK, alpha * word));
            g.restore();
        }
    }
    hit(x, y, w, h, hid(USE));
    if (!used) lift(g, hid(USE), x, y, w, h, h / 2, alpha);
}

// ---------- pinned things ----------

// A round button with the usual edge.
inline void Ui::circleButton(Gfx& g, int id, float x, float y, float alpha) {
    rect(g, x, y, kBarH, kBarH, kBarH / 2, fade(BOX, alpha));
    outline(g, x, y, kBarH, kBarH, kBarH / 2, 2.3f, fade(EDGE, alpha));
    hit(x, y, kBarH, kBarH, id);
    lift(g, id, x, y, kBarH, kBarH, kBarH / 2, alpha);
}

// The search bar. On the details and view-all pages it folds up into a round
// button (collapse = 1).
inline void Ui::topBar(Gfx& g, float collapse, bool active) {
    const float full = 577.7f + dx(), right = 979.1f + dx();
    const float w = full + (kBarH - full) * collapse, x = right - w, y = kBarY;
    rect(g, x, y, w, kBarH, kBarH / 2, BOX);
    outline(g, x, y, w, kBarH, kBarH / 2, 2.3f, EDGE);
    const float mx = x + 26.5f - 2.2f * collapse, my = y + 23.6f;
    std::vector<Pt> ring;
    for (int i = 0; i < 28; ++i) ring.push_back({mx + 10.4f * std::cos(i * 0.2244f), my + 10.4f * std::sin(i * 0.2244f)});
    g.line(ring.data(), 28, 3.0f, PURPLE, true);
    stroke(g, {{mx + 7.6f, my + 7.6f}, {mx + 15.2f, my + 15.2f}}, 3.2f, PURPLE);
    const float words = std::clamp(1 - collapse * 2.5f, 0.f, 1.f);
    if (words > 0) {
        g.save();
        g.clip(x + 48, y, w - 64, kBarH, 0);
        if (query_.empty() && focus_ != F_SEARCH)
            text(g, x + 55.7f, y + kBarH / 2 - 0.9f, "Search...", 20.5f, 400, fade(PURPLE, words));
        else text(g, x + 55.7f, y + kBarH / 2 - 0.9f, query_, 20.5f, 400, fade(WHITE, words));
        if (focus_ == F_SEARCH && std::fmod(t_, 1.0) < 0.55)
            rect(g, x + 58 + (query_.empty() ? 0 : g.textWidth(query_.c_str(), 20.5f, 400)), y + 14, 2, 26, 1,
                 fade(CYAN, words));
        g.restore();
    }
    if (active) {
        hit(x, y, w, kBarH, hid(SEARCH));
        if (focus_ != F_SEARCH) lift(g, hid(SEARCH), x, y, w, kBarH, kBarH / 2);
    }
}

inline void Ui::gearIcon(Gfx& g, float cx, float cy, float turn, Color fill, Color hole) {
    std::vector<Pt> p;
    for (int i = 0; i < 8; ++i) {
        const float da[4] = {-0.27f, -0.17f, 0.17f, 0.27f}, r[4] = {11.2f, 16.2f, 16.2f, 11.2f};
        for (int k = 0; k < 4; ++k) {
            const float a = i * 0.7854f + da[k] + turn;
            p.push_back({cx + r[k] * std::cos(a), cy + r[k] * std::sin(a)});
        }
    }
    g.fillPoly(p.data(), (int)p.size(), fill);
    circle(g, cx, cy, 4.8f, hole);
}

inline void Ui::settingsPanel(Gfx& g, Model& m) {
    const float u = tw(dPanel_, settings_ ? 1.f : 0.f, .22, EASE_BACK);
    const float c = std::clamp(u, 0.f, 1.f);
    const float gx = 1019, base = 992;  // the gear's middle and left edge
    const float x = base - 216 * u, y = kBarY, w = kBarH + 216 * u, h = kBarH + 101 * u;
    const float r = 27 - 2 * c;
    rect(g, x, y, w, h, r, BOX);
    outline(g, x, y, w, h, r, 2.3f, EDGE);
    gearIcon(g, x + 28.6f + 5 * c, y + 25.5f + 5 * c, 1.5708f * c, PURPLE, BOX);
    if (settings_) {
        hit(x, y, w, h, hid(PANEL));
        hit(x + 6, y + 6, 48, 48, hid(GEAR));
    } else {
        hit(base, y, kBarH, kBarH, hid(GEAR));
        lift(g, hid(GEAR), base, y, kBarH, kBarH, kBarH / 2);
    }
    const float a = std::clamp((c - 0.35f) / 0.65f, 0.f, 1.f);
    if (a <= 0) return;
    g.save();
    g.clip(x, y, w, h, r);
    text(g, gx - 169, 62, "Settings", 20, 400, fade(DIM, a));
    const float xc = gx - 7.5f, yc = 61;
    stroke(g, {{xc - 9, yc - 9}, {xc + 9, yc + 9}}, 4.2f, fade(WHITE, a));
    stroke(g, {{xc + 9, yc - 9}, {xc - 9, yc + 9}}, 4.2f, fade(WHITE, a));
    text(g, gx - 219, 115, "Start at login", 13, 400, fade(WHITE, a));
    toggle(g, dStart_, gx - 45, 102, m.startup, DARK, a);
    text(g, gx - 219, 151, "Close to tray", 13, 400, fade(WHITE, a));
    toggle(g, dTray_, gx - 45, 138, m.toTray, DARK, a);
    g.restore();
    if (settings_) {
        hit(gx - 20, 39, 44, 44, hid(SET_CLOSE));
        hit(gx - 221, 98, 244, 34, hid(STARTUP));
        hit(gx - 221, 134, 244, 34, hid(TOTRAY));
        lift(g, hid(SET_CLOSE), gx - 17, 42, 38, 38, 10);
    }
}

// The three window buttons. Each grows a little under the mouse.
inline void Ui::windowButtons(Gfx& g) {
    auto grow = [&](int id, float cx, float cy, auto body) {
        const float z = 1 + 0.2f * tw(dZoom_[id], over(id) ? 1.f : 0.f, .16, EASE_BACK);
        g.save();
        g.translate(cx, cy);
        g.scale(z);
        g.translate(-cx, -cy);
        body();
        g.restore();
    };
    grow(hid(MIN), 1092.1f, 72.7f, [&] { rect(g, 1068.9f, 69.6f, 46.4f, 6.2f, 3.1f, EDGE); });
    hit(1062, 50, 60, 44, hid(MIN));

    if (maximized) {  // two stacked squares: back to a window
        grow(hid(MAXBTN), 1157.5f, 57.6f, [&] {
            rect(g, 1150, 37.9f, 31, 31, 6, PURPLE);
            rect(g, 1137, 44.9f, 36, 36, 9, BG);
            rect(g, 1140, 47.9f, 31, 31, 6, PURPLE);
        });
    } else {
        grow(hid(MAXBTN), 1159.3f, 56.8f, [&] { rect(g, 1140.3f, 37.1f, 38, 39.4f, 8, PURPLE); });
    }
    hit(1136, 35, 44, 45, hid(MAXBTN));

    grow(hid(CLOSE), 1224.7f, 56.1f, [&] {
        stroke(g, {{1208.7f, 40.1f}, {1240.7f, 72.1f}}, 9.6f, CYAN);
        stroke(g, {{1240.7f, 40.1f}, {1208.7f, 72.1f}}, 9.6f, CYAN);
    });
    hit(1200, 33, 46, 50, hid(CLOSE));
}

// ---------- loading ----------

inline void Ui::loadingScreen(Gfx& g) {
    const float area = 512, left = width - area;
    g.save();
    g.clip(left, 0, area, height, maximized ? 0 : kRadius);
    roam(g, loadRoam_, left, 0, area, height, 1.8f, 48, 1);
    grid(g, left, 0, area, height, 40, .17f);
    g.gradient(left, 0, area * 0.6f, height, BG, fade(BG, 0));  // fades out to the left
    g.restore();

    const float down = dy() / 2;
    text(g, 174, 340 + down, "Initializing", 32, 800, WHITE);
    static const char* lines[] = {"Powering up the particles", "Untangling the trails", "Polishing the sparkles",
                                  "Herding the pixels", "meow meow meow"};
    const double since = std::max(0.0, t_ - loadStart_);
    const int step = (int)(since / kSubtitleTime);
    const char* line = lines[((loads_ - 1) * 2 + step) % 5];
    const float into = (float)(since - step * kSubtitleTime);
    float in = 1, lift_ = 0;
    if (animations && into < 0.22f) {
        in = into / 0.22f;
        lift_ = 10 * (1 - in);
    } else if (animations && into > kSubtitleTime - 0.2) {
        in = std::max(0.f, (float)(kSubtitleTime - into) / 0.2f);
        lift_ = -10 * (1 - in);
    }
    const float y = 369 + down + lift_, wide = g.textWidth(line, 19.5f, 400);
    text(g, 174, y, line, 19.5f, 400, fade(FAINT, in));
    if (animations) {  // the shimmer: a bright band sweeping across the words
        const float sweep = 174 - 50 + (wide + 100) * into / (float)kSubtitleTime;
        for (int band = 0; band < 3; ++band) {
            const float half = 30.f - 9 * band;
            g.save();
            g.clip(sweep - half, y - 18, half * 2, 36, 0);
            text(g, 174, y, line, 19.5f, 400, fade(WHITE, in * 0.45f));
            g.restore();
        }
    }
    button(g, hid(CANCELLOAD), 173.5f, 452.8f + down, 196.5f, 51.1f, "Cancel", 17, PURPLE);
}

// ---------- dialogs ----------

inline void Ui::dialogBox(Gfx& g) {
    rect(g, 0, 0, width, height, maximized ? 0 : kRadius, {8, 6, 14, .74f});
    hit(0, 0, width, height, hid(DIALOGSCRIM));
    const float x = width / 2 - 250, y = height / 2 - 145;
    rect(g, x, y, 500, 290, 30, BOX);
    outline(g, x, y, 500, 290, 30, 3, EDGE);
    centered(g, x + 250, y + 55, fit(g, say_[0], 26, 800, 460), 26, 800, WHITE);
    for (int i = 0; i < 2; ++i)
        centered(g, x + 250, y + 105 + 28 * i, fit(g, say_[1 + i], 16, 400, 460), 16, 400, WHITE);

    auto place = [&](int i, float bx, const char* label, Color fill, Color ink) {
        button(g, hid(DIALOGBTN, i), bx, y + 210, 200, 52, label, 17, fill, ink);
    };
    const float l = x + 40, r = x + 260, mid = x + 150;
    switch (dialog_) {
    case D_EXPORT: place(0, l, "Cancel", BG, WHITE); place(1, r, "Export", PURPLE, WHITE); break;
    case D_BLOCKED: place(0, l, "Not now", BG, WHITE); place(1, r, "Show me", PURPLE, WHITE); break;
    case D_DISCARD: place(0, l, "Keep editing", PURPLE, WHITE); place(1, r, "Throw away", BG, WHITE); break;
    case D_DELETE: place(0, l, "Keep it", PURPLE, WHITE); place(1, r, "Delete", BG, RED); break;
    case D_QUIT: place(0, l, "Keep editing", PURPLE, WHITE); place(1, r, "Quit", BG, RED); break;
    default: place(0, mid, "OK", PURPLE, WHITE); break;
    }
}

}  // namespace ui
