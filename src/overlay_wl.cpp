// The trail overlay for Wayland compositors that offer wlr-layer-shell (Hyprland,
// Sway, river, niri, KDE, ...). One transparent, click-through, full-output layer
// surface per monitor, created only while the trail is over that monitor.
#include <algorithm>
#include <cmath>
#include <cstring>
#include "common.h"
#include "overlay.h"
#include "wl_common.h"

namespace engine {
namespace {

struct Layer;

struct Layer {
    wl::Output* out = nullptr;
    // wayland objects, present while the layer is alive
    wl_surface* surface = nullptr;
    zwlr_layer_surface_v1* ls = nullptr;
    wp_viewport* viewport = nullptr;
    wp_fractional_scale_v1* fractional = nullptr;
    bool configured = false;
    int lw = 0, lh = 0;       // logical size, from the compositor
    double scale = 1;         // device pixels per logical pixel
    bool useFractional = false;
    // drawing state, kept across the layer being torn down and recreated
    wl::ShmSurface shm;
    wl::Rect committed;       // what the compositor currently shows, in device pixels
    bool fullDamage = true;
    double lastActive = 0;
    StampCache stamps;
    bool alive() const { return surface != nullptr; }
};

void layerConfigure(void* data, zwlr_layer_surface_v1* ls, uint32_t serial, uint32_t w, uint32_t h) {
    Layer* l = (Layer*)data;
    l->lw = (int)w;
    l->lh = (int)h;
    l->configured = true;
    zwlr_layer_surface_v1_ack_configure(ls, serial);
}

void layerClosed(void* data, zwlr_layer_surface_v1*);  // defined below, needs the class

void fractionalScale(void* data, wp_fractional_scale_v1*, uint32_t scale120) {
    Layer* l = (Layer*)data;
    if (scale120 >= 60 && scale120 <= 960) l->scale = scale120 / 120.0;
}

const wp_fractional_scale_v1_listener kFractionalListener = {fractionalScale};

class WaylandOverlay : public Overlay {
public:
    bool init(std::string& why) override {
        if (!client_.connect(why)) return false;
        if (!client_.layerShell) {
            why = "the compositor has no wlr-layer-shell (GNOME?); using X11 if available";
            return false;
        }
        client_.onOutputRemoved = [this](wl::Output* o) {
            for (size_t i = 0; i < layers_.size(); ++i)
                if (layers_[i]->out == o) {
                    destroySurface(*layers_[i]);
                    layers_.erase(layers_.begin() + i);
                    return;
                }
        };
        return true;
    }
    const char* name() const override { return "wayland layer-shell"; }
    int fd() const override { return client_.fd(); }
    bool pump() override { return client_.pump(); }

    bool shown() const override {
        for (auto& l : layers_)
            if (l->alive() && !l->committed.empty()) return true;
        return false;
    }

    void draw(const Scene& scene) override {
        // Which monitors the trail is over, judged in logical coordinates.
        float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        bool have = false;
        if (scene.visible && scene.trail) {
            const float pad = scene.skin && !scene.skin->trail.empty()
                                  ? 130.f
                                  : trail::radiusOf(scene.settings.size) + 3.f;
            have = scene.trail->bounds(pad, x0, y0, x1, y1);
        }
        for (auto& o : client_.outputs) {
            Layer* l = layerFor(o.get());
            const int ow = o->logicalW(), oh = o->logicalH();
            const bool over = have && x1 > o->x && x0 < o->x + ow && y1 > o->y && y0 < o->y + oh;
            if (over && !l->alive()) createSurface(*l);
            if (!l->alive()) continue;
            if (!l->configured) continue;  // the compositor will answer shortly
            render(*l, scene, over);
            if (over) l->lastActive = scene.t;
            // Nothing shown here for a while: remove the layer so the compositor can
            // go back to direct scanout for fullscreen windows.
            else if (l->committed.empty() && scene.t - l->lastActive > 0.75) destroySurface(*l);
        }
    }

private:
    wl::Client client_;
    std::vector<std::unique_ptr<Layer>> layers_;

    Layer* layerFor(wl::Output* o) {
        for (auto& l : layers_)
            if (l->out == o) return l.get();
        layers_.push_back(std::make_unique<Layer>());
        layers_.back()->out = o;
        return layers_.back().get();
    }

