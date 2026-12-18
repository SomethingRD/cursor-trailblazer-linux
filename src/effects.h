// What a trail looks like, and how to draw it: ribbons, stamps, images,
// particles and the custom cursor. Portable C++, shared by the desktop overlay
// and the previews in the app.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <vector>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include "creation.h"
#include "trail.h"

namespace fx {

constexpr float kPi = 3.14159265f;

struct Pixels {  // premultiplied BGRA, top row first
    int w = 0, h = 0;
    std::vector<uint32_t> px;
};

inline uint32_t over(uint32_t top, uint32_t under) {  // premultiplied "source over"
    const uint32_t a = 255 - (top >> 24);
    if (!a) return top;
    uint32_t rb = (under & 0x00ff00ff) * a + 0x00800080;
    uint32_t ag = ((under >> 8) & 0x00ff00ff) * a + 0x00800080;
    rb = ((rb + ((rb >> 8) & 0x00ff00ff)) >> 8) & 0x00ff00ff;
    ag = (ag + ((ag >> 8) & 0x00ff00ff)) & 0xff00ff00;
    return top + (rb | ag);
}

// An image ready to be stamped at any size and angle. Smaller copies are made
// up front so that shrinking a big picture doesn't sparkle.
class Sprite {
public:
    std::vector<Pixels> levels;  // full size first, each next one half as big

    static std::shared_ptr<const Sprite> make(Pixels full) {
        auto s = std::make_shared<Sprite>();
        if (full.w <= 0 || full.h <= 0 || full.px.size() != (size_t)full.w * full.h) return nullptr;
        s->levels.push_back(std::move(full));
        while (s->levels.back().w > 8 && s->levels.back().h > 8) {
            const Pixels& a = s->levels.back();
            Pixels b;
            b.w = a.w / 2;
            b.h = a.h / 2;
            b.px.resize((size_t)b.w * b.h);
            for (int y = 0; y < b.h; ++y)
                for (int x = 0; x < b.w; ++x) {
                    const uint32_t* p = a.px.data() + (size_t)(y * 2) * a.w + x * 2;
                    const uint32_t q[4] = {p[0], p[1], p[a.w], p[a.w + 1]};
                    uint32_t rb = 0, ag = 0;
                    for (uint32_t v : q) {
                        rb += v & 0x00ff00ff;
                        ag += (v >> 8) & 0x00ff00ff;
                    }
                    b.px[(size_t)y * b.w + x] =
                        ((rb + 0x00020002) >> 2 & 0x00ff00ff) | (((ag + 0x00020002) >> 2 & 0x00ff00ff) << 8);
                }
            s->levels.push_back(std::move(b));
        }
        return s;
    }

    // Draws centred on (cx, cy), with its longer side `size` pixels, turned
    // clockwise by `deg`. With a tint, only the image's shape is used.
    void draw(trail::Canvas& c, float cx, float cy, float size, float deg, float alpha,
              const float* tint = nullptr) const {
        if (levels.empty()) return;
        const float longer = (float)std::max(levels[0].w, levels[0].h);
        drawBox(c, cx, cy, size * levels[0].w / longer, size * levels[0].h / longer, deg, alpha, tint);
    }

    // The same, squeezed into a box `wx` across and `wy` down before turning.
    void drawBox(trail::Canvas& c, float cx, float cy, float wx, float wy, float deg, float alpha,
                 const float* tint = nullptr) const {
        cx -= c.originX;
        cy -= c.originY;
        if (std::max(wx, wy) < 0.5f || wx <= 0 || wy <= 0 || alpha <= 0.004f || levels.empty()) return;
        const Pixels* src = &levels[0];
        for (const Pixels& l : levels)
            if (l.w >= wx || l.h >= wy) src = &l;
        const float kx = src->w / wx, ky = src->h / wy;  // source pixels per screen pixel
        const float rad = deg * kPi / 180, cs = std::cos(rad), sn = std::sin(rad);
        const float hw = wx / 2, hh = wy / 2;
        const float ex = std::fabs(cs) * hw + std::fabs(sn) * hh + 1,
                    ey = std::fabs(sn) * hw + std::fabs(cs) * hh + 1;
        const int x0 = std::max(0, (int)std::floor(cx - ex)), x1 = std::min(c.w - 1, (int)std::ceil(cx + ex));
        const int y0 = std::max(0, (int)std::floor(cy - ey)), y1 = std::min(c.h - 1, (int)std::ceil(cy + ey));
        const uint32_t a256 = (uint32_t)(std::min(1.f, alpha) * 256 + 0.5f);
        auto at = [&](int x, int y) -> uint32_t {
            return x >= 0 && y >= 0 && x < src->w && y < src->h ? src->px[(size_t)y * src->w + x] : 0;
        };
        auto mix = [](uint32_t a, uint32_t b, uint32_t w) {  // w runs from 0 to 256
            const uint32_t rb = ((a & 0x00ff00ff) * (256 - w) + (b & 0x00ff00ff) * w) >> 8;
            const uint32_t ag = ((a >> 8) & 0x00ff00ff) * (256 - w) + ((b >> 8) & 0x00ff00ff) * w;
            return (rb & 0x00ff00ff) | (ag & 0xff00ff00);
        };
        for (int y = y0; y <= y1; ++y) {
            uint32_t* row = c.px + (size_t)y * c.stride;
            const float dy = y + 0.5f - cy;
            for (int x = x0; x <= x1; ++x) {
                const float dx = x + 0.5f - cx;
                const float u = (cs * dx + sn * dy) * kx + src->w / 2.f - 0.5f;
                const float v = (-sn * dx + cs * dy) * ky + src->h / 2.f - 0.5f;
                if (u <= -1 || v <= -1 || u >= src->w || v >= src->h) continue;
                const int ix = (int)std::floor(u), iy = (int)std::floor(v);
                const uint32_t fx = (uint32_t)((u - ix) * 256), fy = (uint32_t)((v - iy) * 256);
                uint32_t s = mix(mix(at(ix, iy), at(ix + 1, iy), fx), mix(at(ix, iy + 1), at(ix + 1, iy + 1), fx), fy);
                if (tint) {
                    const uint32_t a = s >> 24;
                    s = a << 24 | (uint32_t)(tint[0] * a / 255) << 16 | (uint32_t)(tint[1] * a / 255) << 8 |
                        (uint32_t)(tint[2] * a / 255);
                }
                if (a256 < 256) s = mix(0, s, a256);
                if (s >> 24) row[x] = over(s, row[x]);
            }
        }
    }

