// The trail overlay for X11 (also GNOME and KDE through XWayland). One transparent,
// click-through window the size of the screen, mapped only while a trail is visible.
// It needs a compositing manager for the transparency, which every desktop has.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xrender.h>
#include <X11/extensions/shape.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "common.h"
#include "overlay.h"
#include "wl_common.h"  // Rect only

namespace engine {
namespace {

class X11Overlay : public Overlay {
public:
    ~X11Overlay() override {
        if (!dpy_) return;
        if (image_) { image_->data = nullptr; XDestroyImage(image_); }
        if (win_) XDestroyWindow(dpy_, win_);
        XCloseDisplay(dpy_);
    }

    bool init(std::string& why) override {
        dpy_ = XOpenDisplay(nullptr);
        if (!dpy_) { why = "cannot open the X display"; return false; }
        screen_ = DefaultScreen(dpy_);
        root_ = RootWindow(dpy_, screen_);
        if (!XMatchVisualInfo(dpy_, screen_, 32, TrueColor, &vi_)) {
            why = "no 32-bit ARGB visual";
            return false;
        }
        XRenderPictFormat* fmt = XRenderFindVisualFormat(dpy_, vi_.visual);
        if (!fmt || fmt->direct.alphaMask == 0) { why = "the 32-bit visual has no alpha"; return false; }
        std::string cm = "_NET_WM_CM_S" + std::to_string(screen_);
        if (!XGetSelectionOwner(dpy_, XInternAtom(dpy_, cm.c_str(), False)) &&
            app::env("CURSOR_TRAILBLAZER_NO_CM_CHECK").empty()) {
            why = "no compositing manager is running, so the overlay could not be transparent";
            return false;
        }
        scale_ = dpiScale();
        cmap_ = XCreateColormap(dpy_, root_, vi_.visual, AllocNone);
        XSelectInput(dpy_, root_, StructureNotifyMask);
        return build();
    }

    const char* name() const override { return "x11 overlay"; }
    int fd() const override { return ConnectionNumber(dpy_); }

    bool pump() override {
        while (XPending(dpy_)) {
            XEvent e;
            XNextEvent(dpy_, &e);
            if (e.type == ConfigureNotify && e.xconfigure.window == root_) {
                if (e.xconfigure.width != w_ || e.xconfigure.height != h_) rebuild_ = true;
            }
        }
        return true;
    }

    bool shown() const override { return mapped_; }

    void draw(const Scene& scene) override {
        if (rebuild_) { rebuild_ = false; build(); }
        if (!win_) return;
        wl::Rect now;
        const trail::Sprite* sprite = nullptr;
        trail::Trail const* tr = scene.trail;
        if (scene.visible && tr) {
            sprite = stamps_.get(scene.skin, scene.settings.size, scale_);
            float reach = sprite ? std::max(sprite->w, sprite->h) / 2.f
                                 : trail::radiusOf(scene.settings.size) * scale_;
            float x0, y0, x1, y1;
            if (tr->bounds(reach + 2, x0, y0, x1, y1))
                now = wl::Rect{(int)std::floor(x0), (int)std::floor(y0), (int)std::ceil(x1),
                               (int)std::ceil(y1)}.clamp(w_, h_);
        }
        if (now.empty() && committed_.empty()) {
            if (mapped_) { XUnmapWindow(dpy_, win_); XFlush(dpy_); mapped_ = false; }
            return;
        }
        // Clear last frame's pixels, then draw, then send the union of both.
        clear(committed_);
        if (!now.empty()) {
            trail::Canvas canvas{pixels_.data(), w_, w_, h_, 0, 0};
            tr->draw(canvas, scene.t, scene.settings, scale_, sprite);
        }
        wl::Rect send = wl::Rect::unite(committed_, now).clamp(w_, h_);
        if (!mapped_) {
            XMapWindow(dpy_, win_);
            mapped_ = true;
            lastRaise_ = scene.t;
            send = {0, 0, w_, h_};  // a freshly mapped window has no contents
        } else if (scene.t - lastRaise_ > 0.1) {
            XRaiseWindow(dpy_, win_);  // panels and other overlays are "on top" too
            lastRaise_ = scene.t;
        }
        if (!send.empty())
            XPutImage(dpy_, win_, gc_, image_, send.x0, send.y0, send.x0, send.y0,
                      (unsigned)(send.x1 - send.x0), (unsigned)(send.y1 - send.y0));
        XFlush(dpy_);
        committed_ = now;
    }

private:
    Display* dpy_ = nullptr;
    int screen_ = 0;
    Window root_ = 0, win_ = 0;
    XVisualInfo vi_{};
    Colormap cmap_ = 0;
    GC gc_ = nullptr;
    XImage* image_ = nullptr;
    std::vector<uint32_t> pixels_;
    int w_ = 0, h_ = 0;
    bool mapped_ = false, rebuild_ = false;
    double lastRaise_ = 0;
    float scale_ = 1;
    wl::Rect committed_;
    StampCache stamps_;

