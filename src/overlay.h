// The desktop trail overlay: a click-through layer that shows the trail on top of
// everything. There is one implementation for Wayland (layer-shell) and one for X11.
#pragma once
#include <memory>
#include <string>
#include "effects.h"
#include "trail.h"
#include "wl_common.h"

namespace engine {

// What to draw on this tick. Points are in the compositor's logical coordinates.
struct Scene {
    const trail::Trail* trail = nullptr;
    const fx::Particles* sparks = nullptr;
    double t = 0;
    fx::Look look;
    bool visible = false;  // false: make sure nothing is left on screen
};

// The logical area the scene can touch (trail, particles and ripples), or false when empty.
inline bool sceneBounds(const Scene& s, float& x0, float& y0, float& x1, float& y1) {
    bool any = false;
    if (s.visible && s.trail && s.trail->bounds(s.look.reach() + 4, x0, y0, x1, y1)) any = true;
    float a0, b0, a1, b1;
    if (s.visible && s.sparks && s.sparks->bounds(s.look.radius() * 1.8f + 4, a0, b0, a1, b1)) {
        x0 = any ? std::min(x0, a0) : a0;
        y0 = any ? std::min(y0, b0) : b0;
        x1 = any ? std::max(x1, a1) : a1;
        y1 = any ? std::max(y1, b1) : b1;
        any = true;
    }
    return any;
}

// The scene moved to a monitor's device pixels: origin (ox, oy) in logical
// coordinates, scale device pixels per logical pixel.
struct Local {
    trail::Trail trail;
    fx::Particles sparks;
    wl::Rect area;  // device pixels the scene touches
};

inline void localize(const Scene& s, float ox, float oy, float sc, float padScale, int pw, int ph, Local& out) {
    out.trail.pts.clear();
    out.sparks.clear();
    if (!s.visible) return;
    if (s.trail)
        for (const trail::Point& p : s.trail->pts) out.trail.pts.push_back({(p.x - ox) * sc, (p.y - oy) * sc, p.t});
    if (s.sparks) {
        out.sparks.list = s.sparks->list;
        out.sparks.rings = s.sparks->rings;
        for (auto& p : out.sparks.list) { p.x = (p.x - ox) * sc; p.y = (p.y - oy) * sc; }
        for (auto& r : out.sparks.rings) { r.x = (r.x - ox) * sc; r.y = (r.y - oy) * sc; r.reach *= padScale; }
    }
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0, a0, b0, a1, b1;
    bool any = !out.trail.pts.empty() && out.trail.bounds(s.look.reach() * padScale + 2, x0, y0, x1, y1);
    if (out.sparks.bounds(s.look.radius() * 1.8f * padScale + 2, a0, b0, a1, b1)) {
        x0 = any ? std::min(x0, a0) : a0;
        y0 = any ? std::min(y0, b0) : b0;
        x1 = any ? std::max(x1, a1) : a1;
        y1 = any ? std::max(y1, b1) : b1;
        any = true;
    }
    out.area = any ? wl::Rect{(int)std::floor(x0), (int)std::floor(y0), (int)std::ceil(x1), (int)std::ceil(y1)}.clamp(pw, ph)
                   : wl::Rect();
}

class Overlay {
public:
    virtual ~Overlay() = default;
    virtual bool init(std::string& why) = 0;
    virtual const char* name() const = 0;
    virtual int fd() const = 0;       // readable when events wait; -1 if there is none
    virtual bool pump() = 0;          // handles events; false once the connection is lost
    virtual void draw(const Scene& scene) = 0;
    virtual bool shown() const = 0;   // is anything on screen right now
};

std::unique_ptr<Overlay> makeWaylandOverlay();
std::unique_ptr<Overlay> makeX11Overlay();

// Where the pointer is, in the same coordinates the overlay draws in.
class Source {
public:
    virtual ~Source() = default;
    virtual const char* name() const = 0;
    virtual bool poll(float& x, float& y) = 0;  // false when it can't tell right now
    // Buttons held at the last poll(): bit 0 left, bit 1 right. -1 when the source can't tell.
    virtual int buttons() const { return -1; }
};

std::unique_ptr<Source> makeHyprlandSource();  // null outside Hyprland
std::unique_ptr<Source> makeX11Source();       // null if X11 can't be reached

}  // namespace engine