    // One pixel of the picture at (u, v) from 0 to 1, with smooth edges, as
    // premultiplied BGRA. Used to bend the picture along a path.
    uint32_t sample(const Pixels& src, float u, float v) const {
        const float fx = u * src.w - 0.5f, fy = v * src.h - 0.5f;
        const int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
        const uint32_t wx = (uint32_t)((fx - ix) * 256), wy = (uint32_t)((fy - iy) * 256);
        auto at = [&](int x, int y) -> uint32_t {
            x = std::clamp(x, 0, src.w - 1);
            y = std::clamp(y, 0, src.h - 1);
            return src.px[(size_t)y * src.w + x];
        };
        auto mix = [](uint32_t a, uint32_t b, uint32_t w) {
            const uint32_t rb = ((a & 0x00ff00ff) * (256 - w) + (b & 0x00ff00ff) * w) >> 8;
            const uint32_t ag = ((a >> 8) & 0x00ff00ff) * (256 - w) + ((b >> 8) & 0x00ff00ff) * w;
            return (rb & 0x00ff00ff) | (ag & 0xff00ff00);
        };
        return mix(mix(at(ix, iy), at(ix + 1, iy), wx), mix(at(ix, iy + 1), at(ix + 1, iy + 1), wx), wy);
    }
};

// ---------- built-in shapes, drawn once as white masks ----------

inline std::shared_ptr<const Sprite> maskFrom(const std::vector<std::pair<float, float>>& outline) {
    Pixels p;
    p.w = p.h = 64;
    p.px.assign(64 * 64, 0);
    const int n = (int)outline.size();
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            int inside = 0;
            for (int s = 0; s < 16; ++s) {  // 4 x 4 samples per pixel
                const float px = x + (s % 4 + 0.5f) / 4, py = y + (s / 4 + 0.5f) / 4;
                bool in = false;
                for (int i = 0, j = n - 1; i < n; j = i++) {
                    const auto& a = outline[i];
                    const auto& b = outline[j];
                    if ((a.second > py) != (b.second > py) &&
                        px < (b.first - a.first) * (py - a.second) / (b.second - a.second) + a.first)
                        in = !in;
                }
                inside += in;
            }
            const uint32_t a = (uint32_t)(inside * 255 / 16);
            p.px[(size_t)y * 64 + x] = a << 24 | a << 16 | a << 8 | a;
        }
    return Sprite::make(std::move(p));
}

inline const Sprite& shapeSprite(int shape) {  // STAR, HEART, or 0 for a sparkle
    static const std::shared_ptr<const Sprite> star = [] {
        std::vector<std::pair<float, float>> o;
        for (int i = 0; i < 10; ++i) {
            const float a = (i * 36 - 90) * kPi / 180, r = i % 2 ? 13.5f : 31.f;
            o.push_back({32 + r * std::cos(a), 34 + r * std::sin(a)});
        }
        return maskFrom(o);
    }();
    static const std::shared_ptr<const Sprite> heart = [] {
        std::vector<std::pair<float, float>> o;
        for (int i = 0; i < 48; ++i) {
            const float t = i * 2 * kPi / 48, s = std::sin(t);
            const float x = 16 * s * s * s;
            const float y = 13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) - std::cos(4 * t);
            o.push_back({32 + x * 1.85f, 29 - y * 1.85f});
        }
        return maskFrom(o);
    }();
    static const std::shared_ptr<const Sprite> sparkle = [] {
        std::vector<std::pair<float, float>> o;
        const float tip[4][2] = {{32, 1}, {63, 32}, {32, 63}, {1, 32}};
        for (int k = 0; k < 4; ++k)
            for (int i = 0; i < 8; ++i) {  // curve pulled towards the middle
                const float u = i / 8.f, v = 1 - u;
                const float* a = tip[k];
                const float* b = tip[(k + 1) % 4];
                o.push_back({v * v * a[0] + 2 * u * v * 32 + u * u * b[0], v * v * a[1] + 2 * u * v * 32 + u * u * b[1]});
            }
        return maskFrom(o);
    }();
    return shape == wk::STAR ? *star : shape == wk::HEART ? *heart : *sparkle;
}