    void createSurface(Layer& l) {
        l.surface = wl_compositor_create_surface(client_.compositor);
        wl_region* none = wl_compositor_create_region(client_.compositor);
        wl_surface_set_input_region(l.surface, none);  // clicks go straight through
        wl_region_destroy(none);
        l.useFractional = client_.fractional && client_.viewporter;
        l.scale = l.out->intScale > 0 ? l.out->intScale : 1;
        if (l.useFractional) {
            l.viewport = wp_viewporter_get_viewport(client_.viewporter, l.surface);
            l.fractional = wp_fractional_scale_manager_v1_get_fractional_scale(client_.fractional, l.surface);
            wp_fractional_scale_v1_add_listener(l.fractional, &kFractionalListener, &l);
        }
        l.ls = zwlr_layer_shell_v1_get_layer_surface(client_.layerShell, l.surface, l.out->output,
                                                     ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
                                                     "cursor-trailblazer");
        static const zwlr_layer_surface_v1_listener listener = {layerConfigure, layerClosed};
        zwlr_layer_surface_v1_add_listener(l.ls, &listener, &l);
        zwlr_layer_surface_v1_set_anchor(l.ls, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                                   ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
                                                   ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                                   ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
        zwlr_layer_surface_v1_set_exclusive_zone(l.ls, -1);  // don't move for panels
        zwlr_layer_surface_v1_set_keyboard_interactivity(l.ls, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
        zwlr_layer_surface_v1_set_size(l.ls, 0, 0);
        wl_surface_commit(l.surface);
        l.configured = false;
        l.committed = wl::Rect();
        l.fullDamage = true;
        l.lastActive = app::now();
    }

public:
    void destroySurface(Layer& l) {
        if (l.ls) zwlr_layer_surface_v1_destroy(l.ls);
        if (l.fractional) wp_fractional_scale_v1_destroy(l.fractional);
        if (l.viewport) wp_viewport_destroy(l.viewport);
        if (l.surface) wl_surface_destroy(l.surface);
        l.ls = nullptr;
        l.fractional = nullptr;
        l.viewport = nullptr;
        l.surface = nullptr;
        l.configured = false;
        l.committed = wl::Rect();
        l.fullDamage = true;
    }

private:
    void render(Layer& l, const Scene& scene, bool over) {
        const double sc = l.useFractional ? l.scale : (l.out->intScale > 0 ? l.out->intScale : 1);
        if (l.lw <= 0 || l.lh <= 0) { l.lw = l.out->logicalW(); l.lh = l.out->logicalH(); }
        const int pw = (int)std::lround(l.lw * sc), ph = (int)std::lround(l.lh * sc);
        if (pw <= 0 || ph <= 0) return;
        if (l.shm.w() != pw || l.shm.h() != ph) {
            if (!l.shm.resize(client_.shm, pw, ph)) return;
            l.fullDamage = true;
            l.committed = wl::Rect();
        }

        // The trail in this monitor's device pixels.
        trail::Trail local;
        wl::Rect now;
        const trail::Sprite* sprite = nullptr;
        if (over && scene.trail) {
            for (const trail::Point& p : scene.trail->pts)
                local.pts.push_back({(float)((p.x - l.out->x) * sc), (float)((p.y - l.out->y) * sc), p.t});
            sprite = l.stamps.get(scene.skin, scene.settings.size, (float)sc);
            float reach = sprite ? std::max(sprite->w, sprite->h) / 2.f
                                 : trail::radiusOf(scene.settings.size) * (float)sc;
            float x0, y0, x1, y1;
            if (local.bounds(reach + 2, x0, y0, x1, y1))
                now = wl::Rect{(int)std::floor(x0), (int)std::floor(y0), (int)std::ceil(x1),
                               (int)std::ceil(y1)}.clamp(pw, ph);
        }
        if (now.empty() && l.committed.empty() && !l.fullDamage) return;  // already blank

        wl::ShmSurface::Buf* buf = l.shm.acquire();
        if (!buf) return;  // the compositor still holds every buffer; try next tick
        if (!now.empty()) {
            trail::Canvas canvas{buf->px, pw, pw, ph, 0, 0};
            local.draw(canvas, scene.t, scene.settings, (float)sc, sprite);
        }

        if (l.useFractional && l.viewport) {
            wp_viewport_set_destination(l.viewport, l.lw, l.lh);
        } else {
            wl_surface_set_buffer_scale(l.surface, (int32_t)sc);
        }
        wl::Rect damage = l.fullDamage ? wl::Rect{0, 0, pw, ph} : wl::Rect::unite(l.committed, now);
        if (damage.empty()) damage = wl::Rect{0, 0, 1, 1};
        wl_surface_attach(l.surface, buf->buffer, 0, 0);
        wl_surface_damage_buffer(l.surface, damage.x0, damage.y0, damage.x1 - damage.x0,
                                 damage.y1 - damage.y0);
        wl_surface_commit(l.surface);
        buf->busy = true;
        buf->dirty = now;
        l.committed = now;
        l.fullDamage = false;
    }
};

WaylandOverlay* gClosing = nullptr;

}  // namespace

// The compositor took the layer away (the monitor went off, say). Forget it; it is
// made again the next time the trail needs that monitor.
namespace {
void layerClosed(void* data, zwlr_layer_surface_v1*) {
    Layer* l = (Layer*)data;
    if (gClosing) gClosing->destroySurface(*l);
}
}  // namespace

std::unique_ptr<Overlay> makeWaylandOverlay() {
    auto o = std::make_unique<WaylandOverlay>();
    gClosing = o.get();
    return o;
}

}  // namespace engine
