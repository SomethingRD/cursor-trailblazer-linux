// The desktop trail overlay: a click-through layer that shows the trail on top of
// everything. There is one implementation for Wayland (layer-shell) and one for X11.
#pragma once
#include <memory>
#include <string>
#include "trail.h"

namespace engine {

// What to draw on this tick. Points are in the compositor's logical coordinates.
struct Scene {
    const trail::Trail* trail = nullptr;
    double t = 0;
    trail::Settings settings;
    std::shared_ptr<const trail::Skin> skin;  // may be null
    bool visible = false;                     // false: make sure nothing is left on screen
};

// The skin's trail image at the size it appears on screen, remade only when needed.
class StampCache {
public:
    const trail::Sprite* get(const std::shared_ptr<const trail::Skin>& skin, int size, float scale) {
        if (!skin || skin->trail.empty()) {
            skin_.reset();
            stamp_ = trail::Sprite();
            return nullptr;
        }
        if (skin != skin_ || size != size_ || scale != scale_) {
            skin_ = skin;
            size_ = size;
            scale_ = scale;
            stamp_ = trail::trim(trail::resize(
                skin->trail, scale * trail::sizeScale(size) / skin->trail.density, 256));
        }
        return stamp_.empty() ? nullptr : &stamp_;
    }

private:
    std::shared_ptr<const trail::Skin> skin_;
    int size_ = -1;
    float scale_ = 0;
    trail::Sprite stamp_;
};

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
};

std::unique_ptr<Source> makeHyprlandSource();  // null outside Hyprland
std::unique_ptr<Source> makeX11Source();       // null if X11 can't be reached

}  // namespace engine