// ---------- the look ----------

inline void hsv(float h, float s, float v, float out[3]) {
    float full[3];
    trail::hueToRgb(std::fmod(h / 60.f, 6.f), full);
    for (int i = 0; i < 3; ++i) out[i] = 255 * v * (1 - s * (1 - (full[i] - 60) / 195));
}

// Everything needed to draw one trail, with its cursor and particles.
struct Look {
    trail::Settings base;  // length and size
    float head[3] = {60, 200, 255}, tail[3] = {60, 200, 255};
    bool rainbow = false;
    float glow = 1;
    int shape = wk::RIBBON;
    float spacing = 1, taper = 1, fade = 1;
    int trailMode = wk::DOTTED;  // for a trail picture: stamped, tiled or stretched

    std::shared_ptr<const Sprite> trailImage, cursorImage, particleImage, trayIcon;
    float trailScale = 1, trailSpin = 0;
    bool trailSpinning = false;
    float cursorScale = 1, cursorSpin = 0;
    bool cursorSpinning = false;

    bool particles = false;
    float amount = 1, pSpeed = 1, gravity = 1, life = 1.5f, spread = 1, pSpin = 0;
    bool pSpinning = false;

    bool bursts = false, ripple = false;  // little explosions where you click
    float burstAmount = 1, burstLeft = 1, burstRight = 1, burstStrength = 1;

    double lifetime() const { return trail::kLifetimes[base.length]; }
    float radius() const { return trail::kRadii[base.size]; }
    float angleAt(double t, float spin, bool spinning) const {
        return spinning ? (float)std::fmod(t * spin, 360.0) : spin;
    }
    // How far from the path anything can be drawn, in unscaled pixels.
    float reach() const {
        float m = trailImage ? 2.2f : shape >= wk::STAR ? 1.5f : 1.f;
        if (trailImage && trailMode == wk::TILED) m = std::max(m, tileAspect());
        return radius() * std::max(1.f, trailScale * m);
    }
    // How long a tile is compared with how wide, kept within sane limits.
    float tileAspect() const {
        if (!trailImage || trailImage->levels.empty()) return 1.f;
        const Pixels& p = trailImage->levels[0];
        return std::clamp((float)p.w / std::max(1, p.h), 0.2f, 8.f);
    }
};

// Turns the chosen built-ins and creations into a Look. Pictures are decoded
// once and kept.
class Library {
public:
    std::function<bool(const std::vector<uint8_t>&, Pixels&)> decode;

    std::shared_ptr<const Sprite> sprite(const wk::Picture& p) {
        if (p.empty() || !decode) return nullptr;
        if (!p.key) {  // FNV-1a over the file
            uint64_t h = 1469598103934665603ull;
            for (uint8_t b : p.bytes) h = (h ^ b) * 1099511628211ull;
            p.key = (h ^ ((uint64_t)p.bytes.size() << 40)) | 1;
        }
        const uint64_t key = p.key;
        auto found = cache_.find(key);
        if (found != cache_.end()) return found->second;
        std::shared_ptr<const Sprite> s;
        Pixels px;
        if (decode(p.bytes, px) && px.w <= wk::kMaxImageSide && px.h <= wk::kMaxImageSide) s = Sprite::make(std::move(px));
        if (s) {  // start over past about 250 MB; pictures in use stay alive
            if (cached_ > 48u * 1024 * 1024) { cache_.clear(); cached_ = 0; }
            cached_ += s->levels[0].px.size() * 4 / 3;
        }
        cache_[key] = s;
        return s;
    }

