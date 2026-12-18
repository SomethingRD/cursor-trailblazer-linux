// The app window on Wayland compositors with wlr-layer-shell. The window is drawn
// inside a transparent layer surface covering the work area of one monitor, so it
// can be placed exactly, dragged, and slid in from the top like the original, with
// no window rules needed. Clicks outside the window pass through (input region).
#include <linux/input-event-codes.h>
#include <sys/mman.h>
#include <unistd.h>
#include <xkbcommon/xkbcommon.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include "engine.h"
#include "window.h"
#include "window_common.h"
#include "wl_common.h"

namespace window {
namespace {

enum State { HIDDEN, WAITING, OPENING, SHOWN, CLOSING };

class WaylandWindow : public Backend {
public:
    ~WaylandWindow() override { shutdown(); }

    bool init(Host& host, std::function<void()> onQuit, std::string& why) override {
        host_ = &host;
        onQuit_ = std::move(onQuit);
        client_.onSeat = [this](wl_seat* seat, uint32_t caps) { seatCaps(seat, caps); };
        if (!client_.connect(why)) return false;
        if (!client_.layerShell) { why = "the compositor has no wlr-layer-shell"; return false; }
        xkb_ = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        page_.init(host);
        std::string s = app::env("CURSOR_TRAILBLAZER_UI_SCALE");
        if (!s.empty()) userScale_ = std::clamp((float)std::atof(s.c_str()), 0.3f, 4.f);
        return true;
    }

    const char* name() const override { return "wayland layer-shell"; }
    int fd() const override { return client_.fd(); }

    bool pump() override { return client_.pump(); }

    void open() override {
        if (state_ == SHOWN || state_ == OPENING || state_ == WAITING) return;
        quitAfter_ = false;
        if (state_ == CLOSING) {  // changed its mind halfway out
            state_ = OPENING;
            snapped_ = false;
            return;
        }
        float x, y;
        wl::Output* out = engine::pointer(x, y) ? client_.outputAt(x, y)
                                                 : (client_.outputs.empty() ? nullptr : client_.outputs[0].get());
        if (!out) return;
        out_ = out;
        createSurface();
        state_ = WAITING;
    }

    void close(bool thenQuit) override {
        quitAfter_ = quitAfter_ || thenQuit;
        if (state_ == CLOSING) return;
        if (state_ == HIDDEN) { if (quitAfter_ && onQuit_) onQuit_(); return; }
        if (state_ == WAITING || !page_.ui->animations) { hide(); return; }
        page_.ui->mouseLeave();
        page_.ui->escape();
        dragging_ = false;
        state_ = CLOSING;
        snapped_ = false;
        regionDirty_ = true;
    }

    void minimize() override { close(false); }  // a layer surface has nowhere to minimize to

    void toggleMaximize() override {
        if (state_ != SHOWN) return;
        maximized_ = !maximized_;
        layout();
        page_.ui->mouseLeave();
        regionDirty_ = true;
    }

    void refresh() override { lastFrame_ = 0; }

    int frame() override {
        if (state_ == HIDDEN) return -1;
        if (state_ == WAITING || !configured_) return 20;
        const double t = app::now();
        const bool active = state_ != SHOWN || inside_ || kbFocus_;
        const double gap = active ? 0.0 : 0.066;
        if (t - lastFrame_ < gap) return (int)((gap - (t - lastFrame_)) * 1000) + 1;
        if (active && !frameReady_ && t - lastCommit_ < 0.1) return 8;  // wait for the compositor
        if (repeatKey_ && t >= repeatAt_) {
            page_.ui->typed(repeatChar_);
            repeatAt_ = t + 1.0 / std::max(1, repeatRate_);
        }
        render();
        return state_ == HIDDEN ? -1 : (active ? 8 : 66);
    }

    void openFiles(const std::vector<std::string>& paths) override {
        open();
        page_.ui->dropped(paths);
    }
    void suspend() override {
        wasOpen_ = state_ != HIDDEN && state_ != CLOSING;
        if (wasOpen_) { hide(); client_.flush(); }
    }
    void resume() override {
        if (wasOpen_) { wasOpen_ = false; open(); }
    }

