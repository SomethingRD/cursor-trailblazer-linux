// Platform-independent trail simulation and rasterizer.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>

namespace trail {

struct Point { float x, y; double t; };

struct Settings {
    int style = 0;   // 0 = glow ribbon, 1 = classic dots
    int color = 0;   // index into kColors, kRainbow = rainbow
    int length = 1;  // 0 short, 1 medium, 2 long
    int size = 1;    // 0 small, 1 medium, 2 large
};

constexpr int kRainbow = 5;
constexpr float kColors[5][3] = {
    {60, 200, 255}, {255, 90, 180}, {255, 190, 40}, {170, 110, 255}, {120, 255, 130}};
constexpr double kLifetimes[3] = {0.12, 0.22, 0.45};
constexpr float kRadii[3] = {9.f, 14.f, 21.f};

struct Canvas {
    uint32_t* px;          // premultiplied BGRA, top-down
    int stride, w, h;
    float originX, originY;
};

inline void hueToRgb(float hue, float out[3]) {
    for (int i = 0; i < 3; ++i) {
        float k = std::fmod(hue + (i == 0 ? 0.f : i == 1 ? 4.f : 2.f), 6.f);
        float v = std::clamp(std::fabs(k - 3.f) - 1.f, 0.f, 1.f);
        out[i] = 60.f + 195.f * v;
    }
}

// A tapered capsule. Overlaps keep the strongest alpha, so joints never band.
inline void capsule(Canvas& c, float ax, float ay, float ra, float aa, float bx,
                    float by, float rb, float ab, const float rgb[3], float glow = 1) {
    ax -= c.originX; bx -= c.originX; ay -= c.originY; by -= c.originY;
    float R = std::max(ra, rb);
    int x0 = std::max(0, (int)std::floor(std::min(ax, bx) - R));
    int y0 = std::max(0, (int)std::floor(std::min(ay, by) - R));
    int x1 = std::min(c.w - 1, (int)std::ceil(std::max(ax, bx) + R));
    int y1 = std::min(c.h - 1, (int)std::ceil(std::max(ay, by) + R));
    float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    float inv = len2 > 0.0001f ? 1.f / len2 : 0.f;
    for (int y = y0; y <= y1; ++y) {
        uint32_t* row = c.px + (size_t)y * c.stride;
        for (int x = x0; x <= x1; ++x) {
            float px = x + 0.5f - ax, py = y + 0.5f - ay;
            float t = std::clamp((px * dx + py * dy) * inv, 0.f, 1.f);
            float ex = px - dx * t, ey = py - dy * t, d2 = ex * ex + ey * ey;
            float r = ra + (rb - ra) * t;
            if (d2 >= r * r) continue;
            float d = std::sqrt(d2);
            float fall = 1.f - d / r;
            float core = std::clamp(r * 0.42f - d + 0.5f, 0.f, 1.f);
            float alpha = (aa + (ab - aa) * t) * std::max(core, std::min(1.f, fall * (0.45f + 0.65f * fall) * glow));
            uint32_t a = (uint32_t)(alpha * 255.f + 0.5f);
            if (a <= (row[x] >> 24)) continue;
            float age = aa + (ab - aa) * t;
            float white = core * 0.6f * age * age;
            uint32_t R8 = (uint32_t)((rgb[0] + (255 - rgb[0]) * white) * alpha);
            uint32_t G8 = (uint32_t)((rgb[1] + (255 - rgb[1]) * white) * alpha);
            uint32_t B8 = (uint32_t)((rgb[2] + (255 - rgb[2]) * white) * alpha);
            row[x] = (a << 24) | (R8 << 16) | (G8 << 8) | B8;
        }
    }
}

// The dot cursor, centred in an n x n image. Straight (not premultiplied)
// alpha, which is what Windows cursors and icons expect.
inline void dot(uint32_t* px, int n, float radius, const float color[3], bool rainbow) {
    const float core = radius * 0.5f, mid = n / 2.f;
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            float dx = x + 0.5f - mid, dy = y + 0.5f - mid;
            float d = std::sqrt(dx * dx + dy * dy);
            float solid = std::clamp(core - d + 0.5f, 0.f, 1.f);
            float fall = std::clamp(1.f - (d - core) / (radius - core), 0.f, 1.f);
            float alpha = std::max(solid, 0.85f * fall * fall);
            float white = solid * std::clamp(1.2f - (d * d) / (core * core), 0.f, 1.f);
            float rgb[3];
            if (rainbow)
                hueToRgb((std::atan2(dy, dx) + 3.14159265f) * 0.95492966f, rgb);
            else
                for (int j = 0; j < 3; ++j) rgb[j] = color[j];
            uint32_t out = (uint32_t)(alpha * 255.f + 0.5f) << 24;
            for (int j = 0; j < 3; ++j)
                out |= (uint32_t)(rgb[j] + (255 - rgb[j]) * white) << (16 - 8 * j);
            px[y * n + x] = out;
        }
    }
}

class Trail {
public:
    std::deque<Point> pts;

    void add(float x, float y, double now) {
        if (!pts.empty()) {
            float dx = x - pts.back().x, dy = y - pts.back().y;
            if (dx * dx + dy * dy < 1.f) return;
        }
        pts.push_back({x, y, now});
        if (pts.size() > 256) pts.pop_front();
    }

    // Drop expired points, keeping one so the tail shrinks smoothly.
    void prune(double now, const Settings& s) {
        double life = kLifetimes[s.length];
        while (pts.size() > 1 && now - pts[1].t >= life) pts.pop_front();
    }

    bool visible(double now, const Settings& s) const {
        return pts.size() > 1 && now - pts.back().t < kLifetimes[s.length];
    }

    bool bounds(float pad, float& x0, float& y0, float& x1, float& y1) const {
        if (pts.empty()) return false;
        x0 = x1 = pts[0].x; y0 = y1 = pts[0].y;
        for (const Point& p : pts) {
            x0 = std::min(x0, p.x); x1 = std::max(x1, p.x);
            y0 = std::min(y0, p.y); y1 = std::max(y1, p.y);
        }
        // Splines can bulge slightly past their control points.
        float bx = pad + (x1 - x0) * 0.08f, by = pad + (y1 - y0) * 0.08f;
        x0 -= bx; y0 -= by; x1 += bx; y1 += by;
        return true;
    }
};

}  // namespace trail