    // A null creation means the built-in choice in `base`.
    Look look(const trail::Settings& base, const wk::Creation* color, const wk::Creation* style,
              const wk::Creation* full) {
        Look l;
        l.base = base;
        if (full) color = style = full;  // a full creation carries its own colour and shape
        if (color) {
            const wk::Creation& c = *color;
            l.rainbow = c.rainbow != 0;
            hsv((float)c.hue, c.sat / 100.f, c.bri / 100.f, l.head);
            if (c.twoTone) hsv((float)c.tailHue, c.sat / 100.f, c.bri / 100.f, l.tail);
            else std::copy(l.head, l.head + 3, l.tail);
            l.glow = c.colorGlow / 100.f;
        } else if (base.color == trail::kRainbow) {
            l.rainbow = true;
            std::copy(trail::kColors[1], trail::kColors[1] + 3, l.head);
            std::copy(l.head, l.head + 3, l.tail);
        } else {
            std::copy(trail::kColors[base.color], trail::kColors[base.color] + 3, l.head);
            std::copy(l.head, l.head + 3, l.tail);
        }
        if (style) {
            const wk::Creation& c = *style;
            l.shape = c.shape;
            l.trailMode = c.trailMode;
            l.trailScale = c.thickness / 100.f;
            if (c.kind != wk::FULL) l.trailImage = sprite(c.trailImage);
            l.spacing = c.spacing / 100.f;
            l.taper = c.taper / 100.f;
            l.fade = c.fade / 100.f;
            l.glow *= c.styleGlow / 100.f;
        } else {
            l.shape = base.style == 0 ? wk::RIBBON : wk::DOTS;
        }
        if (full) {
            const wk::Creation& c = *full;
            l.cursorImage = sprite(c.cursorImage);
            l.trailImage = c.trailColors ? nullptr : sprite(c.trailImage);
            if (c.trailColors) l.shape = wk::RIBBON;
            l.particleImage = sprite(c.particleImage);
            l.trayIcon = sprite(c.trayIcon);
            l.cursorScale = c.cursorSize / 100.f;
            l.cursorSpin = (float)c.cursorSpin;
            l.cursorSpinning = c.cursorSpeed != 0;
            l.trailScale *= c.trailSize / 100.f;
            l.trailSpin = (float)c.trailSpin;
            l.trailSpinning = c.trailSpeed != 0;
            l.particles = c.particles != 0;
            l.amount = c.amount / 100.f;
            l.pSpeed = c.pSpeed / 100.f;
            l.gravity = c.gravity / 100.f;
            l.life = c.lifetime / 1000.f;
            l.spread = c.spread / 100.f;
            l.pSpin = (float)c.pSpin;
            l.pSpinning = c.pSpinSpeed != 0;
            l.bursts = c.bursts != 0;
            l.ripple = c.ripple != 0;
            l.burstAmount = c.burstAmount / 100.f;
            l.burstLeft = c.burstLeft / 100.f;
            l.burstRight = c.burstRight / 100.f;
            l.burstStrength = c.burstStrength / 100.f;
        }
        return l;
    }

private:
    std::map<uint64_t, std::shared_ptr<const Sprite>> cache_;
    size_t cached_ = 0;  // pixels held, roughly
};

// The colour along the trail: f is 1 at the head and 0 at the end of the tail.
inline void colorAt(const Look& l, double when, float f, float out[3]) {
    if (l.rainbow) {
        trail::hueToRgb((float)std::fmod(when * 14.0, 6.0), out);
        return;
    }
    for (int i = 0; i < 3; ++i) out[i] = l.tail[i] + (l.head[i] - l.tail[i]) * f;
}

// ---------- the trail ----------

// One sample along the trail, head first: where, how young (1 at the head, 0
// when gone), when, and how far from the head along the path.
struct PathPoint { float x, y, f; double t; float s; };

// Bends a picture along the path: its left edge at the tail, its right edge at
// the head. `halfWidth(f)` and `fadeOf(f)` shape it along the way.
template <class Half, class Fade>
void drawStretched(trail::Canvas& c, const Sprite& img, const std::vector<PathPoint>& path, Half halfWidth,
                   Fade fadeOf) {
    const int n = (int)path.size();
    if (n < 2 || img.levels.empty()) return;
    const float total = path.back().s;
    if (total < 1.f) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, widest = 0, mean = 0;
    for (const PathPoint& p : path) {
        const float w = halfWidth(p.f);
        widest = std::max(widest, w);
        mean += w / n;
        x0 = std::min(x0, p.x - c.originX); x1 = std::max(x1, p.x - c.originX);
        y0 = std::min(y0, p.y - c.originY); y1 = std::max(y1, p.y - c.originY);
    }
    const int bx0 = std::max(0, (int)std::floor(x0 - widest - 1)), by0 = std::max(0, (int)std::floor(y0 - widest - 1));
    const int bx1 = std::min(c.w - 1, (int)std::ceil(x1 + widest + 1)), by1 = std::min(c.h - 1, (int)std::ceil(y1 + widest + 1));
    if (bx1 < bx0 || by1 < by0) return;
    const int bw = bx1 - bx0 + 1, bh = by1 - by0 + 1;
    // Segments overwrite one another here, so bends never double up.
    static thread_local std::vector<uint32_t> layer;
    layer.assign((size_t)bw * bh, 0);
    const Pixels* src = &img.levels[0];
    for (const Pixels& l : img.levels)
        if (l.w >= total || l.h >= mean * 2) src = &l;

    for (int i = n - 2; i >= 0; --i) {  // tail first, so the head is drawn last
        const PathPoint& A = path[i];
        const PathPoint& B = path[i + 1];
        const float ax = A.x - c.originX, ay = A.y - c.originY, bxx = B.x - c.originX, byy = B.y - c.originY;
        const float len = std::hypot(bxx - ax, byy - ay);
        if (len < 0.01f) continue;
        const float dx = (bxx - ax) / len, dy = (byy - ay) / len;  // towards the tail
        const float nx = -dy, ny = dx;
        const float pad = 2.5f / len;
        const float wa = halfWidth(A.f), wb = halfWidth(B.f), top = std::max(wa, wb) + 1.f;
        const int sx0 = std::max(bx0, (int)std::floor(std::min(ax, bxx) - top)),
                  sx1 = std::min(bx1, (int)std::ceil(std::max(ax, bxx) + top));
        const int sy0 = std::max(by0, (int)std::floor(std::min(ay, byy) - top)),
                  sy1 = std::min(by1, (int)std::ceil(std::max(ay, byy) + top));
        for (int y = sy0; y <= sy1; ++y)
            for (int x = sx0; x <= sx1; ++x) {
                const float rx = x + 0.5f - ax, ry = y + 0.5f - ay;
                const float t = (rx * dx + ry * dy) / len;
                // A little overlap at the joints fills the wedge that opens on the outside of a bend.
                if (t < (i == 0 ? 0.f : -pad) || t > (i == n - 2 ? 1.f : 1.f + pad)) continue;
                const float tc = std::min(t, 1.f);
                const float side = rx * nx + ry * ny;
                const float hw = wa + (wb - wa) * tc;
                const float cover = std::clamp(hw - std::fabs(side) + 0.5f, 0.f, 1.f);
                if (cover <= 0.f || hw < 0.05f) continue;
                const float u = 1.f - (A.s + tc * len) / total;
                const float v = 0.5f - side / (2 * hw);
                const float f = A.f + (B.f - A.f) * tc;
                uint32_t px = img.sample(*src, std::clamp(u, 0.f, 1.f), std::clamp(v, 0.f, 1.f));
                const float a = std::min(1.f, cover * fadeOf(f));
                const uint32_t a256 = (uint32_t)(a * 256 + 0.5f);
                if (a256 < 256) {
                    const uint32_t rb = ((px & 0x00ff00ff) * a256) >> 8, ag = ((px >> 8 & 0x00ff00ff) * a256);
                    px = (rb & 0x00ff00ff) | (ag & 0xff00ff00);
                }
                uint32_t& out = layer[(size_t)(y - by0) * bw + (x - bx0)];
                if ((px >> 24) >= (out >> 24)) out = px;
            }
    }
    for (int y = 0; y < bh; ++y) {
        uint32_t* row = c.px + (size_t)(y + by0) * c.stride + bx0;
        const uint32_t* from = layer.data() + (size_t)y * bw;
        for (int x = 0; x < bw; ++x)
            if (from[x] >> 24) row[x] = over(from[x], row[x]);
    }
}