    void shutdown() override {
        if (surface_) destroySurface();
        if (kbd_) { wl_keyboard_release(kbd_); kbd_ = nullptr; }
        if (ptr_) { wl_pointer_release(ptr_); ptr_ = nullptr; }
        if (cursorDev_) { wp_cursor_shape_device_v1_destroy(cursorDev_); cursorDev_ = nullptr; }
        if (xkbState_) { xkb_state_unref(xkbState_); xkbState_ = nullptr; }
        if (keymap_) { xkb_keymap_unref(keymap_); keymap_ = nullptr; }
        if (xkb_) { xkb_context_unref(xkb_); xkb_ = nullptr; }
        state_ = HIDDEN;
    }

private:
    Host* host_ = nullptr;
    std::function<void()> onQuit_;
    wl::Client client_;
    Page page_;

    // seat
    wl_pointer* ptr_ = nullptr;
    wl_keyboard* kbd_ = nullptr;
    wp_cursor_shape_device_v1* cursorDev_ = nullptr;
    xkb_context* xkb_ = nullptr;
    xkb_keymap* keymap_ = nullptr;
    xkb_state* xkbState_ = nullptr;
    uint32_t enterSerial_ = 0;
    bool inside_ = false, kbFocus_ = false;
    double ptrX_ = 0, ptrY_ = 0;  // logical, relative to the surface
    int cursorShape_ = -1;
    uint32_t repeatKey_ = 0, repeatChar_ = 0;
    double repeatAt_ = 0;
    int repeatRate_ = 25, repeatDelay_ = 400;
    bool repeatOn_ = true;

    // surface
    wl::Output* out_ = nullptr;
    wl_surface* surface_ = nullptr;
    zwlr_layer_surface_v1* ls_ = nullptr;
    wp_viewport* viewport_ = nullptr;
    wp_fractional_scale_v1* fractional_ = nullptr;
    wl_callback* frameCb_ = nullptr;
    wl::ShmSurface shm_;
    wl::Rect committed_;
    bool configured_ = false, useFractional_ = false, fullDamage_ = true, regionDirty_ = true;
    bool frameReady_ = true;
    int lw_ = 0, lh_ = 0;
    double sc_ = 1;

    // window
    State state_ = HIDDEN;
    bool wasOpen_ = false;
    int pw_ = 0, ph_ = 0;     // surface size in device pixels
    int gW_ = 0, gH_ = 0;     // window size in device pixels
    int rx_ = 0, ry_ = 0;     // window position in device pixels
    float uiScale_ = 1, userScale_ = 1;
    bool maximized_ = false, placed_ = false, quitAfter_ = false, snapped_ = false, dragging_ = false;
    double dragPx_ = 0, dragPy_ = 0;
    int dragRx_ = 0, dragRy_ = 0;
    double start_ = 0, lastFrame_ = 0, lastCommit_ = 0;
    int restoreRx_ = 0, restoreRy_ = 0;

    // ---------------- surface lifetime ----------------

    static void onConfigure(void* d, zwlr_layer_surface_v1* ls, uint32_t serial, uint32_t w, uint32_t h) {
        WaylandWindow* self = (WaylandWindow*)d;
        zwlr_layer_surface_v1_ack_configure(ls, serial);
        self->lw_ = (int)w;
        self->lh_ = (int)h;
        self->configured_ = true;
        self->configured();
    }
    static void onClosed(void* d, zwlr_layer_surface_v1*) { ((WaylandWindow*)d)->hide(); }
    static void onScale(void* d, wp_fractional_scale_v1*, uint32_t s120) {
        WaylandWindow* self = (WaylandWindow*)d;
        if (s120 < 60 || s120 > 960) return;
        double sc = s120 / 120.0;
        if (sc != self->sc_) {
            self->sc_ = sc;
            if (self->configured_) self->configured();
        }
    }
    static void onFrame(void* d, wl_callback* cb, uint32_t) {
        WaylandWindow* self = (WaylandWindow*)d;
        wl_callback_destroy(cb);
        if (self->frameCb_ == cb) self->frameCb_ = nullptr;
        self->frameReady_ = true;
    }

