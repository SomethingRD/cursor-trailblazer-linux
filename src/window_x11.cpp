// The app window on X11 (and GNOME or KDE through XWayland): a normal, undecorated
// window with a transparent background. A fixed-size hint makes tiling window
// managers float it. It fades in and out; the slide of the Wayland version needs
// room outside the window that a managed X11 window doesn't have.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstring>
#include "window.h"
#include "window_common.h"

namespace window {
namespace {

enum State { HIDDEN, OPENING, SHOWN, CLOSING };
constexpr double kFade = 0.18;

class X11Window : public Backend {
public:
    ~X11Window() override { shutdown(); }

    bool init(Host& host, std::function<void()> onQuit, std::string& why) override {
        host_ = &host;
        onQuit_ = std::move(onQuit);
        dpy_ = XOpenDisplay(nullptr);
        if (!dpy_) { why = "cannot open the X display"; return false; }
        screen_ = DefaultScreen(dpy_);
        root_ = RootWindow(dpy_, screen_);
        page_.init(host);

        Visual* visual = DefaultVisual(dpy_, screen_);
        depth_ = DefaultDepth(dpy_, screen_);
        XVisualInfo vi;
        if (XMatchVisualInfo(dpy_, screen_, 32, TrueColor, &vi)) {  // transparent corners need ARGB
            visual = vi.visual;
            depth_ = 32;
        }
        visual_ = visual;
        cmap_ = XCreateColormap(dpy_, root_, visual_, AllocNone);

        float dpiScale = 1.f;
        if (char* rm = XResourceManagerString(dpy_))
            if (const char* p = std::strstr(rm, "Xft.dpi:")) {
                float dpi = (float)std::atof(p + 8);
                if (dpi >= 48 && dpi <= 384) dpiScale = dpi / 96.f;
            }
        std::string s = app::env("CURSOR_TRAILBLAZER_UI_SCALE");
        if (!s.empty()) dpiScale *= std::clamp((float)std::atof(s.c_str()), 0.3f, 4.f);
        const int sw = DisplayWidth(dpy_, screen_), sh = DisplayHeight(dpy_, screen_);
        normalScale_ = std::min({dpiScale * 0.9f, sw * 0.95f / ui::kWidth, sh * 0.95f / ui::kHeight});
        normalSize();

        XSetWindowAttributes a{};
        a.colormap = cmap_;
        a.background_pixel = 0;
        a.border_pixel = 0;
        a.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                       LeaveWindowMask | KeyPressMask | KeyReleaseMask | StructureNotifyMask |
                       FocusChangeMask;
        win_ = XCreateWindow(dpy_, root_, 0, 0, (unsigned)gW_, (unsigned)gH_, 0, depth_, InputOutput, visual_,
                             CWColormap | CWBackPixel | CWBorderPixel | CWEventMask, &a);
        if (!win_) { why = "cannot create a window"; return false; }

        const char* title = "Cursor Trailblazer";
        XStoreName(dpy_, win_, title);
        Atom utf8 = XInternAtom(dpy_, "UTF8_STRING", False);
        XChangeProperty(dpy_, win_, XInternAtom(dpy_, "_NET_WM_NAME", False), utf8, 8, PropModeReplace,
                        (const unsigned char*)title, (int)std::strlen(title));
        XClassHint ch{(char*)"cursor-trailblazer", (char*)"cursor-trailblazer"};
        XSetClassHint(dpy_, win_, &ch);
        wmDelete_ = XInternAtom(dpy_, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(dpy_, win_, &wmDelete_, 1);
        // No title bar or border: the app draws its own.
        struct { unsigned long flags, functions, decorations; long input; unsigned long status; } motif = {2, 0, 0, 0, 0};
        Atom mh = XInternAtom(dpy_, "_MOTIF_WM_HINTS", False);
        XChangeProperty(dpy_, win_, mh, mh, 32, PropModeReplace, (unsigned char*)&motif, 5);
        gc_ = XCreateGC(dpy_, win_, 0, nullptr);

        if (XSetLocaleModifiers("")) xim_ = XOpenIM(dpy_, nullptr, nullptr, nullptr);
        if (xim_)
            xic_ = XCreateIC(xim_, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, win_,
                             XNFocusWindow, win_, nullptr);
        setFixed(true);
        return true;
    }

    const char* name() const override { return "x11"; }
    int fd() const override { return dpy_ ? ConnectionNumber(dpy_) : -1; }

    void open() override {
        quitAfter_ = false;
        if (state_ == SHOWN || state_ == OPENING) {
            raise();
            return;
        }
        if (state_ == CLOSING) { state_ = OPENING; start_ = app::now(); return; }
        if (!maximized_) {
            normalSize();
            XResizeWindow(dpy_, win_, (unsigned)gW_, (unsigned)gH_);
            setFixed(true);
        }
        if (!placed_) {  // centre it once; after that the window manager remembers
            XMoveWindow(dpy_, win_, (DisplayWidth(dpy_, screen_) - gW_) / 2, (DisplayHeight(dpy_, screen_) - gH_) / 2);
            placed_ = true;
        }
        iconic_ = false;
        XMapRaised(dpy_, win_);
        raise();
        state_ = page_.ui->animations ? OPENING : SHOWN;
        start_ = app::now();
        lastFrame_ = 0;
    }

    void close(bool thenQuit) override {
        quitAfter_ = quitAfter_ || thenQuit;
        if (state_ == CLOSING) return;
        if (state_ == HIDDEN) { if (quitAfter_ && onQuit_) onQuit_(); return; }
        if (!page_.ui->animations || iconic_) { hide(); return; }
        page_.ui->mouseLeave();
        page_.ui->escape();
        state_ = CLOSING;
        start_ = app::now();
    }

    void minimize() override {
        if (state_ == HIDDEN) return;
        XIconifyWindow(dpy_, win_, screen_);
        XFlush(dpy_);
    }

    void toggleMaximize() override {
        if (state_ != SHOWN) return;
        setFixed(false);  // a fixed-size window can't be maximized
        sendState(2 /* toggle */, "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_MAXIMIZED_VERT");
        page_.ui->mouseLeave();
    }

    void refresh() override { lastFrame_ = 0; }

    bool pump() override {
        while (XPending(dpy_)) {
            XEvent e;
            XNextEvent(dpy_, &e);
            if (XFilterEvent(&e, None)) continue;
            handle(e);
        }
        return true;
    }

    int frame() override {
        if (state_ == HIDDEN || iconic_) return -1;
        const double t = app::now();
        const bool active = state_ != SHOWN || hover_ || focused_;
        const double gap = active ? 1.0 / 60 : 1.0 / 15;
        if (t - lastFrame_ < gap) return (int)((gap - (t - lastFrame_)) * 1000) + 1;
        render(t);
        return state_ == HIDDEN ? -1 : (int)(gap * 1000);
    }

    void openFiles(const std::vector<std::string>& paths) override {
        open();
        page_.ui->dropped(paths);
    }

    void shutdown() override {
        if (!dpy_) return;
        if (image_) { image_->data = nullptr; XDestroyImage(image_); image_ = nullptr; }
        if (xic_) XDestroyIC(xic_);
        if (xim_) XCloseIM(xim_);
        if (gc_) XFreeGC(dpy_, gc_);
        if (win_) XDestroyWindow(dpy_, win_);
        XCloseDisplay(dpy_);
        dpy_ = nullptr;
        win_ = 0;
        xic_ = nullptr;
        xim_ = nullptr;
        gc_ = nullptr;
    }

private:
    Host* host_ = nullptr;
    std::function<void()> onQuit_;
    Page page_;
    Display* dpy_ = nullptr;
    int screen_ = 0, depth_ = 24;
    Window root_ = 0, win_ = 0;
    Visual* visual_ = nullptr;
    Colormap cmap_ = 0;
    GC gc_ = nullptr;
    XImage* image_ = nullptr;
    XIM xim_ = nullptr;
    XIC xic_ = nullptr;
    Atom wmDelete_ = 0;
    State state_ = HIDDEN;
    int gW_ = 0, gH_ = 0;
    float uiScale_ = 1, normalScale_ = 1;
    bool maximized_ = false, placed_ = false, quitAfter_ = false, iconic_ = false;
    bool hover_ = false, focused_ = false;
    double start_ = 0, lastFrame_ = 0;

    void normalSize() {
        uiScale_ = normalScale_;
        gW_ = (int)std::lround(ui::kWidth * uiScale_);
        gH_ = (int)std::lround(ui::kHeight * uiScale_);
        page_.ui->width = ui::kWidth;
        page_.ui->height = ui::kHeight;
        page_.ui->maximized = false;
    }

    // The window grew or shrank (maximized, or back again): draw at the new size.
    void resized(int w, int h) {
        if (w == gW_ && h == gH_) return;
        if (w == (int)std::lround(ui::kWidth * normalScale_) && h == (int)std::lround(ui::kHeight * normalScale_)) {
            maximized_ = false;
            normalSize();
            setFixed(true);
            return;
        }
        maximized_ = true;
        gW_ = w;
        gH_ = h;
        uiScale_ = std::min(gW_ / ui::kWidth, gH_ / ui::kHeight);
        page_.ui->width = gW_ / uiScale_;
        page_.ui->height = gH_ / uiScale_;
        page_.ui->maximized = true;
    }

    void setFixed(bool fixed) {
        XSizeHints h{};
        h.flags = PPosition | USPosition;
        if (fixed) {
            h.flags |= PMinSize | PMaxSize;
            h.min_width = h.max_width = gW_;
            h.min_height = h.max_height = gH_;
        } else {
            h.flags |= PMinSize | PMaxSize;
            h.min_width = 320;
            h.min_height = 200;
            h.max_width = DisplayWidth(dpy_, screen_);
            h.max_height = DisplayHeight(dpy_, screen_);
        }
        XSetWMNormalHints(dpy_, win_, &h);
    }

    void sendState(long action, const char* a, const char* b) {
        XEvent e{};
        e.xclient.type = ClientMessage;
        e.xclient.window = win_;
        e.xclient.message_type = XInternAtom(dpy_, "_NET_WM_STATE", False);
        e.xclient.format = 32;
        e.xclient.data.l[0] = action;
        e.xclient.data.l[1] = (long)XInternAtom(dpy_, a, False);
        e.xclient.data.l[2] = b ? (long)XInternAtom(dpy_, b, False) : 0;
        e.xclient.data.l[3] = 1;
        XSendEvent(dpy_, root_, False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
        XFlush(dpy_);
    }

    void raise() {
        XEvent e{};
        e.xclient.type = ClientMessage;
        e.xclient.window = win_;
        e.xclient.message_type = XInternAtom(dpy_, "_NET_ACTIVE_WINDOW", False);
        e.xclient.format = 32;
        e.xclient.data.l[0] = 1;
        XSendEvent(dpy_, root_, False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
        XFlush(dpy_);
    }

    void hide() {
        XUnmapWindow(dpy_, win_);
        XFlush(dpy_);
        state_ = HIDDEN;
        if (quitAfter_ && onQuit_) onQuit_();
    }

    void render(double t) {
        lastFrame_ = t;
        page_.render(gW_, gH_, uiScale_, t);
        float f = 1.f;
        if (state_ == OPENING || state_ == CLOSING) {
            float u = (float)std::clamp((t - start_) / kFade, 0.0, 1.0);
            f = state_ == OPENING ? u : 1 - u;
            const uint32_t k = (uint32_t)(f * 256);  // premultiplied: every channel scales
            for (uint32_t& v : page_.px)
                v = (((v & 0x00FF00FF) * k >> 8) & 0x00FF00FF) | (((v >> 8 & 0x00FF00FF) * k) & 0xFF00FF00);
            if (u >= 1) {
                if (state_ == OPENING) state_ = SHOWN;
                else { hide(); return; }
            }
        }
        if (!image_ || image_->width != gW_ || image_->height != gH_) {
            if (image_) { image_->data = nullptr; XDestroyImage(image_); }
            image_ = XCreateImage(dpy_, visual_, (unsigned)depth_, ZPixmap, 0, (char*)page_.px.data(),
                                  (unsigned)gW_, (unsigned)gH_, 32, gW_ * 4);
        } else {
            image_->data = (char*)page_.px.data();  // the vector may have been reallocated
        }
        if (!image_) return;
        XPutImage(dpy_, win_, gc_, image_, 0, 0, 0, 0, (unsigned)gW_, (unsigned)gH_);
        XFlush(dpy_);
    }

    void design(int px, int py, float& x, float& y) const {
        x = px / uiScale_;
        y = py / uiScale_;
    }

    void handle(XEvent& e) {
        float x, y;
        const bool live = state_ == SHOWN;
        switch (e.type) {
        case ConfigureNotify:
            if (e.xconfigure.window == win_ && state_ != HIDDEN) resized(e.xconfigure.width, e.xconfigure.height);
            break;
        case UnmapNotify: if (e.xunmap.window == win_) iconic_ = state_ != HIDDEN; break;
        case MapNotify: if (e.xmap.window == win_) { iconic_ = false; lastFrame_ = 0; } break;
        case FocusIn: focused_ = true; break;
        case FocusOut: focused_ = false; break;
        case MotionNotify:
            hover_ = true;
            if (!live) break;
            design(e.xmotion.x, e.xmotion.y, x, y);
            page_.ui->mouseMove(x, y, app::now());
            setCursor(page_.ui->hitAt(x, y) != 0);
            break;
        case LeaveNotify:
            hover_ = false;
            if (live) page_.ui->mouseLeave();
            break;
        case ButtonPress:
            if (!live) break;
            if (e.xbutton.button == 1) {
                design(e.xbutton.x, e.xbutton.y, x, y);
                if (!maximized_ && !page_.ui->hitAt(x, y)) {  // empty space drags the window
                    startMove(e.xbutton);
                    break;
                }
                page_.ui->mouseDown(x, y, app::now());
            } else if (e.xbutton.button == 4 || e.xbutton.button == 6) {
                page_.ui->wheel(-139.f);
            } else if (e.xbutton.button == 5 || e.xbutton.button == 7) {
                page_.ui->wheel(139.f);
            }
            break;
        case ButtonRelease:
            if (live && e.xbutton.button == 1) {
                design(e.xbutton.x, e.xbutton.y, x, y);
                page_.ui->mouseUp(x, y, app::now());
            }
            break;
        case KeyPress:
            if (live) key(e.xkey);
            break;
        case ClientMessage:
            if ((Atom)e.xclient.data.l[0] == wmDelete_) host_->closeWindow();
            break;
        }
    }

    void setCursor(bool hand) {
        static bool last = false, known = false;
        if (known && last == hand) return;
        known = true;
        last = hand;
        Cursor c = XCreateFontCursor(dpy_, hand ? 60 /* XC_hand2 */ : 68 /* XC_left_ptr */);
        XDefineCursor(dpy_, win_, c);
        XFreeCursor(dpy_, c);
    }

    void startMove(const XButtonEvent& b) {
        XUngrabPointer(dpy_, CurrentTime);
        XEvent e{};
        e.xclient.type = ClientMessage;
        e.xclient.window = win_;
        e.xclient.message_type = XInternAtom(dpy_, "_NET_WM_MOVERESIZE", False);
        e.xclient.format = 32;
        e.xclient.data.l[0] = b.x_root;
        e.xclient.data.l[1] = b.y_root;
        e.xclient.data.l[2] = 8;  // _NET_WM_MOVERESIZE_MOVE
        e.xclient.data.l[3] = 1;  // the left button
        e.xclient.data.l[4] = 1;  // from an application
        XSendEvent(dpy_, root_, False, SubstructureRedirectMask | SubstructureNotifyMask, &e);
        XFlush(dpy_);
    }

    void key(XKeyEvent& k) {
        KeySym sym = NoSymbol;
        char text[32] = {};
        int n = 0;
        if (xic_) {
            Status st;
            n = Xutf8LookupString(xic_, &k, text, (int)sizeof text - 1, &sym, &st);
            if (st == XBufferOverflow || st == XLookupNone) n = 0;
        } else {
            n = XLookupString(&k, text, (int)sizeof text - 1, &sym, nullptr);
        }
        if (sym == XK_Escape) { page_.ui->escape(); return; }
        if (k.state & ControlMask) return;
        unsigned ch = 0;
        if (sym == XK_BackSpace) ch = 8;
        else if (n > 0) { text[n] = 0; ch = firstCodepoint(text); }
        if (ch) page_.ui->typed(ch);  // the X server repeats held keys itself
    }
};

}  // namespace

std::unique_ptr<Backend> makeX11Window() { return std::make_unique<X11Window>(); }

}  // namespace window