inline void drawTrail(trail::Canvas& c, const trail::Trail& tr, double now, const Look& l, float scale) {
    const auto& pts = tr.pts;
    if (!tr.visible(now, l.base)) return;
    const double life = l.lifetime();
    const float radius = l.radius() * scale * l.trailScale;
    const int n = (int)pts.size();
    const bool picture = l.trailImage != nullptr;
    const bool along = picture && l.trailMode != wk::DOTTED;  // tiled or stretched
    const bool stamps = picture || l.shape != wk::RIBBON;
    // Distance between stamps, along the path.
    const float gap = std::max(1.5f, radius * l.spacing * (picture ? 1.5f : l.shape >= wk::STAR ? 1.3f : 0.9f));
    float carry = 0;
    struct Stamp { float x, y, f; double t; };
    std::vector<Stamp> list;
    std::vector<PathPoint> path;

    auto age = [&](double when) { return std::clamp(1.f - (float)((now - when) / life), 0.f, 1.f); };
    auto fadeOf = [&](float f) { return l.fade == 1 ? f : std::pow(f, l.fade); };
    auto width = [&](float f) { return radius * std::max(0.04f, 1.f - 0.65f * l.taper * (1 - f)); };

    if (along && n >= 2) path.push_back({pts[n - 1].x, pts[n - 1].y, age(pts[n - 1].t), pts[n - 1].t, 0});
    // Walk from the head backwards so stamps stay anchored to the cursor.
    for (int i = n - 2; i >= 0; --i) {
        const trail::Point& p0 = pts[std::min(i + 2, n - 1)];
        const trail::Point& p1 = pts[i + 1];
        const trail::Point& p2 = pts[i];
        const trail::Point& p3 = pts[std::max(i - 1, 0)];
        const float len = std::hypot(p2.x - p1.x, p2.y - p1.y);
        // Roughly one step per 3-6 px, but never an unbounded number: a cursor warped across
        // several monitors (or a NaN) must not stall the frame.
        const float want = len / (stamps ? 3.f : 6.f);
        const int steps = want >= 512.f ? 512 : want >= 1.f ? (int)want : 1;
        float px = p1.x, py = p1.y;
        double pt = p1.t;
        for (int k = 1; k <= steps; ++k) {
            const float u = (float)k / steps, u2 = u * u, u3 = u2 * u;
            auto spline = [&](float a, float b, float cc, float d) {
                return 0.5f * (2 * b + (cc - a) * u + (2 * a - 5 * b + 4 * cc - d) * u2 + (3 * b - a - 3 * cc + d) * u3);
            };
            const float qx = spline(p0.x, p1.x, p2.x, p3.x), qy = spline(p0.y, p1.y, p2.y, p3.y);
            const double qt = p1.t + (p2.t - p1.t) * u;
            const float f0 = age(pt), f1 = age(qt);
            if (f0 > 0.f || f1 > 0.f) {
                if (along) {
                    if (f1 > 0 && !path.empty())
                        path.push_back({qx, qy, f1, qt, path.back().s + std::hypot(qx - px, qy - py)});
                } else if (!stamps) {
                    float rgb[3];
                    colorAt(l, qt, f1, rgb);
                    trail::capsule(c, px, py, width(f0), fadeOf(f0), qx, qy, width(f1), fadeOf(f1), rgb, l.glow);
                } else {
                    carry += std::hypot(qx - px, qy - py);
                    if (carry >= gap && f1 > 0) {
                        carry = 0;
                        list.push_back({qx, qy, f1, qt});
                    }
                }
            }
            px = qx;
            py = qy;
            pt = qt;
        }
    }

    if (along) {
        if (path.size() < 2) return;
        if (l.trailMode == wk::STRETCHED) {
            drawStretched(c, *l.trailImage, path, width, fadeOf);
            return;
        }
        // Tiles: the picture repeated end to end, each turned to follow the path.
        const float tile = radius * 2 * l.tileAspect();  // length along the path
        const float pitch = std::max(2.f, tile * l.spacing);
        const float total = path.back().s;
        size_t at = 0;
        struct Tile { float x, y, f, deg; double t; };
        std::vector<Tile> tiles;
        for (float s = tile / 2; s <= total && tiles.size() < 600; s += pitch) {
            while (at + 2 < path.size() && path[at + 1].s < s) ++at;
            const PathPoint& A = path[at];
            const PathPoint& B = path[at + 1];
            const float span = std::max(0.001f, B.s - A.s), k = std::clamp((s - A.s) / span, 0.f, 1.f);
            const PathPoint& before = path[at > 1 ? at - 2 : 0];
            const PathPoint& after = path[std::min(at + 3, path.size() - 1)];
            const float dx = before.x - after.x, dy = before.y - after.y;  // towards the head
            tiles.push_back({A.x + (B.x - A.x) * k, A.y + (B.y - A.y) * k, A.f + (B.f - A.f) * k,
                             std::atan2(dy, dx) * 180.f / kPi, A.t + (B.t - A.t) * k});
        }
        for (size_t i = tiles.size(); i-- > 0;) {  // oldest first
            const Tile& t = tiles[i];
            if (t.f <= 0) continue;
            const float shrink = std::max(0.15f, 1.f - 0.5f * l.taper * (1 - t.f));
            l.trailImage->drawBox(c, t.x, t.y, tile, radius * 2 * shrink,
                                  t.deg + l.angleAt(t.t, l.trailSpin, l.trailSpinning), fadeOf(t.f));
        }
        return;
    }

    // Oldest first, so the newest lies on top.
    for (size_t i = list.size(); i-- > 0;) {
        const Stamp& s = list[i];
        float rgb[3];
        colorAt(l, s.t, s.f, rgb);
        const float shrink = std::max(0.15f, 1.f - 0.5f * l.taper * (1 - s.f));
        if (l.trailImage) {
            l.trailImage->draw(c, s.x, s.y, radius * 2.2f * shrink, l.angleAt(s.t, l.trailSpin, l.trailSpinning),
                               fadeOf(s.f));
        } else if (l.shape == wk::DOTS) {
            const float r = radius * std::max(0.1f, 0.9f - 0.45f * l.taper * (1 - s.f));
            trail::capsule(c, s.x, s.y, r, fadeOf(s.f), s.x, s.y, r, fadeOf(s.f), rgb, l.glow);
        } else {
            if (l.glow > 0.05f) {
                const float halo = radius * shrink;
                const float a = fadeOf(s.f) * 0.35f * std::min(1.f, l.glow);
                trail::capsule(c, s.x, s.y, halo * 1.2f, a, s.x, s.y, halo * 1.2f, a, rgb, l.glow);
            }
            shapeSprite(l.shape).draw(c, s.x, s.y, radius * 1.5f * shrink,
                                      l.angleAt(s.t, l.trailSpin, l.trailSpinning), fadeOf(s.f), rgb);
        }
    }
}