    void createSurface() {
        surface_ = wl_compositor_create_surface(client_.compositor);
        useFractional_ = client_.fractional && client_.viewporter;
        sc_ = out_->intScale > 0 ? out_->intScale : 1;
        if (useFractional_) {
            viewport_ = wp_viewporter_get_viewport(client_.viewporter, surface_);
            fractional_ = wp_fractional_scale_manager_v1_get_fractional_scale(client_.fractional, surface_);
            static const wp_fractional_scale_v1_listener fl = {onScale};
            wp_fractional_scale_v1_add_listener(fractional_, &fl, this);
        }
        ls_ = zwlr_layer_shell_v1_get_layer_surface(client_.layerShell, surface_, out_->output,
                                                    ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
                                                    "cursor-trailblazer-window");
        static const zwlr_layer_surface_v1_listener ll = {onConfigure, onClosed};
        zwlr_layer_surface_v1_add_listener(ls_, &ll, this);
        zwlr_layer_surface_v1_set_anchor(ls_, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
                                                  ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
        zwlr_layer_surface_v1_set_exclusive_zone(ls_, 0);  // stay clear of panels
        zwlr_layer_surface_v1_set_keyboard_interactivity(
            ls_, zwlr_layer_shell_v1_get_version(client_.layerShell) >= 4
                     ? ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND
                     : ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE);
        zwlr_layer_surface_v1_set_size(ls_, 0, 0);
        wl_region* none = wl_compositor_create_region(client_.compositor);
        wl_surface_set_input_region(surface_, none);
        wl_region_destroy(none);
        wl_surface_commit(surface_);
        configured_ = false;
        committed_ = wl::Rect();
        fullDamage_ = true;
        regionDirty_ = true;
        frameReady_ = true;
    }

    void destroySurface() {
        if (frameCb_) { wl_callback_destroy(frameCb_); frameCb_ = nullptr; }
        if (ls_) zwlr_layer_surface_v1_destroy(ls_);
        if (fractional_) wp_fractional_scale_v1_destroy(fractional_);
        if (viewport_) wp_viewport_destroy(viewport_);
        if (surface_) wl_surface_destroy(surface_);
        ls_ = nullptr;
        fractional_ = nullptr;
        viewport_ = nullptr;
        surface_ = nullptr;
        configured_ = false;
        inside_ = kbFocus_ = false;
        shm_.destroy();
    }

    void hide() {
        if (surface_) destroySurface();
        state_ = HIDDEN;
        dragging_ = false;
        repeatKey_ = 0;
        if (quitAfter_ && onQuit_) onQuit_();
    }

    // The compositor told us the surface size (or the scale changed).
    void configured() {
        if (lw_ <= 0 || lh_ <= 0) { lw_ = out_->logicalW(); lh_ = out_->logicalH(); }
        const double sc = useFractional_ ? sc_ : (out_->intScale > 0 ? out_->intScale : 1);
        pw_ = (int)std::lround(lw_ * sc);
        ph_ = (int)std::lround(lh_ * sc);
        if (!shm_.resize(client_.shm, pw_, ph_)) { hide(); return; }
        fullDamage_ = true;
        committed_ = wl::Rect();
        layout();
        if (state_ == WAITING) {
            state_ = page_.ui->animations ? OPENING : SHOWN;
            snapped_ = false;
            start_ = app::now();
        }
        regionDirty_ = true;
        lastFrame_ = 0;
    }

    // ---------------- geometry ----------------

    void layout() {
        const double sc = useFractional_ ? sc_ : (out_ && out_->intScale > 0 ? out_->intScale : 1);
        if (maximized_) {
            gW_ = pw_;
            gH_ = ph_;
            uiScale_ = std::min(gW_ / ui::kWidth, gH_ / ui::kHeight);
            page_.ui->width = gW_ / uiScale_;
            page_.ui->height = gH_ / uiScale_;
            page_.ui->maximized = true;
            rx_ = ry_ = 0;
            return;
        }
        // 90% of a design pixel per logical pixel, and never bigger than the screen.
        uiScale_ = std::min({(float)(0.9 * sc) * userScale_, pw_ * 0.95f / ui::kWidth,
                             ph_ * 0.95f / ui::kHeight});
        gW_ = (int)std::lround(ui::kWidth * uiScale_);
        gH_ = (int)std::lround(ui::kHeight * uiScale_);
        page_.ui->width = ui::kWidth;
        page_.ui->height = ui::kHeight;
        page_.ui->maximized = false;
        if (!placed_) {
            rx_ = (pw_ - gW_) / 2;
            ry_ = (ph_ - gH_) / 2;
            placed_ = true;
        }
        rx_ = std::clamp(rx_, 0, std::max(0, pw_ - gW_));
        ry_ = std::clamp(ry_, 0, std::max(0, ph_ - gH_));
    }

    void toDesign(double lx, double ly, float& x, float& y) const {
        x = (float)((lx * sc() - rx_) / uiScale_);
        y = (float)((ly * sc() - ry_) / uiScale_);
    }
    double sc() const { return useFractional_ ? sc_ : (out_ && out_->intScale > 0 ? out_->intScale : 1); }

    // ---------------- drawing ----------------

    void updateInputRegion() {
        wl_region* r = wl_compositor_create_region(client_.compositor);
        if (state_ == SHOWN) {
            const double s = sc();
            int x = (int)std::floor(rx_ / s), y = (int)std::floor(ry_ / s);
            int w = (int)std::ceil(gW_ / s), h = (int)std::ceil(gH_ / s);
            wl_region_add(r, x, y, w, h);
        }
        wl_surface_set_input_region(surface_, r);
        wl_region_destroy(r);
        regionDirty_ = false;
    }

    void render() {
        wl::ShmSurface::Buf* buf = shm_.acquire();
        if (!buf) return;
        double t = app::now();
        lastFrame_ = t;
        const int stride = pw_;
        wl::Rect dirty;

        if (state_ == SHOWN) {
            page_.render(gW_, gH_, uiScale_, t);
            for (int y = 0; y < gH_; ++y)
                std::memcpy(buf->px + (size_t)(ry_ + y) * stride + rx_, page_.px.data() + (size_t)y * gW_,
                            (size_t)gW_ * 4);
            dirty = {rx_, ry_, rx_ + gW_, ry_ + gH_};
        } else {
            const bool opening = state_ == OPENING;
            if (!snapped_) {
                // The page is drawn once, then only moved and tilted: redrawing at
                // every step was too slow. Opening draws it as it will look on landing.
                page_.render(gW_, gH_, uiScale_, t + (opening ? kOpenTime : 0));
                snapped_ = true;
                start_ = t = app::now();
            }
            float u = (float)((t - start_) / (opening ? kOpenTime : kCloseTime));
            ui::Pose pose = ui::slidePose(u, opening);
            if (maximized_) pose = {std::max(pose.drop, 0.f), 0};  // tilted, it would show gaps
            const int cw = maximized_ ? gW_ : gW_ + (int)(gH_ * 0.14f) + 4;
            const int ch = maximized_ ? gH_ : gH_ + (int)(gW_ * 0.14f) + 4;
            const float travel = (float)(ry_ + gH_) + 100 * uiScale_;
            const float cx = rx_ + gW_ / 2.f, cy = ry_ + gH_ / 2.f - pose.drop * travel;
            const int left = rx_ - (cw - gW_) / 2;
            const int top = (int)std::floor(cy - ch / 2.f);
            // Keep to the surface: cut off at the top of the screen, never write outside.
            const int L = std::max(left, 0), R = std::min(left + cw, pw_);
            const int T = std::max(top, 0), B = std::min((int)std::ceil(cy + ch / 2.f), ph_);
            if (R > L && B > T) {
                ui::turnBlit(page_.px.data(), gW_, gH_, buf->px + (size_t)T * stride + L, stride, R - L,
                             B - T, cx - L, cy - T, pose.angle);
                dirty = {L, T, R, B};
            }
            if (u >= 1) {
                if (opening) {
                    state_ = SHOWN;
                    regionDirty_ = true;
                    lastFrame_ = 0;
                } else {
                    // Present one clear frame, then go away.
                    commit(buf, wl::Rect());
                    hide();
                    return;
                }
            }
        }
        commit(buf, dirty);
    }

    void commit(wl::ShmSurface::Buf* buf, const wl::Rect& dirty) {
        if (useFractional_ && viewport_) wp_viewport_set_destination(viewport_, lw_, lh_);
        else wl_surface_set_buffer_scale(surface_, (int32_t)sc());
        if (regionDirty_) updateInputRegion();
        wl::Rect damage = fullDamage_ ? wl::Rect{0, 0, pw_, ph_} : wl::Rect::unite(committed_, dirty);
        if (damage.empty()) damage = wl::Rect{0, 0, 1, 1};
        if (!frameCb_) {
            frameCb_ = wl_surface_frame(surface_);
            static const wl_callback_listener cl = {onFrame};
            wl_callback_add_listener(frameCb_, &cl, this);
            frameReady_ = false;
        }
        wl_surface_attach(surface_, buf->buffer, 0, 0);
        wl_surface_damage_buffer(surface_, damage.x0, damage.y0, damage.x1 - damage.x0, damage.y1 - damage.y0);
        wl_surface_commit(surface_);
        buf->busy = true;
        buf->dirty = dirty;
        committed_ = dirty;
        fullDamage_ = false;
        lastCommit_ = app::now();
    }

    // ---------------- seat ----------------

    // Devices come and go (a mouse unplugged, a new one plugged in): when the seat
    // loses a capability the old object is dead, so let go of it and make a new one
    // when the capability returns.
    void seatCaps(wl_seat* seat, uint32_t caps) {
        if (caps & WL_SEAT_CAPABILITY_POINTER) {
            if (!ptr_) {
                ptr_ = wl_seat_get_pointer(seat);
                static const wl_pointer_listener pl = {pEnter, pLeave, pMotion, pButton, pAxis,
                                                       pNop,   pNop2,  pNop3,   pNop4,  nullptr, nullptr};
                wl_pointer_add_listener(ptr_, &pl, this);
                if (client_.cursorShape) cursorDev_ = wp_cursor_shape_manager_v1_get_pointer(client_.cursorShape, ptr_);
            }
        } else if (ptr_) {
            if (cursorDev_) { wp_cursor_shape_device_v1_destroy(cursorDev_); cursorDev_ = nullptr; }
            wl_pointer_release(ptr_);
            ptr_ = nullptr;
            inside_ = dragging_ = false;
            cursorShape_ = -1;
            if (state_ == SHOWN) page_.ui->mouseLeave();
        }
        if (caps & WL_SEAT_CAPABILITY_KEYBOARD) {
            if (!kbd_) {
                kbd_ = wl_seat_get_keyboard(seat);
                static const wl_keyboard_listener kl = {kKeymap, kEnter, kLeave, kKey, kMods, kRepeat};
                wl_keyboard_add_listener(kbd_, &kl, this);
            }
        } else if (kbd_) {
            wl_keyboard_release(kbd_);
            kbd_ = nullptr;
            kbFocus_ = false;
            repeatKey_ = 0;
        }
    }

    static void pNop(void*, wl_pointer*) {}
    static void pNop2(void*, wl_pointer*, uint32_t) {}
    static void pNop3(void*, wl_pointer*, uint32_t, uint32_t) {}
    static void pNop4(void*, wl_pointer*, uint32_t, int32_t) {}

    void setShape(int shape) {
        if (!cursorDev_ || shape == cursorShape_) return;
        cursorShape_ = shape;
        wp_cursor_shape_device_v1_set_shape(cursorDev_, enterSerial_, (uint32_t)shape);
    }

    void moved() {
        if (state_ != SHOWN) return;
        if (dragging_) {
            rx_ = dragRx_ + (int)std::lround((ptrX_ - dragPx_) * sc());
            ry_ = dragRy_ + (int)std::lround((ptrY_ - dragPy_) * sc());
            rx_ = std::clamp(rx_, 0, std::max(0, pw_ - gW_));
            ry_ = std::clamp(ry_, 0, std::max(0, ph_ - gH_));
            regionDirty_ = true;
            return;
        }
        float x, y;
        toDesign(ptrX_, ptrY_, x, y);
        page_.ui->mouseMove(x, y, app::now());
        setShape(page_.ui->hitAt(x, y) ? WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER
                                       : WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
    }

    static void pEnter(void* d, wl_pointer*, uint32_t serial, wl_surface*, wl_fixed_t x, wl_fixed_t y) {
        WaylandWindow* s = (WaylandWindow*)d;
        s->enterSerial_ = serial;
        s->cursorShape_ = -1;
        s->inside_ = true;
        s->ptrX_ = wl_fixed_to_double(x);
        s->ptrY_ = wl_fixed_to_double(y);
        s->moved();
        s->setShape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
    }
    static void pLeave(void* d, wl_pointer*, uint32_t, wl_surface*) {
        WaylandWindow* s = (WaylandWindow*)d;
        s->inside_ = false;
        if (s->state_ == SHOWN && !s->dragging_) s->page_.ui->mouseLeave();
    }
    static void pMotion(void* d, wl_pointer*, uint32_t, wl_fixed_t x, wl_fixed_t y) {
        WaylandWindow* s = (WaylandWindow*)d;
        s->ptrX_ = wl_fixed_to_double(x);
        s->ptrY_ = wl_fixed_to_double(y);
        s->moved();
    }
    static void pButton(void* d, wl_pointer*, uint32_t, uint32_t, uint32_t button, uint32_t state) {
        WaylandWindow* s = (WaylandWindow*)d;
        if (s->state_ != SHOWN || button != BTN_LEFT) return;
        float x, y;
        s->toDesign(s->ptrX_, s->ptrY_, x, y);
        if (state == WL_POINTER_BUTTON_STATE_PRESSED) {
            if (!s->maximized_ && !s->page_.ui->hitAt(x, y)) {  // empty space drags the window
                s->dragging_ = true;
                s->dragPx_ = s->ptrX_;
                s->dragPy_ = s->ptrY_;
                s->dragRx_ = s->rx_;
                s->dragRy_ = s->ry_;
                return;
            }
            s->page_.ui->mouseDown(x, y, app::now());
        } else {
            if (s->dragging_) { s->dragging_ = false; return; }
            s->page_.ui->mouseUp(x, y, app::now());
        }
    }
    static void pAxis(void* d, wl_pointer*, uint32_t, uint32_t, wl_fixed_t value) {
        WaylandWindow* s = (WaylandWindow*)d;
        if (s->state_ != SHOWN) return;
        // One wheel notch is 15 units; the original scrolls one card (139) per notch.
        s->page_.ui->wheel((float)(wl_fixed_to_double(value) / 15.0 * 139.0));
    }

    static void kKeymap(void* d, wl_keyboard*, uint32_t format, int32_t fd, uint32_t size) {
        WaylandWindow* s = (WaylandWindow*)d;
        if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && s->xkb_) {
            void* map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
            if (map != MAP_FAILED) {
                xkb_keymap* km = xkb_keymap_new_from_string(s->xkb_, (const char*)map, XKB_KEYMAP_FORMAT_TEXT_V1,
                                                           XKB_KEYMAP_COMPILE_NO_FLAGS);
                munmap(map, size);
                if (km) {
                    if (s->xkbState_) xkb_state_unref(s->xkbState_);
                    if (s->keymap_) xkb_keymap_unref(s->keymap_);
                    s->keymap_ = km;
                    s->xkbState_ = xkb_state_new(km);
                }
            }
        }
        ::close(fd);
    }
    static void kEnter(void* d, wl_keyboard*, uint32_t, wl_surface*, wl_array*) {
        ((WaylandWindow*)d)->kbFocus_ = true;
    }
    static void kLeave(void* d, wl_keyboard*, uint32_t, wl_surface*) {
        WaylandWindow* s = (WaylandWindow*)d;
        s->kbFocus_ = false;
        s->repeatKey_ = 0;
    }
    static void kKey(void* d, wl_keyboard*, uint32_t, uint32_t, uint32_t key, uint32_t state) {
        WaylandWindow* s = (WaylandWindow*)d;
        if (!s->xkbState_ || s->state_ != SHOWN) return;
        if (state != WL_KEYBOARD_KEY_STATE_PRESSED) {
            if (s->repeatKey_ == key) s->repeatKey_ = 0;
            return;
        }
        const xkb_keycode_t code = key + 8;
        const xkb_keysym_t sym = xkb_state_key_get_one_sym(s->xkbState_, code);
        if (sym == XKB_KEY_Escape) { s->page_.ui->escape(); return; }
        if (xkb_state_mod_name_is_active(s->xkbState_, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0) return;
        unsigned ch = 0;
        if (sym == XKB_KEY_BackSpace) {
            ch = 8;
        } else {
            char text[16] = {};
            if (xkb_state_key_get_utf8(s->xkbState_, code, text, sizeof text) > 0) ch = firstCodepoint(text);
        }
        if (!ch) return;
        s->page_.ui->typed(ch);
        if (!s->repeatOn_) return;
        s->repeatKey_ = key;
        s->repeatChar_ = ch;
        s->repeatAt_ = app::now() + s->repeatDelay_ / 1000.0;
    }
    static void kMods(void* d, wl_keyboard*, uint32_t, uint32_t depressed, uint32_t latched, uint32_t locked,
                      uint32_t group) {
        WaylandWindow* s = (WaylandWindow*)d;
        if (s->xkbState_) xkb_state_update_mask(s->xkbState_, depressed, latched, locked, 0, 0, group);
    }
    static void kRepeat(void* d, wl_keyboard*, int32_t rate, int32_t delay) {
        WaylandWindow* s = (WaylandWindow*)d;
        s->repeatOn_ = rate > 0;
        s->repeatRate_ = rate > 0 ? rate : 25;
        s->repeatDelay_ = delay > 0 ? delay : 400;
        if (rate == 0) s->repeatKey_ = 0;
    }
};

}  // namespace

std::unique_ptr<Backend> makeWaylandWindow() { return std::make_unique<WaylandWindow>(); }

}  // namespace window