    // Xft.dpi is what desktops set for scaling on X11; 96 means 1x.
    float dpiScale() {
        std::string over = app::env("CURSOR_TRAILBLAZER_SCALE");
        if (!over.empty()) {
            float v = (float)std::atof(over.c_str());
            if (v >= 0.5f && v <= 4.f) return v;
        }
        if (char* rm = XResourceManagerString(dpy_)) {
            const char* p = std::strstr(rm, "Xft.dpi:");
            if (p) {
                float dpi = (float)std::atof(p + 8);
                if (dpi >= 48 && dpi <= 384) return dpi / 96.f;
            }
        }
        return 1.f;
    }

    void clear(const wl::Rect& r) {
        wl::Rect c = r.clamp(w_, h_);
        for (int y = c.y0; y < c.y1; ++y)
            std::memset(pixels_.data() + (size_t)y * w_ + c.x0, 0, (size_t)(c.x1 - c.x0) * 4);
    }

    // (Re)creates the window and pixel buffer for the current screen size.
    bool build() {
        if (image_) { image_->data = nullptr; XDestroyImage(image_); image_ = nullptr; }
        if (win_) { XDestroyWindow(dpy_, win_); win_ = 0; }
        if (gc_) { XFreeGC(dpy_, gc_); gc_ = nullptr; }
        mapped_ = false;
        committed_ = wl::Rect();
        w_ = DisplayWidth(dpy_, screen_);
        h_ = DisplayHeight(dpy_, screen_);
        pixels_.assign((size_t)w_ * h_, 0);

        XSetWindowAttributes a{};
        a.override_redirect = True;
        a.colormap = cmap_;
        a.background_pixel = 0;
        a.border_pixel = 0;
        win_ = XCreateWindow(dpy_, root_, 0, 0, (unsigned)w_, (unsigned)h_, 0, 32, InputOutput,
                             vi_.visual, CWOverrideRedirect | CWColormap | CWBackPixel | CWBorderPixel, &a);
        if (!win_) return false;
        XShapeCombineRectangles(dpy_, win_, ShapeInput, 0, 0, nullptr, 0, ShapeSet, Unsorted);  // click-through
        XClassHint hint{(char*)"cursor-trailblazer", (char*)"cursor-trailblazer-overlay"};
        XSetClassHint(dpy_, win_, &hint);
        long noShadow = 0;  // some compositors would draw a shadow around a window this size
        XChangeProperty(dpy_, win_, XInternAtom(dpy_, "_COMPTON_SHADOW", False), XA_CARDINAL, 32,
                        PropModeReplace, (unsigned char*)&noShadow, 1);
        gc_ = XCreateGC(dpy_, win_, 0, nullptr);
        image_ = XCreateImage(dpy_, vi_.visual, 32, ZPixmap, 0, (char*)pixels_.data(), (unsigned)w_,
                              (unsigned)h_, 32, w_ * 4);
        XFlush(dpy_);
        return image_ != nullptr;
    }
};

}  // namespace

std::unique_ptr<Overlay> makeX11Overlay() { return std::make_unique<X11Overlay>(); }

}  // namespace engine