// ---------- particles ----------

class Particles {
public:
    struct One { float x, y, vx, vy, age, life, size, angle, tone, drag; bool burst; };
    struct Ring { float x, y, age, life, reach, tone; };
    std::vector<One> list;
    std::vector<Ring> rings;

    void clear() { list.clear(); rings.clear(); owed_ = 0; }
    bool empty() const { return list.empty() && rings.empty(); }

    // Moves what exists and emits from (x, y). `moved` is how far the cursor
    // travelled since the last step; `emit` is false when there's no cursor.
    void step(float dt, float x, float y, float moved, bool emit, const Look& l, float scale) {
        dt = std::clamp(dt, 0.f, 0.05f);
        size_t kept = 0;
        for (One& p : list) {
            p.age += dt;
            if (p.age >= p.life || (!p.burst && !l.particles)) continue;
            p.vy += l.gravity * 70 * scale * dt;
            if (p.drag > 0) {
                const float k = std::exp(-p.drag * dt);
                p.vx *= k;
                p.vy *= k;
            }
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            list[kept++] = p;
        }
        list.resize(kept);
        kept = 0;
        for (Ring& r : rings) {
            r.age += dt;
            if (r.age < r.life) rings[kept++] = r;
        }
        rings.resize(kept);
        if (!l.particles) { owed_ = 0; return; }
        if (!emit) return;
        // A steady trickle when still, more the faster the cursor goes.
        owed_ += l.amount * (9 * dt + std::min(moved / (scale * 22), 6.f));
        while (owed_ >= 1 && list.size() < 400) {
            owed_ -= 1;
            const float a = random() * 2 * kPi, push = (18 + 42 * random()) * l.pSpeed * scale;
            const float where = random() * 2 * kPi, out = random() * 14 * l.spread * scale;
            list.push_back({x + std::cos(where) * out, y + std::sin(where) * out,
                            std::cos(a) * push * l.spread, std::sin(a) * push * l.spread - 14 * scale * l.pSpeed, 0,
                            l.life * (0.7f + 0.6f * random()), 0.55f + 0.7f * random(), random() * 360, random(), 0,
                            false});
        }
        owed_ = std::min(owed_, 1.f);
    }

    // A click at (x, y): a burst of particles flying outwards, and a ripple.
    void click(float x, float y, bool right, const Look& l, float scale) {
        if (!l.bursts) return;
        const float amount = l.burstAmount * (right ? l.burstRight : l.burstLeft);
        if (amount < 0.01f) return;
        const int count = std::clamp((int)std::lround(20 * amount), 1, 120);
        const float spin = random() * 2 * kPi;
        for (int i = 0; i < count && list.size() < 700; ++i) {
            const float a = spin + (i + random() * 0.8f) * 2 * kPi / count;
            const float push = (100 + 190 * random()) * l.burstStrength * scale;
            list.push_back({x, y, std::cos(a) * push, std::sin(a) * push, 0, l.life * (0.3f + 0.3f * random()),
                            0.9f + 0.9f * random(), random() * 360, random(), 2.2f, true});
        }
        if (l.ripple && rings.size() < 12)
            rings.push_back({x, y, 0, 0.6f, (46 + 34 * std::min(l.burstStrength, 3.f)) * scale * std::sqrt(std::max(amount, 0.5f)),
                             random()});
    }

    void draw(trail::Canvas& c, const Look& l, float scale) const {
        for (const Ring& r : rings) {
            const float u = r.age / r.life, grow = 1 - (1 - u) * (1 - u) * (1 - u);
            float rgb[3];
            tone(l, r.tone, rgb);
            ring(c, r.x, r.y, r.reach * grow, std::max(1.6f, 5.f * scale * (1 - u)), 1.f - u * u, rgb);
        }
        for (const One& p : list) {
            const float u = p.age / p.life;
            const float alpha = std::min(1.f, u * 8) * (1 - u * u);
            const float size = l.radius() * 0.9f * p.size * scale;
            const float deg = l.pSpinning ? p.angle + l.pSpin * p.age : l.pSpin;
            if (l.particleImage) {
                l.particleImage->draw(c, p.x, p.y, size * 1.5f, deg, alpha);
            } else {
                float rgb[3];
                tone(l, p.tone, rgb);
                for (float& v : rgb) v += (255 - v) * 0.25f;
                shapeSprite(0).draw(c, p.x, p.y, size, deg, alpha, rgb);
            }
        }
    }

    bool bounds(float pad, float& x0, float& y0, float& x1, float& y1) const {
        if (list.empty() && rings.empty()) return false;
        bool first = true;
        auto grow = [&](float x, float y, float r) {
            if (first) { x0 = x - r; x1 = x + r; y0 = y - r; y1 = y + r; first = false; return; }
            x0 = std::min(x0, x - r); x1 = std::max(x1, x + r);
            y0 = std::min(y0, y - r); y1 = std::max(y1, y + r);
        };
        for (const One& p : list) grow(p.x, p.y, pad);
        for (const Ring& r : rings) grow(r.x, r.y, r.reach + 8);
        return true;
    }

private:
    uint32_t seed_ = 0x2545F491;
    float owed_ = 0;
    float random() {  // 0 to 1
        seed_ ^= seed_ << 13;
        seed_ ^= seed_ >> 17;
        seed_ ^= seed_ << 5;
        return (seed_ & 0xFFFFFF) / 16777216.f;
    }
    static void tone(const Look& l, float k, float rgb[3]) {
        if (l.rainbow) { trail::hueToRgb(k * 6, rgb); return; }
        for (int i = 0; i < 3; ++i) rgb[i] = l.tail[i] + (l.head[i] - l.tail[i]) * k;
    }
    // A soft ring of radius r and thickness th.
    static void ring(trail::Canvas& c, float cx, float cy, float r, float th, float alpha, const float rgb[3]) {
        if (alpha <= 0.004f || r < 0.5f) return;
        cx -= c.originX;
        cy -= c.originY;
        const float R = r + th + 2;
        const int x0 = std::max(0, (int)std::floor(cx - R)), x1 = std::min(c.w - 1, (int)std::ceil(cx + R));
        const int y0 = std::max(0, (int)std::floor(cy - R)), y1 = std::min(c.h - 1, (int)std::ceil(cy + R));
        for (int y = y0; y <= y1; ++y) {
            uint32_t* row = c.px + (size_t)y * c.stride;
            for (int x = x0; x <= x1; ++x) {
                const float d = std::fabs(std::hypot(x + 0.5f - cx, y + 0.5f - cy) - r);
                const float a = std::clamp((th - d) / (th * 0.7f + 0.5f), 0.f, 1.f) * alpha;
                if (a <= 0.004f) continue;
                const uint32_t A = (uint32_t)(a * 255 + 0.5f);
                const uint32_t px = A << 24 | (uint32_t)(std::min(255.f, rgb[0] + (255 - rgb[0]) * 0.3f) * a) << 16 |
                                    (uint32_t)(std::min(255.f, rgb[1] + (255 - rgb[1]) * 0.3f) * a) << 8 |
                                    (uint32_t)(std::min(255.f, rgb[2] + (255 - rgb[2]) * 0.3f) * a);
                row[x] = over(px, row[x]);
            }
        }
    }
};

// ---------- the cursor ----------

// The dot (or the creation's picture) as a square image with straight alpha,
// which is what Windows cursors and icons expect. `sizeStep` is 0, 1 or 2.
inline Pixels cursorImage(const Look& l, float scale, float deg) {
    Pixels out;
    if (l.cursorImage) {
        const float base[3] = {34, 48, 66};
        const float side = std::clamp(base[l.base.size] * l.cursorScale * scale, 8.f, 180.f);
        // Room for the corners when it turns; the cursor size stays the same at every angle.
        const Pixels& full = l.cursorImage->levels[0];
        const float longer = (float)std::max(full.w, full.h);
        const int n = std::min(256, 2 * (int)std::ceil(std::hypot((float)full.w, (float)full.h) / longer * side / 2) + 2);
        out.w = out.h = n;
        out.px.assign((size_t)n * n, 0);
        trail::Canvas c{out.px.data(), n, n, n, 0, 0};
        l.cursorImage->draw(c, n / 2.f, n / 2.f, side, deg, 1);
        for (uint32_t& v : out.px) {  // back to straight alpha
            const uint32_t a = v >> 24;
            if (!a) { v = 0; continue; }
            const uint32_t r = std::min(255u, (v >> 16 & 255) * 255 / a), g = std::min(255u, (v >> 8 & 255) * 255 / a),
                           b = std::min(255u, (v & 255) * 255 / a);
            v = a << 24 | r << 16 | g << 8 | b;
        }
    } else {
        const float radius = l.radius() * scale * 1.15f * l.cursorScale;
        const int n = std::min(256, 2 * ((int)std::ceil(radius) + 1));
        out.w = out.h = n;
        out.px.assign((size_t)n * n, 0);
        trail::dot(out.px.data(), n, std::min(radius, n / 2.f - 1), l.head, l.rainbow);
    }
    return out;
}

// One frame of a .cur file (also what each frame of an .ani holds).
inline std::vector<uint8_t> curFile(const Pixels& p) {
    wk::Writer w;
    const uint32_t mask = (uint32_t)((p.w + 31) / 32 * 4) * p.h;
    const uint32_t size = 40 + (uint32_t)p.px.size() * 4 + mask;
    w.u16(0); w.u16(2); w.u16(1);  // one cursor
    w.out.push_back(p.w >= 256 ? 0 : (uint8_t)p.w);
    w.out.push_back(p.h >= 256 ? 0 : (uint8_t)p.h);
    w.out.push_back(0); w.out.push_back(0);
    w.u16(p.w / 2); w.u16(p.h / 2);  // the hot spot: the middle
    w.u32(size); w.u32(22);
    w.u32(40); w.u32(p.w); w.u32(p.h * 2); w.u16(1); w.u16(32);
    for (int i = 0; i < 6; ++i) w.u32(0);
    for (int y = p.h - 1; y >= 0; --y)  // bottom row first
        for (int x = 0; x < p.w; ++x) w.u32(p.px[(size_t)y * p.w + x]);
    w.out.insert(w.out.end(), mask, 0);
    return w.out;
}

// A spinning cursor, as an animated .ani file. Windows plays it by itself, so
// it moves with no lag. `deg` is degrees per second.
inline std::vector<uint8_t> aniFile(const Look& l, float scale, float deg) {
    const float period = 360.f / std::max(1.f, std::fabs(deg));  // seconds per turn
    const Pixels first = cursorImage(l, scale, 0);
    // As smooth as the screen: a new frame every 1/60 s, until the file would
    // grow past about 10 MB. Then each frame lasts a little longer instead.
    const float ticks = period * 60;  // 1/60 s units per turn
    const int most = std::clamp((int)(10 * 1024 * 1024 / (first.px.size() * 4 + 200)), 12, 360);
    const int jiffies = std::max(1, (int)std::ceil(ticks / most));
    const int frames = std::max(8, (int)std::lround(ticks / jiffies));
    wk::Writer body;
    body.raw("ACON", 4);
    body.raw("anih", 4);
    body.u32(36);
    const uint32_t header[9] = {36, (uint32_t)frames, (uint32_t)frames, 0, 0, 0, 0, (uint32_t)jiffies, 1};
    for (uint32_t v : header) body.u32(v);
    wk::Writer list;
    list.raw("fram", 4);
    for (int i = 0; i < frames; ++i) {
        const std::vector<uint8_t> one = curFile(cursorImage(l, scale, (deg < 0 ? -360.f : 360.f) * i / frames));
        list.raw("icon", 4);
        list.u32((uint32_t)one.size());
        list.raw(one.data(), one.size());
        if (one.size() & 1) list.out.push_back(0);
    }
    body.raw("LIST", 4);
    body.u32((uint32_t)list.out.size());
    body.raw(list.out.data(), list.out.size());
    wk::Writer file;
    file.raw("RIFF", 4);
    file.u32((uint32_t)body.out.size());
    file.raw(body.out.data(), body.out.size());
    return file.out;
}

}  // namespace fx
