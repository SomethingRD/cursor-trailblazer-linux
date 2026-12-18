// The app window: layout, animations and input, in a 1280 x 700 design space.
// Portable C++; drawing goes through Gfx, which each platform implements.
// The screens themselves are in screens_home.h and screens_editor.h.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include <cctype>
#include <chrono>
#include <functional>
#include <utility>
#include "icons.h"
#include "model.h"

namespace ui {

constexpr float kWidth = 1280, kHeight = 700, kRadius = 46;

struct Pt { float x, y; };
struct Color { int r, g, b; float a = 1; };
inline Color fade(Color c, float a) { c.a *= a; return c; }

struct Gfx {
    virtual ~Gfx() = default;
    virtual void save() = 0;
    virtual void restore() = 0;
    virtual void translate(float x, float y) = 0;
    virtual void scale(float s) = 0;
    virtual void rotate(float degrees) = 0;
    virtual void clip(float x, float y, float w, float h, float r) = 0;  // until restore()
    virtual void fillPoly(const Pt* p, int n, Color c) = 0;
    virtual void fillShape(const std::vector<std::vector<Pt>>& parts, Color c) = 0;  // even-odd
    virtual void gradient(float x, float y, float w, float h, Color left, Color right) = 0;
    virtual void line(const Pt* p, int n, float width, Color c, bool closed) = 0;
    // y is the top of the line box. The baseline sits 0.935 x size below it
    // (Rubik's own ascent), whatever the platform's font metrics say.
    virtual void text(float x, float y, const char* utf8, float size, int weight, Color c) = 0;
    virtual float textWidth(const char* utf8, float size, int weight) = 0;
    // Everything drawn between the two is composited at once with this opacity.
    virtual void beginGroup() = 0;
    virtual void endGroup(float alpha) = 0;
    // Premultiplied BGRA pixels stretched into the rectangle.
    virtual void image(const uint32_t* px, int pw, int ph, float x, float y, float w, float h,
                       float alpha) = 0;
};

inline std::vector<Pt> roundRect(float x, float y, float w, float h, float r) {
    std::vector<Pt> p;
    r = std::max(0.f, std::min(r, std::min(w, h) / 2));
    const float cx[4] = {x + w - r, x + w - r, x + r, x + r};
    const float cy[4] = {y + r, y + h - r, y + h - r, y + r};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i <= 10; ++i) {
            float a = (c * 90 - 90 + i * 9) * 3.14159265f / 180;
            p.push_back({cx[c] + r * std::cos(a), cy[c] + r * std::sin(a)});
        }
    return p;
}

enum Ease { EASE_OUT, EASE_BACK };

struct Tween {
    float from = 0, to = 0;
    double start = 0, dur = 0;
    Ease ease = EASE_OUT;
    bool used = false;

    float value(double t) const {
        if (dur <= 0) return to;
        float u = (float)std::clamp((t - start) / dur, 0.0, 1.0);
        float e = 1 - (1 - u) * (1 - u) * (1 - u);
        if (ease == EASE_BACK) {
            float v = u - 1;
            e = 1 + 2.4f * v * v * v + 1.4f * v * v;
        }
        return from + (to - from) * e;
    }
    float go(float target, double t, double d, Ease how = EASE_OUT) {
        if (!used) { from = to = target; used = true; dur = 0; }
        else if (target != to) { from = value(t); to = target; start = t; dur = d; ease = how; }
        return value(t);
    }
    bool moving(double t) const { return dur > 0 && t - start < dur; }
};

// Every clickable thing has an id: its kind, plus a number.
enum Kind {
    NONE, PAUSE, EXIT, LEN, SIZE_, DOT, CARD, MORE, MINE, MINEMORE, BACKBTN, USE, BIG, SEARCH, GEAR,
    SET_CLOSE, SCRIM, PANEL, STARTUP, TOTRAY, MIN, MAXBTN, CLOSE, BANNER, WSCARD, IMPORT, FIRST,
    SELECT, PACK, EDIT, EXPORTONE, DELETEONE, CANCELLOAD, DISCARD, SAVE, TAB, EXPORTBTN, CHECK,
    UPLOAD, DROPIMG, PARAM, SPINMODE, SHAPEBTN, TWOTONE, PARTICLESON, PTAB, FIELD, ROW, FILTER,
    DIALOGBTN, DIALOGSCRIM,
    FCARD, FMORE, FMINE, FMINEMORE, STARB, STARU, FSTARB, FSTARU, VIEWALL, TRAILMODE, SOURCE, BURSTSW,
    BURSTTAB, SEARCHBTN, VALUE
};
// How a slider's number is shown (and typed): the stored value times a scale, then a unit.
enum Format { AS_TIMES, AS_PERCENT, AS_SECONDS, AS_DEGREES, AS_SPEED };
// Built-in cards: 0-5 are colors, 6-7 are styles.
inline int hid(Kind k, int i = 0) { return k * 1000 + i; }

struct Item { const char* name; const char* desc; };
const Item kItems[8] = {
    {"Cyan", "Cool cyan, like a comet with good manners."},
    {"Pink", "Bubblegum speed. Sweet, but fast."},
    {"Gold", "For cursors that only fly first class."},
    {"Purple", "A little bit of magic in every flick."},
    {"Green", "Fresh, zippy and slightly radioactive."},
    {"Rainbow", "Why pick one color when you can have them all?"},
    {"Glow Ribbon", "One smooth streak of light that follows you around."},
    {"Classic Dots", "The rhythm-game classic: a neat line of fading dots."}};

const Color WHITE{255, 255, 255}, BG{19, 16, 29}, BOX{37, 34, 64}, EDGE{61, 53, 104},
    DIM{86, 75, 145}, PURPLE{88, 80, 154}, LILAC{106, 96, 184}, CYAN{174, 232, 255}, DARK{19, 16, 29},
    KNOB{51, 82, 95}, OFFTAB{24, 21, 42}, LINE{26, 22, 48}, RED{255, 140, 140}, GOLD{255, 217, 138},
    GREEN{120, 255, 130}, FAINT{155, 148, 196}, DIVIDER{23, 21, 41};

// Opening and closing: the window drops in from the top of the screen with a
// slight tilt, and leaves the same way. u runs from 0 to 1.
struct Pose {
    float drop;   // fraction of the travel still above the resting place
    float angle;  // degrees
};
inline Pose slidePose(float u, bool opening) {
    u = std::clamp(u, 0.f, 1.f);
    float shown;
    if (opening) {
        float v = u - 1;  // ease out, settling with a tiny overshoot
        shown = 1 + 1.9f * v * v * v + 0.9f * v * v;
    } else {
        shown = 1 - u * u * u;
    }
    return {1 - shown, -8.f * (1 - shown)};
}

// Copies a premultiplied image into dst, turned clockwise by deg degrees, with
// its centre at (cx, cy). Everything around it is cleared. Used for the slide,
// because turning a whole window with GDI+ is too slow to animate.
inline void turnBlit(const uint32_t* src, int sw, int sh, uint32_t* dst, int stride,
                     int dw, int dh, float cx, float cy, float deg) {
    if (deg == 0) {  // no tilt: a straight copy, to the nearest pixel
        const int left = (int)std::lround(cx - sw / 2.f), top = (int)std::lround(cy - sh / 2.f);
        const int from = std::max(0, left), to = std::min(dw, left + sw);
        for (int y = 0; y < dh; ++y) {
            uint32_t* out = dst + (size_t)y * stride;
            std::memset(out, 0, (size_t)dw * 4);
            if (y >= top && y < top + sh && to > from)
                std::memcpy(out + from, src + (size_t)(y - top) * sw + (from - left),
                            (size_t)(to - from) * 4);
        }
        return;
    }
    const float rad = deg * 3.14159265f / 180, c = std::cos(rad), s = std::sin(rad);
    const int du = (int)std::lround(c * 65536), dv = (int)std::lround(-s * 65536);
    auto at = [&](int x, int y) -> uint32_t {
        return x >= 0 && y >= 0 && x < sw && y < sh ? src[(size_t)y * sw + x] : 0;
    };
    auto mix = [](uint32_t a, uint32_t b, uint32_t w) {  // w runs from 0 to 256
        uint32_t rb = ((a & 0x00ff00ff) * (256 - w) + (b & 0x00ff00ff) * w) >> 8;
        uint32_t ag = ((a >> 8) & 0x00ff00ff) * (256 - w) + ((b >> 8) & 0x00ff00ff) * w;
        return (rb & 0x00ff00ff) | (ag & 0xff00ff00);
    };
    for (int y = 0; y < dh; ++y) {
        const float dx = 0.5f - cx, dy = y + 0.5f - cy;
        int u = (int)std::lround((c * dx + s * dy + sw / 2.f - 0.5f) * 65536);
        int v = (int)std::lround((-s * dx + c * dy + sh / 2.f - 0.5f) * 65536);
        uint32_t* out = dst + (size_t)y * stride;
        for (int x = 0; x < dw; ++x, u += du, v += dv) {
            const int px = u >> 16, py = v >> 16;
            const uint32_t fx = u >> 8 & 255, fy = v >> 8 & 255;
            if (px >= 0 && py >= 0 && px < sw - 1 && py < sh - 1) {
                const uint32_t* p = src + (size_t)py * sw + px;
                const uint32_t a = p[0], b = p[1], d = p[sw], e = p[sw + 1];
                out[x] = a == b && a == d && a == e ? a  // flat colour, most of the window
                                                    : mix(mix(a, b, fx), mix(d, e, fx), fy);
            } else if (px < -1 || py < -1 || px >= sw || py >= sh) {
                out[x] = 0;
            } else {  // the edge, blended with nothing so it stays smooth
                out[x] = mix(mix(at(px, py), at(px + 1, py), fx),
                             mix(at(px, py + 1), at(px + 1, py + 1), fx), fy);
            }
        }
    }
}

// A right-angled route that wanders leftwards, for the Workshop backgrounds.
struct Pipe {
    std::vector<Pt> p;
    float length = 0;
    float w = 0, h = 0;  // the area it was made for
};

// One installed cursor crossing a panel along a route.
struct Roamer {
    Pipe route;
    fx::Look look;
    fx::Particles sparks;
    double start = 0;
    float duration = 1;
    float last[2] = {-1, -1};
    int pick = -1;  // 0-7 built-in, 8 and up a creation
    bool ready = false;
};

class Ui {
public:
    bool animations = true;  // off when Windows animations are turned off
    bool maximized = false;  // square corners and a "back to window" button
    float width = kWidth, height = kHeight;  // the window's size; larger when maximized

    static constexpr double kSubtitleTime = 1.5, kMoveTime = 0.3;

    explicit Ui(Host& host) : host_(host) {}

    // --- input, in design coordinates ---
    int hitAt(float x, float y) const {
        for (int i = (int)hits_.size() - 1; i >= 0; --i) {
            const Hit& h = hits_[i];
            if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return h.id;
        }
        return 0;
    }
    void mouseMove(float x, float y, double t) {
        mx_ = x; my_ = y;
        hover_ = hitAt(x, y);
        if (drag_) slide(x);
        if (hover_ == hid(BIG)) {
            trail_.push_back({x, y, t});
            if (trail_.size() > 200) trail_.erase(trail_.begin());
        }
    }
    void mouseLeave() { hover_ = 0; mx_ = my_ = -1; }
    void mouseDown(float x, float y, double t) {
        mouseMove(x, y, t);
        down_ = hover_;
        const int k = down_ / 1000;
        if (focus_ == F_NUMBER && k != VALUE) commitNumber();
        if (focus_ == F_SEARCH && k != SEARCH) focus_ = F_NONE;
        if (focus_ >= F_NAME && focus_ != F_NUMBER && k != FIELD) focus_ = F_NONE;
        if (k == LEN || k == SIZE_ || k == PARAM) { drag_ = down_; slide(x); }
    }
    void mouseUp(float x, float y, double t) {
        mouseMove(x, y, t);
        if (drag_) { drag_ = 0; down_ = 0; return; }
        if (moving_) { down_ = 0; return; }  // the screen is still arriving
        const int id = hitAt(x, y);
        down_ = down_ == id ? id : 0;
        if (down_) click(id, t);
        down_ = 0;
    }
    // Positive scrolls down, or towards later cards when `sideways`.
    void wheel(float amount, bool sideways = false) {
        if (dialog_ != D_NONE) return;
        if (view_ == HOME) {
            if (sideways) {
                for (int row = 0; row < 4; ++row)
                    if (my_ >= rowTop_[row] && my_ < rowTop_[row] + 130)
                        rowScroll_[row] = std::clamp(rowScroll_[row] + amount, 0.f, rowMax_[row]);
            } else if (mx_ > 372) {
                scrollGoal_ = std::clamp(scrollGoal_ + amount, 0.f, scrollMax_);
            }
        } else if (view_ == LISTING) {
            if (mx_ > 372) listGoal_ = std::clamp(listGoal_ + amount, 0.f, listMax_);
        } else if (view_ == EDITOR && tab_ == wk::TAB_CHECK) {
            listScroll_ = std::max(0.f, listScroll_ + amount);
        } else if (view_ == EDITOR && tab_ == wk::TAB_META) {
            descScroll_ = std::max(0.f, descScroll_ + amount / 3);
        }
    }
    // One UTF-16 code unit, as Windows delivers typed text.
    void typed(unsigned ch) {
        if (focus_ == F_NONE) return;
        if (focus_ == F_NUMBER) { typedNumber(ch); return; }
        if (ch >= 0xD800 && ch < 0xDC00) { high_ = ch; return; }
        if (ch >= 0xDC00 && ch < 0xE000) {
            if (!high_) return;
            ch = 0x10000 + ((high_ - 0xD800) << 10) + (ch - 0xDC00);
        }
        high_ = 0;
        std::string* text = field(focus_);
        if (!text) return;
        const int most = focus_ == F_NAME ? wk::kMaxName : focus_ == F_AUTHOR ? wk::kMaxAuthor
                         : focus_ == F_DESC ? wk::kMaxDescription : 30;
        if (ch == 8) {
            wk::popChar(*text);
        } else if (ch == 127) {  // Ctrl+Backspace
            while (!text->empty() && text->back() == ' ') text->pop_back();
            while (!text->empty() && text->back() != ' ' && text->back() != '\n') wk::popChar(*text);
        } else if (ch == 9) {
            if (focus_ >= F_NAME) focus_ = focus_ == F_DESC ? F_NAME : focus_ + 1;
            return;
        } else if ((ch == 13 || ch == 10) && focus_ == F_DESC) {
            if (wk::charCount(*text) < most) *text += '\n';
        } else if (ch == 13) {
            focus_ = F_NONE;
            return;
        } else if (ch >= 32 && ch <= 0x10FFFF && wk::charCount(*text) < most) {
            if (ch < 0x80) {
                *text += (char)ch;
            } else if (ch < 0x800) {
                *text += (char)(0xC0 | ch >> 6);
                *text += (char)(0x80 | (ch & 63));
            } else if (ch < 0x10000) {
                *text += (char)(0xE0 | ch >> 12);
                *text += (char)(0x80 | (ch >> 6 & 63));
                *text += (char)(0x80 | (ch & 63));
            } else {
                *text += (char)(0xF0 | ch >> 18);
                *text += (char)(0x80 | (ch >> 12 & 63));
                *text += (char)(0x80 | (ch >> 6 & 63));
                *text += (char)(0x80 | (ch & 63));
            }
        } else {
            return;
        }
        if (focus_ == F_SEARCH) { scroll_ = scrollGoal_ = 0; listY_ = listGoal_ = 0; for (float& r : rowScroll_) r = 0; }
        if (focus_ == F_DESC) descScroll_ = 1e9f;  // keep the caret in view
    }
    void escape() {
        if (focus_ != F_NONE) focus_ = F_NONE;
        else if (dialog_ != D_NONE) dialog_ = D_NONE;
        else if (selecting_) selecting_ = false;
        settings_ = false;
    }
    // Files dragged onto the window.
    void dropped(const std::vector<std::string>& paths) {
        if (dialog_ != D_NONE || view_ == LOADING || moving_) return;
        std::vector<std::string> creations;
        for (const std::string& p : paths) {
            std::string low = p;
            for (char& c : low) c = (char)std::tolower((unsigned char)c);
            auto ends = [&](const char* e) { return low.size() >= std::strlen(e) && low.compare(low.size() - std::strlen(e), std::string::npos, e) == 0; };
            if (ends(".cstr") || ends(".cstrpak") || ends(".osk")) creations.push_back(p);
        }
        if (!creations.empty()) {
            if (view_ == EDITOR) message("Finish editing first", "Save or discard this one, then import.");
            else importFiles(creations);
        } else if (view_ == EDITOR && !paths.empty()) {
            const int slot = slotOfTab();
            if (slot >= 0) setPicture(slot, paths[0]);
        }
    }
    bool editingText() const { return focus_ != F_NONE; }
    // The X button, Alt+F4 and "close" from the taskbar.
    void requestClose() {
        settings_ = false;
        const bool quits = !host_.model().toTray;
        if (quits && view_ == EDITOR && wk::save(draft_) != clean_)
            ask(D_QUIT, "Quit without saving?", "Your changes to this creation will be lost.");
        else
            host_.closeWindow();
    }

    // --- drawing ---
    // pixelScale is device pixels per design unit, used for the preview images.
    void draw(Gfx& g, double t, float pixelScale) {
        dt_ = (float)std::clamp(t - t_, 0.0, 0.05);
        t_ = t;
        ps_ = pixelScale;
        hits_.clear();
        sliders_.clear();
        ox_ = oy_ = 0;
        cx0_ = cy0_ = -1e6f;
        cx1_ = cy1_ = 1e6f;
        hoveredAny_ = false;
        Model& m = host_.model();

        g.save();
        rect(g, 0, 0, width, height, maximized ? 0 : kRadius, BG);
        stepLoading(g);

        // Changing screens: the old one zooms away while the new one grows in.
        const Screen now = screenOf(view_);
        if (now != shown_) {
            from_ = shown_;
            shown_ = now;
            moveStart_ = t_;
        }
        if (now == S_HOME) homeView_ = view_;
        float e = 1;
        if (animations && t_ - moveStart_ < kMoveTime) {
            const float u = (float)((t_ - moveStart_) / kMoveTime);
            e = 1 - (1 - u) * (1 - u) * (1 - u);
        }
        moving_ = e < 1;
        auto screen = [&](Screen which) {
            if (which == S_LOADING) loadingScreen(g);
            else if (which == S_EDITOR) editorScreen(g);
            else homeScreen(g, m);
        };
        if (e < 1) {
            const bool deeper = (int)now > (int)from_;
            const size_t keep = hits_.size();
            zoomed(g, deeper ? 1 + 0.08f * e : 1 - 0.08f * e, 1 - e, [&] { screen(from_); });
            hits_.resize(keep);  // nothing can be clicked on the way out
            sliders_.clear();
            zoomed(g, deeper ? 0.92f + 0.08f * e : 1.08f - 0.08f * e, e, [&] { screen(now); });
        } else {
            screen(now);
            if (clearDraft_ && view_ != EDITOR) {  // the editor has finished leaving
                draft_ = wk::Creation();
                clean_.clear();
                clearDraft_ = false;
            }
        }
        if (!hoveredAny_ && hoverCard_) {
            hoverCard_ = 0;
            hoverSparks_.clear();
        }

        // Settings and the window buttons stay pinned to the top right corner.
        const bool onHome = now == S_HOME;
        if (onHome && settings_) hit(0, 0, width, height, hid(SCRIM));
        ox_ = dx();
        g.save();
        g.translate(dx(), 0);
        const float shownHome = onHome ? e : from_ == S_HOME ? 1 - e : 0.f;
        if (shownHome > 0.003f) {
            const size_t keep = hits_.size();
            if (shownHome < 0.997f) g.beginGroup();
            settingsPanel(g, m);
            if (shownHome < 0.997f) g.endGroup(shownHome);
            if (!onHome) hits_.resize(keep);
        }
        windowButtons(g);
        g.restore();
        ox_ = 0;
        if (dialog_ != D_NONE) dialogBox(g);
        g.restore();
        hover_ = hitAt(mx_, my_);
    }

private:
    friend struct Peek;  // for tests
    struct Hit { float x, y, w, h; int id; };
    struct Move { float x, y; double t; };
    struct Slider { float x, w; float* value; float lo, mid, hi; int format; };
    enum View { HOME, DETAILS, EDITOR, LOADING, LISTING };
    enum Screen { S_HOME, S_LOADING, S_EDITOR };  // what fills the window; changes cross-fade
    struct Entry { bool mine; int idx; };         // a card: a creation's index or a built-in's
    enum Dialog { D_NONE, D_MESSAGE, D_EXPORT, D_BLOCKED, D_DISCARD, D_DELETE, D_QUIT };
    enum Focus { F_NONE, F_SEARCH, F_NAME, F_AUTHOR, F_DESC, F_NUMBER };

    Host& host_;
    std::vector<Hit> hits_;
    std::map<int, Slider> sliders_;
    std::vector<Move> trail_;  // the mouse inside the big preview
    std::vector<uint32_t> buf_, iconPx_;  // scratch, and the sidebar's comet
    int iconN_ = 0;
    double t_ = 0;
    float ps_ = 1, dt_ = 0;
    float ox_ = 0, oy_ = 0, cx0_ = 0, cy0_ = 0, cx1_ = 0, cy1_ = 0;  // for hit boxes
    float mx_ = -1, my_ = -1;
    int hover_ = 0, down_ = 0, drag_ = 0;
    unsigned high_ = 0;

    View view_ = HOME;
    View homeView_ = HOME;   // the home page that is on screen, even while another screen fades in
    View cameFrom_ = HOME;   // where the details page was opened from
    Screen shown_ = S_HOME, from_ = S_HOME;
    double moveStart_ = -10;  // when the window last changed screen
    bool moving_ = false;     // a screen change is in flight: ignore clicks
    int listing_ = 0;         // the category in view-all: 0 favorites, 1 custom, 2 colors, 3 styles
    float listY_ = 0, listGoal_ = 0, listMax_ = 0;
    int page_ = 0, pageFrom_ = 0;
    bool settings_ = false, selecting_ = false;
    int focus_ = F_NONE;
    int numId_ = 0, numFormat_ = AS_PERCENT;  // the slider whose number is being typed
    float* numValue_ = nullptr;
    float numLo_ = 0, numHi_ = 0;
    std::string numText_;
    bool numFresh_ = false;  // the next key replaces what is there
    int lastValueId_ = 0;
    double lastValueAt_ = -10;
    double burstAt_ = -10;  // when the burst preview last went off
    std::string query_;
    float scroll_ = 0, scrollGoal_ = 0, scrollMax_ = 0;
    float rowScroll_[4] = {}, rowMax_[4] = {}, rowTop_[4] = {};
    std::set<std::string> picked_;  // creations ticked for a pack
    size_t packBytes_ = 0;

    int item_ = 0;          // built-in shown on the details page,
    std::string detailId_;  // or the creation
    double played_ = -10;

    // The Workshop editor.
    wk::Creation draft_;
    std::vector<uint8_t> clean_;  // draft_ as last saved, to notice changes
    bool isNew_ = true;
    int tab_ = wk::TAB_CURSOR, ptab_ = 1;
    float listScroll_ = 0, descScroll_ = 0;
    bool showProblems_ = false, showWarnings_ = false;
    std::string error_[3];  // about the last upload: what, and two lines of why
    int errorSlot_ = -1;
    double loadStart_ = 0;
    int loads_ = 0;  // which loading subtitle comes first
    // What loading really does: each step runs between frames until all are done.
    std::vector<std::function<void()>> job_;
    size_t jobAt_ = 0;
    int loadTab_ = -1;  // the tab to open on, or -1 for the first
    bool warm_ = false, clearDraft_ = false;
    fx::Particles sideSparks_, boxSparks_;
    float sideLast_[2] = {}, boxLast_[2] = {};

    Dialog dialog_ = D_NONE;
    std::string say_[3];  // the dialog's title and two lines

    Roamer loadRoam_, bannerRoam_;
    uint32_t rnd_ = 0x9E3779B9u;
    fx::Particles hoverSparks_;  // the hovered card's particles
    int hoverCard_ = 0;
    float hoverLast_[2] = {-1, -1};
    bool hoveredAny_ = false;

    Tween dPage_[3], dBar_, dSolo_, dDot_, dStart_, dTray_, dPanel_, dWorkshop_, dTwo_, dParticles_, dTab_, dBurst_,
        dRipple_;
    int burstSide_ = 0;  // which click the burst preview shows next
    std::map<int, Tween> dLift_, dMore_, dSpin_, dStar_, dZoom_;

    // ---------- small helpers ----------
    static Screen screenOf(View v) { return v == LOADING ? S_LOADING : v == EDITOR ? S_EDITOR : S_HOME; }
    // Draws `body` as one piece, scaled about the middle of the window and see-through.
    template <class F>
    void zoomed(Gfx& g, float zoom, float alpha, F body) {
        if (alpha <= 0.002f) return;
        g.save();
        g.clip(0, 0, width, height, maximized ? 0 : kRadius);
        g.beginGroup();
        g.save();
        g.translate(width / 2, height / 2);
        g.scale(zoom);
        g.translate(-width / 2, -height / 2);
        body();
        g.restore();
        g.endGroup(alpha);
        g.restore();
    }
    float dx() const { return width - kWidth; }  // extra room when maximized
    float dy() const { return height - kHeight; }
    float tw(Tween& x, float target, double dur, Ease e = EASE_OUT) {
        return x.go(target, t_, animations ? dur : 0, e);
    }
    void rect(Gfx& g, float x, float y, float w, float h, float r, Color c) {
        std::vector<Pt> p = roundRect(x, y, w, h, r);
        g.fillPoly(p.data(), (int)p.size(), c);
    }
    void outline(Gfx& g, float x, float y, float w, float h, float r, float width, Color c) {
        std::vector<Pt> p = roundRect(x + width / 2, y + width / 2, w - width, h - width, r - width / 2);
        g.line(p.data(), (int)p.size(), width, c, true);
    }
    void circle(Gfx& g, float x, float y, float r, Color c) { rect(g, x - r, y - r, r * 2, r * 2, r, c); }
    void stroke(Gfx& g, const std::vector<Pt>& p, float width, Color c) {
        g.line(p.data(), (int)p.size(), width, c, false);
    }
    // Text placed by the middle of its line.
    void text(Gfx& g, float x, float cy, const std::string& s, float size, int weight, Color c) {
        g.text(x, cy - size * 0.6f, s.c_str(), size, weight, c);
    }
    void centered(Gfx& g, float cx, float cy, const std::string& s, float size, int weight, Color c) {
        text(g, cx - g.textWidth(s.c_str(), size, weight) / 2, cy, s, size, weight, c);
    }
    void right(Gfx& g, float rx, float cy, const std::string& s, float size, int weight, Color c) {
        text(g, rx - g.textWidth(s.c_str(), size, weight), cy, s, size, weight, c);
    }
    // Shortens text with "..." until it fits.
    std::string fit(Gfx& g, std::string s, float size, int weight, float room) {
        if (g.textWidth(s.c_str(), size, weight) <= room) return s;
        while (!s.empty() && g.textWidth((s + "...").c_str(), size, weight) > room) wk::popChar(s);
        return s + "...";
    }
    std::vector<std::string> wrap(Gfx& g, const std::string& s, float size, int weight, float room) {
        std::vector<std::string> lines(1);
        std::string word;
        auto place = [&] {
            std::string& line = lines.back();
            const std::string joined = line.empty() ? word : line + " " + word;
            if (g.textWidth(joined.c_str(), size, weight) <= room) {
                line = joined;
            } else {
                if (!line.empty()) lines.push_back("");
                while (g.textWidth(word.c_str(), size, weight) > room && wk::charCount(word) > 1) {
                    std::string part = word;
                    while (g.textWidth(part.c_str(), size, weight) > room && wk::charCount(part) > 1) wk::popChar(part);
                    lines.back() = part;
                    lines.push_back("");
                    word = word.substr(part.size());
                }
                lines.back() = word;
            }
            word.clear();
        };
        for (char c : s) {
            if (c == ' ') { place(); }
            else if (c == '\n') { place(); lines.push_back(""); }
            else word += c;
        }
        place();
        return lines;
    }

    void hit(float x, float y, float w, float h, int id) {
        float x0 = std::max(x + ox_, cx0_), y0 = std::max(y + oy_, cy0_);
        float x1 = std::min(x + ox_ + w, cx1_), y1 = std::min(y + oy_ + h, cy1_);
        if (x1 > x0 && y1 > y0) hits_.push_back({x0, y0, x1 - x0, y1 - y0, id});
    }
    bool over(int id) const { return hover_ == id; }

    // Hovering shows a thin, see-through white line just inside the element.
    void lift(Gfx& g, int id, float x, float y, float w, float h, float r, float alpha = 1) {
        const float a = tw(dLift_[id], over(id) ? 1.f : 0.f, .16);
        if (a > 0.01f) outline(g, x, y, w, h, r, 1.6f, {255, 255, 255, 0.45f * a * alpha});
    }
    void button(Gfx& g, int id, float x, float y, float w, float h, const std::string& label, float size,
                Color fill, Color ink = WHITE, float alpha = 1, float r = -1) {
        if (r < 0) r = h / 2;
        rect(g, x, y, w, h, r, fade(fill, alpha));
        centered(g, x + w / 2, y + h / 2, label, size, 800, fade(ink, alpha));
        hit(x, y, w, h, id);
        lift(g, id, x, y, w, h, r, alpha);
    }

    void icon(Gfx& g, const icons::Icon& art, float x, float y, float size, Color c, float turn = 0) {
        const float k = size / 24, rad = turn * 3.14159265f / 180, cs = std::cos(rad), sn = std::sin(rad);
        auto place = [&](const std::vector<float>& v) {
            std::vector<Pt> p;
            for (size_t i = 0; i + 1 < v.size(); i += 2) {
                const float u = v[i] - 12, w = v[i + 1] - 12;
                p.push_back({x + size / 2 + (cs * u - sn * w) * k, y + size / 2 + (sn * u + cs * w) * k});
            }
            return p;
        };
        for (const icons::Op& op : art) {
            if (op.fill) {
                std::vector<std::vector<Pt>> parts;
                for (const auto& v : op.parts) parts.push_back(place(v));
                g.fillShape(parts, fade(c, op.alpha));
            } else {
                for (const auto& v : op.parts) {
                    const std::vector<Pt> p = place(v);
                    g.line(p.data(), (int)p.size(), op.width * k, fade(c, op.alpha), op.closed);
                }
            }
        }
    }

    void toggle(Gfx& g, Tween& knob, float x, float y, bool on, Color off, float alpha) {
        const float v = tw(knob, on ? 1.f : 0.f, .2, EASE_BACK);
        const float c = std::clamp(v, 0.f, 1.f);
        auto mix = [&](Color a, Color b) {
            return Color{(int)(a.r + (b.r - a.r) * c), (int)(a.g + (b.g - a.g) * c),
                         (int)(a.b + (b.b - a.b) * c), alpha};
        };
        rect(g, x, y, 64, 26, 13, mix(off, CYAN));
        rect(g, x + 4 + 36 * v, y + 3, 20, 20, 10, mix(WHITE, KNOB));
    }

    // ---------- sliders ----------
    // A value slider with lo at the left, mid in the centre and hi at the right.
    static float toFraction(float v, float lo, float mid, float hi) {
        if (v <= mid) return mid == lo ? 0.5f : 0.5f * (v - lo) / (mid - lo);
        return hi == mid ? 0.5f : 0.5f + 0.5f * (v - mid) / (hi - mid);
    }
    // Dragging lands on whole numbers; typing a value can be exact.
    static float fromFraction(float f, float lo, float mid, float hi) {
        if (std::fabs(f - 0.5f) < 0.02f) return mid;  // easy to get back to normal
        const float v = f < 0.5f ? lo + (mid - lo) * f * 2 : mid + (hi - mid) * (f - 0.5f) * 2;
        return (float)std::lround(v);
    }
    // Draws the track and knob at height y and makes it draggable.
    void track(Gfx& g, int id, float x, float y, float w, float* value, float lo, float mid, float hi,
               bool painted = false, int format = AS_PERCENT) {
        const float f = std::clamp(toFraction(*value, lo, mid, hi), 0.f, 1.f);
        if (!painted) rect(g, x, y, w, 10, 5, BOX);
        const float kx = x + 9 + f * (w - 18), r = drag_ == id ? 11.5f : 9.f;
        circle(g, kx, y + 5, r, WHITE);
        sliders_[id] = {x + ox_, w, value, lo, mid, hi, format};
        hit(x, y - 9, w, 28, id);
    }
    void slide(float x) {
        const int k = drag_ / 1000;
        if (k == LEN || k == SIZE_) {
            const int v = (int)std::lround(std::clamp((x - 28) / 291.f, 0.f, 1.f) * 2);
            int& target = k == LEN ? host_.model().s.length : host_.model().s.size;
            if (v != target) { target = v; host_.apply(); }
            return;
        }
        const auto found = sliders_.find(drag_);
        if (found == sliders_.end()) return;
        const Slider& s = found->second;
        *s.value = fromFraction(std::clamp((x - s.x - 9) / (s.w - 18), 0.f, 1.f), s.lo, s.mid, s.hi);
    }

    // ---------- typing a slider's number ----------
    static float displayScale(int format) { return format == AS_TIMES ? 0.01f : format == AS_SECONDS ? 0.001f : 1.f; }
    static const char* unitOf(int format) {
        return format == AS_TIMES ? "x" : format == AS_PERCENT ? "%" : format == AS_SECONDS ? "s"
               : format == AS_SPEED ? "\xC2\xB0/s" : "\xC2\xB0";
    }
    // 12.50 becomes "12.5", 3.00 becomes "3".
    static std::string plainNumber(double v, int decimals, int least = 0) {
        char b[40];
        std::snprintf(b, sizeof b, "%.*f", decimals, v);
        std::string s = b;
        if (s.find('.') != std::string::npos) {
            while (s.back() == '0' && (int)(s.size() - s.find('.') - 1) > least) s.pop_back();
            if (s.back() == '.') s.pop_back();
        }
        if (s == "-0") s = "0";
        return s;
    }
    static std::string numberOf(float v, int format) {
        return plainNumber(v * displayScale(format), format == AS_TIMES ? 4 : format == AS_SECONDS ? 3 : 2,
                           format == AS_TIMES ? 2 : 0);
    }
    static std::string valueText(float v, int format) { return numberOf(v, format) + unitOf(format); }

    void beginNumber(int sliderId, const Slider& s) {
        focus_ = F_NUMBER;
        numId_ = sliderId;
        numValue_ = s.value;
        numLo_ = s.lo;
        numHi_ = s.hi;
        numFormat_ = s.format;
        numText_ = numberOf(*s.value, s.format);
        numFresh_ = true;
    }
    void commitNumber() {
        if (focus_ != F_NUMBER) return;
        focus_ = F_NONE;
        if (!numValue_ || numText_.empty() || numText_ == "-" || numText_ == ".") return;
        const double typed = std::strtod(numText_.c_str(), nullptr) / displayScale(numFormat_);
        // Two decimals are kept, which is what a .cstr file stores.
        *numValue_ = (float)(std::round(std::clamp(typed, (double)numLo_, (double)numHi_) * 100) / 100);
    }
    void typedNumber(unsigned ch) {
        if (ch == 13 || ch == 10 || ch == 9) { commitNumber(); return; }
        if (ch == 8 || ch == 127) {
            if (numFresh_) numText_.clear();
            else if (!numText_.empty()) numText_.pop_back();
            numFresh_ = false;
            return;
        }
        if (ch == ',') ch = '.';
        const bool digit = ch >= '0' && ch <= '9';
        if (!digit && ch != '.' && ch != '-') return;
        if (numFresh_) numText_.clear();
        numFresh_ = false;
        if (ch == '-' && !numText_.empty()) return;
        if (ch == '.' && numText_.find('.') != std::string::npos) return;
        if (numText_.size() < 9) numText_ += (char)ch;
    }

    // ---------- choosing ----------
    static const char* styleName(int shape) {
        static const char* names[4] = {"Ribbon", "Dot", "Star", "Heart"};
        return names[std::clamp(shape, 0, 3)];
    }
    static std::string title(const wk::Creation& c) {
        return wk::trimmed(c.name).empty() ? "Untitled" : c.name;
    }
    std::string* slotFor(int kind) {
        Model& m = host_.model();
        return kind == wk::COLOR ? &m.colorId : kind == wk::STYLE ? &m.styleId : &m.fullId;
    }
    bool selected(int i) const {
        const Model& m = host_.model();
        if (!m.fullId.empty()) return false;
        return i < 6 ? m.colorId.empty() && m.s.color == i : m.styleId.empty() && m.s.style == i - 6;
    }
    bool selected(const wk::Creation& c) {
        const Model& m = host_.model();
        if (c.kind == wk::FULL) return m.fullId == c.id;
        return m.fullId.empty() && *slotFor(c.kind) == c.id;
    }
    void choose(int i) {
        Model& m = host_.model();
        if (i < 6) { m.s.color = i; m.colorId.clear(); }
        else { m.s.style = i - 6; m.styleId.clear(); }
        m.fullId.clear();
        host_.apply();
    }
    void choose(const wk::Creation& c) {
        if (c.kind != wk::FULL) host_.model().fullId.clear();
        *slotFor(c.kind) = c.id;
        host_.apply();
    }
    int indexOf(const std::string& id) const {
        const Model& m = host_.model();
        for (size_t i = 0; i < m.creations.size(); ++i)
            if (m.creations[i].id == id) return (int)i;
        return -1;
    }

    // ---------- dialogs and files ----------
    void ask(Dialog d, const std::string& head, const std::string& a, const std::string& b = "") {
        dialog_ = d;
        say_[0] = head;
        say_[1] = a;
        say_[2] = b;
        focus_ = F_NONE;
        settings_ = false;
    }
    void message(const std::string& head, const std::string& a, const std::string& b = "") { ask(D_MESSAGE, head, a, b); }

    static std::string baseName(const std::string& path) {
        const size_t cut = path.find_last_of("/\\");
        return cut == std::string::npos ? path : path.substr(cut + 1);
    }
    static std::string sizeText(size_t bytes) {
        char b[32];
        if (bytes >= 1024 * 1024) std::snprintf(b, sizeof b, "%.1f MB", bytes / 1048576.0);
        else std::snprintf(b, sizeof b, "%d KB", (int)((bytes + 1023) / 1024));
        return b;
    }

    static bool isSkin(const std::string& path) {
        std::string low = path;
        for (char& c : low) c = (char)std::tolower((unsigned char)c);
        return low.size() > 4 && low.compare(low.size() - 4, 4, ".osk") == 0;
    }

    void importFiles(const std::vector<std::string>& paths) {
        Model& m = host_.model();
        std::vector<std::string> names;
        std::string problem;
        for (const std::string& path : paths) {
            const long long size = host_.fileSize(path);
            std::vector<uint8_t> data;
            std::vector<wk::Creation> found;
            std::string why;
            if (isSkin(path)) {
                wk::Creation skin;
                if (host_.importSkin(path, skin, why)) found.push_back(std::move(skin));
            } else if (size < 0) why = "It couldn't be opened.";
            else if ((size_t)size > wk::kMaxPackBytes) why = "It is over 100 MB.";
            else if (!host_.readFile(path, (size_t)size, data)) why = "It couldn't be read.";
            else wk::loadAny(data, found, why);
            if (found.empty()) { problem = baseName(path) + ": " + why; continue; }
            for (wk::Creation& c : found) {
                c.id = host_.newId();
                if (!host_.store(c)) { problem = "It couldn't be saved on this PC."; continue; }
                names.push_back(title(c));
                m.creations.push_back(std::move(c));
            }
        }
        if (names.empty()) { message("That didn't work", problem); return; }
        std::string list = names[0];
        if (names.size() == 2) list += " and " + names[1];
        else if (names.size() > 2) list += ", " + names[1] + " and " + std::to_string(names.size() - 2) + " more";
        const std::string head = names.size() == 1 ? "1 creation imported!"
                                                   : std::to_string(names.size()) + " creations imported!";
        message(head, "From " + baseName(paths[0]) + (paths.size() > 1 ? " and others" : ""),
                problem.empty() ? list + (names.size() == 1 ? " is in Custom." : " are in Custom.") : problem);
        query_.clear();
        view_ = HOME;
    }

    void exportTo(const std::string& suggested, const std::vector<uint8_t>& data, bool pack) {
        std::string path = host_.pickSave(suggested, pack);
        if (path.empty()) return;
        if (host_.writeFile(path, data)) message("Exported!", "Saved as " + baseName(path), sizeText(data.size()));
        else message("That didn't work", "The file couldn't be written there.");
    }
    std::vector<uint8_t> packOfPicked() {
        std::vector<const wk::Creation*> items;
        for (const wk::Creation& c : host_.model().creations)
            if (picked_.count(c.id)) items.push_back(&c);
        return wk::savePack(items);
    }

    // ---------- the editor ----------
    wk::Picture& slotPicture(int slot) {
        return slot == 0 ? draft_.cursorImage : slot == 1 ? draft_.trailImage
               : slot == 2 ? draft_.particleImage : draft_.trayIcon;
    }
    int slotOfTab() const {
        if (draft_.kind == wk::STYLE) return tab_ == wk::TAB_LOOK ? 1 : -1;
        if (draft_.kind != wk::FULL) return -1;
        return tab_ == wk::TAB_CURSOR ? 0 : tab_ == wk::TAB_TRAIL ? 1 : tab_ == wk::TAB_PARTICLES ? 2
               : tab_ == wk::TAB_META ? 3 : -1;
    }
    std::string* field(int which) {
        if (which == F_SEARCH) return &query_;
        if (which == F_NAME) return &draft_.name;
        if (which == F_AUTHOR) return &draft_.author;
        if (which == F_DESC) return &draft_.description;
        return nullptr;
    }

    void setPicture(int slot, const std::string& path) {
        errorSlot_ = -1;
        auto fail = [&](const std::string& head, const std::string& a, const std::string& b) {
            error_[0] = head;
            error_[1] = a;
            error_[2] = b;
            errorSlot_ = slot;
        };
        const std::string name = baseName(path);
        const long long size = host_.fileSize(path);
        std::vector<uint8_t> data;
        if (size < 0 || !host_.readFile(path, std::min<size_t>((size_t)size, wk::kMaxImageBytes + 1), data))
            return fail("Couldn't open that", name, "Try another file.");
        int w = 0, h = 0;
        const wk::ImageCheck check = wk::checkImage(data, w, h);
        const std::string dims = w ? ", " + std::to_string(w) + "x" + std::to_string(h) : "";
        if (check == wk::TOO_MANY_BYTES || check == wk::TOO_MANY_PIXELS)
            return fail("That image is too big", name + " is " + sizeText((size_t)size) + dims + ".",
                        "The limit is 10 MB and 1024x1024.");
        if (check != wk::IMAGE_OK) return fail("That isn't a picture", name, "Use a PNG or JPG file.");
        wk::Picture p;
        p.name = wk::cleanText(name, 80);
        p.bytes = std::move(data);
        p.w = w;
        p.h = h;
        if (!host_.model().art.sprite(p)) return fail("Couldn't read that picture", name, "It may be damaged.");
        slotPicture(slot) = std::move(p);
        if (slot == 2) draft_.particles = 1;
        if (slot == 1) draft_.trailColors = 0;
    }
    void pickPicture(int slot) {
        const std::vector<std::string> paths = host_.pickImage();
        if (!paths.empty()) setPicture(slot, paths[0]);
    }

    // Starts a new creation from whatever is in use now.
    void startNew(int kind) {
        Model& m = host_.model();
        wk::Creation c;
        c.kind = kind;
        const int builtin[5][2] = {{197, 76}, {327, 65}, {42, 84}, {265, 57}, {124, 53}};
        const wk::Creation* full = m.find(m.fullId);
        const wk::Creation* color = full ? full : m.find(m.colorId);
        const wk::Creation* style = full ? full : m.find(m.styleId);
        if (color) {
            c.hue = color->hue; c.sat = color->sat; c.bri = color->bri; c.colorGlow = color->colorGlow;
            c.twoTone = color->twoTone; c.tailHue = color->tailHue; c.rainbow = color->rainbow;
        } else if (m.s.color < 5) {
            c.hue = builtin[m.s.color][0];
            c.sat = builtin[m.s.color][1];
        } else {
            c.rainbow = 1;
        }
        if (style) {
            c.shape = style->shape; c.spacing = style->spacing; c.taper = style->taper;
            c.fade = style->fade; c.styleGlow = style->styleGlow; c.thickness = style->thickness;
            c.trailMode = style->trailMode;
            if (kind == wk::STYLE && style->kind == wk::STYLE) c.trailImage = style->trailImage;
        } else {
            c.shape = m.s.style == 0 ? wk::RIBBON : wk::DOTS;
        }
        if (kind == wk::COLOR) c.rainbow = 0;  // the color editor mixes one or two colors
        if (!m.creations.empty()) c.author = m.creations.back().author;
        draft_ = std::move(c);
        isNew_ = true;
        clean_ = wk::save(draft_);
    }
    void enterEditor() {
        view_ = EDITOR;
        clearDraft_ = false;
        tab_ = loadTab_ >= 0 ? loadTab_ : draft_.kind == wk::FULL ? wk::TAB_CURSOR : wk::TAB_LOOK;
        loadTab_ = -1;
        errorSlot_ = -1;
        focus_ = F_NONE;
        listScroll_ = descScroll_ = 0;
        showProblems_ = showWarnings_ = false;
        sideSparks_.clear();
        boxSparks_.clear();
    }
    // The draft stays until the editor has zoomed out of sight.
    void leaveEditor() {
        view_ = HOME;
        focus_ = F_NONE;
        clearDraft_ = true;
    }
    void save() {
        Model& m = host_.model();
        draft_.name = wk::trimmed(draft_.name);
        draft_.author = wk::trimmed(draft_.author);
        if (isNew_) draft_.id = host_.newId();
        if (!host_.store(draft_)) { message("That didn't work", "It couldn't be saved on this PC."); return; }
        const int at = indexOf(draft_.id);
        if (at >= 0) m.creations[at] = draft_;
        else m.creations.push_back(draft_);
        choose(m.creations[at >= 0 ? at : (int)m.creations.size() - 1]);
        leaveEditor();
    }
    void tryExport(const wk::Creation& c) {
        const int problems = wk::problemCount(c);
        if (problems)
            ask(D_BLOCKED, "Fix " + std::to_string(problems) + (problems == 1 ? " problem first" : " problems first"),
                "A creation with problems can't be exported.", "Warnings are fine.");
        else
            ask(D_EXPORT, "Export \"" + title(c) + "\"",
                "Saves as " + wk::safeFileName(c.name) + ".cstr, " + sizeText(wk::save(c).size()) + ".",
                "Friends can add it with the Import button.");
    }
    // The creation an export or delete dialog is about.
    const wk::Creation* subject() {
        if (view_ == EDITOR) return &draft_;
        return host_.model().find(detailId_);
    }

    // ---------- clicks ----------
    void click(int id, double t) {
        Model& m = host_.model();
        const int k = id / 1000, i = id % 1000;
        switch (k) {
        case PAUSE: m.paused = !m.paused; host_.apply(); break;
        case EXIT: host_.quit(); break;
        case DOT: m.dot = !m.dot; host_.apply(); break;
        case CARD: choose(i); break;
        case MORE: openDetails(i, ""); break;
        case FCARD: choose(i); break;
        case FMORE: openDetails(i, ""); break;
        case MINE: case FMINE:
            if (i >= (int)m.creations.size()) break;
            if (!selecting_) { choose(m.creations[i]); break; }
            if (picked_.count(m.creations[i].id)) picked_.erase(m.creations[i].id);
            else if (wk::problemCount(m.creations[i]))
                message("Not ready to share", "\"" + title(m.creations[i]) + "\" has problems.", "Edit it to fix them first.");
            else if (picked_.size() >= wk::kMaxPackItems) message("That pack is full", "A pack holds up to 50 creations.");
            else picked_.insert(m.creations[i].id);
            packBytes_ = packOfPicked().size();
            break;
        case MINEMORE: case FMINEMORE:
            if (i < (int)m.creations.size()) openDetails(-1, m.creations[i].id);
            break;
        case STARB: case FSTARB: if (i >= 0 && i < 8) toggleFav(favKey(i)); break;
        case STARU: case FSTARU: if (i < (int)m.creations.size()) toggleFav(favKey(m.creations[i])); break;
        case VIEWALL:
            listing_ = std::clamp(i, 0, 3);
            listY_ = listGoal_ = 0;
            view_ = LISTING;
            break;
        case BACKBTN: view_ = view_ == DETAILS ? cameFrom_ : HOME; played_ = -10; break;
        case USE:
            if (const wk::Creation* c = m.find(detailId_)) {
                if (!selected(*c)) { choose(*c); played_ = t; }
            } else if (detailId_.empty() && !selected(item_)) {
                choose(item_);
                played_ = t;
            }
            break;
        case SEARCH:
            if (view_ != HOME) { view_ = HOME; scroll_ = scrollGoal_ = 0; }
            focus_ = F_SEARCH;
            break;
        case GEAR: settings_ = !settings_; break;
        case SET_CLOSE: case SCRIM: settings_ = false; break;
        case STARTUP: host_.toggleStartup(); break;
        case TOTRAY: m.toTray = !m.toTray; host_.apply(); break;
        case MIN: settings_ = false; host_.minimizeWindow(); break;
        case MAXBTN: settings_ = false; host_.toggleMaximize(); break;
        case CLOSE: requestClose(); break;

        case WSCARD: {
            const int kinds[3] = {wk::COLOR, wk::FULL, wk::STYLE};
            startNew(kinds[std::min(i, 2)]);
            startLoading(t);
            break;
        }
        case FIRST: startNew(wk::FULL); startLoading(t); break;
        case CANCELLOAD: job_.clear(); leaveEditor(); break;
        case IMPORT: {
            const std::vector<std::string> paths = host_.pickImport();
            if (!paths.empty()) importFiles(paths);
            break;
        }
        case SELECT: selecting_ = !selecting_; picked_.clear(); break;
        case PACK: {
            if (picked_.empty()) break;
            const std::vector<uint8_t> data = packOfPicked();
            if (data.size() > wk::kMaxPackBytes) { message("That pack is too big", "Packs can be up to 100 MB."); break; }
            exportTo("Creations.cstrpak", data, true);
            selecting_ = false;
            break;
        }
        case EDIT:
            if (const wk::Creation* c = m.find(detailId_)) {
                draft_ = *c;
                isNew_ = false;
                clean_ = wk::save(draft_);
                startLoading(t);
            }
            break;
        case EXPORTONE: if (const wk::Creation* c = m.find(detailId_)) tryExport(*c); break;
        case DELETEONE:
            if (const wk::Creation* c = m.find(detailId_))
                ask(D_DELETE, "Delete \"" + title(*c) + "\"?", "This can't be undone.");
            break;

        case DISCARD:
            if (wk::save(draft_) == clean_) leaveEditor();
            else ask(D_DISCARD, "Throw away changes?", "Everything since your last save will be lost.");
            break;
        case SAVE: save(); break;
        case TAB:
            tab_ = i;
            focus_ = F_NONE;
            dTab_ = Tween();
            boxSparks_.clear();
            break;
        case EXPORTBTN: focus_ = F_NONE; tryExport(draft_); break;
        case CHECK: tab_ = wk::TAB_CHECK; focus_ = F_NONE; listScroll_ = 0; break;
        case UPLOAD: pickPicture(i % 10); break;
        case DROPIMG: slotPicture(i) = wk::Picture(); errorSlot_ = -1; break;
        case SPINMODE: {
            int* flags[3] = {&draft_.cursorSpeed, &draft_.trailSpeed, &draft_.pSpinSpeed};
            *flags[std::min(i / 2, 2)] = i % 2;
            break;
        }
        case SHAPEBTN: draft_.shape = std::min(i, 3); break;
        case TRAILMODE: draft_.trailMode = std::min(i, 2); break;
        case SOURCE: draft_.trailColors = i ? 1 : 0; break;
        case TWOTONE: draft_.twoTone = !draft_.twoTone; break;
        case PARTICLESON: draft_.particles = !draft_.particles; break;
        case BURSTSW:
            if (i == 1) { draft_.ripple = !draft_.ripple; break; }
            draft_.bursts = !draft_.bursts;
            if (draft_.bursts) ptab_ = 2;  // show what it does
            boxSparks_.clear();
            burstAt_ = -10;
            break;
        case PTAB: ptab_ = std::min(i, 2); boxSparks_.clear(); burstAt_ = -10; break;
        case VALUE: {  // a double click on a slider's number lets you type it
            const bool again = lastValueId_ == id && t - lastValueAt_ < 0.45;
            lastValueId_ = id;
            lastValueAt_ = t;
            if (focus_ == F_NUMBER && numId_ != hid(PARAM, i)) commitNumber();
            const auto found = sliders_.find(hid(PARAM, i));
            if (again && found != sliders_.end()) {
                lastValueId_ = 0;
                beginNumber(found->first, found->second);
            }
            break;
        }
        case FIELD: focus_ = F_NAME + std::min(i, 2); break;
        case ROW: {
            const std::vector<wk::Issue> issues = wk::validate(draft_);
            if (i < (int)issues.size()) {
                tab_ = draft_.kind == wk::FULL || issues[i].tab == wk::TAB_META ? issues[i].tab : wk::TAB_LOOK;
                dTab_ = Tween();
            }
            break;
        }
        case FILTER: (i ? showWarnings_ : showProblems_) = !(i ? showWarnings_ : showProblems_); listScroll_ = 0; break;

        case DIALOGBTN: {
            const Dialog was = dialog_;
            dialog_ = D_NONE;
            if (i == 0) break;  // the quiet button
            if (was == D_EXPORT) {
                if (const wk::Creation* c = subject()) exportTo(wk::safeFileName(c->name) + ".cstr", wk::save(*c), false);
            } else if (was == D_BLOCKED) {
                if (view_ != EDITOR) {
                    if (const wk::Creation* c = m.find(detailId_)) {
                        draft_ = *c;
                        isNew_ = false;
                        clean_ = wk::save(draft_);
                        startLoading(t, wk::TAB_CHECK);
                    }
                } else {
                    tab_ = wk::TAB_CHECK;
                }
            } else if (was == D_DISCARD) {
                leaveEditor();
            } else if (was == D_QUIT) {
                leaveEditor();
                host_.closeWindow();
            } else if (was == D_DELETE) {
                const std::string gone = detailId_;
                host_.erase(gone);
                const int at = indexOf(gone);
                if (at >= 0) m.creations.erase(m.creations.begin() + at);
                for (std::string* slot : {&m.colorId, &m.styleId, &m.fullId})
                    if (*slot == gone) slot->clear();
                m.favorites.erase(std::remove(m.favorites.begin(), m.favorites.end(), "u" + gone), m.favorites.end());
                host_.apply();
                view_ = HOME;
            }
            break;
        }
        }
    }

    // Every way into the editor comes through here. The loading screen shows
    // while the work is really done: pictures are decoded, the look is built, the
    // creation is checked and the editor's first frame is drawn once out of sight.
    void startLoading(double t, int tab = -1) {
        Model& m = host_.model();
        view_ = LOADING;
        loadStart_ = t;
        ++loads_;
        loadTab_ = tab;
        selecting_ = settings_ = false;
        focus_ = F_NONE;
        clearDraft_ = false;
        job_.clear();
        jobAt_ = 0;
        warm_ = false;
        for (int slot = 0; slot < 4; ++slot)
            job_.push_back([this, &m, slot] { m.art.sprite(slotPicture(slot)); });
        job_.push_back([this, &m] {
            const wk::Creation* d = &draft_;
            (void)m.art.look(m.s, d, d, d);
        });
        job_.push_back([this] { (void)wk::validate(draft_); });
        job_.push_back([this] { warm_ = true; });
    }
    void stepLoading(Gfx& g) {
        if (view_ != LOADING) return;
        using clock = std::chrono::steady_clock;
        const auto begun = clock::now();
        // At least one step a frame, then as many as fit in a few milliseconds.
        while (jobAt_ < job_.size()) {
            job_[jobAt_++]();
            if (warm_) {
                warm_ = false;
                const size_t keep = hits_.size();
                g.beginGroup();
                editorScreen(g);
                g.endGroup(0);
                hits_.resize(keep);
                sliders_.clear();
                break;
            }
            if (clock::now() - begun > std::chrono::milliseconds(6)) break;
        }
        // Leaves as soon as the work is done, once the screen has finished arriving.
        if (jobAt_ >= job_.size() && t_ - loadStart_ >= kMoveTime) enterEditor();
    }

    void openDetails(int builtin, const std::string& id) {
        item_ = std::max(builtin, 0);
        detailId_ = id;
        cameFrom_ = view_ == LISTING ? LISTING : HOME;
        view_ = DETAILS;
        settings_ = false;
        focus_ = F_NONE;
        played_ = -10;
        trail_.clear();
    }

    // Defined in screens_home.h and screens_editor.h.
    void previewTrail(Gfx&, float x, float y, float w, float h, const fx::Look&, const std::vector<trail::Point>&,
                      double now, float alpha, const fx::Particles* sparks, float zoom = 1);
    template <class F>
    void preview(Gfx&, float x, float y, float w, float h, const fx::Look&, F path, double now, double life,
                 float alpha, const fx::Particles* sparks = nullptr, float zoom = 1);
    void head(Gfx&, float x, float y, const fx::Look&, bool dot, float scale, float alpha);
    void livePreview(Gfx&, float x, float y, float w, float h, const fx::Look&, bool paused, bool dot);
    void sidebarControls(Gfx&, Model&, const std::string& title, const std::string& caption);
    void homeSidebar(Gfx&, Model&);
    void splitPill(Gfx&, float x, float y, float w, float h, float cut, const std::string& a, int ida,
                   const std::string& b, int idb, float solo);
    void homeScreen(Gfx&, Model&);
    void layer(Gfx&, float zoom, float alpha, bool active, int page);
    void homePage(Gfx&, float alpha);
    void listingPage(Gfx&, float alpha);
    void packBar(Gfx&, float alpha);
    void banner(Gfx&, float x, float y, float w, float alpha);
    void card(Gfx&, const fx::Look&, float x, float y, const std::string& name, const std::string& by, bool on,
              int id, int moreId, int starId, bool fav, float alpha);
    void entryCard(Gfx&, const Entry&, float x, float y, bool inFav, float alpha);
    std::vector<Entry> entries(int group);
    static std::string favKey(int builtin) { return "b" + std::to_string(builtin); }
    static std::string favKey(const wk::Creation& c) { return "u" + c.id; }
    bool isFav(const std::string& key) const;
    void toggleFav(const std::string& key);
    void star(Gfx&, float cx, float cy, float r, Color, bool filled, float width);
    fx::Look builtinLook(int i);
    fx::Look creationLook(const wk::Creation&);
    bool matches(const std::string& name) const;
    void sectionHead(Gfx&, const icons::Icon* art, int group, float y, const std::string& name,
                     const std::string& sub, bool arrow, float alpha);
    void detailsPage(Gfx&, float alpha);
    void useButton(Gfx&, bool used, float alpha);
    void circleButton(Gfx&, int id, float x, float y, float alpha);
    void topBar(Gfx&, float collapse, bool active);
    void settingsPanel(Gfx&, Model&);
    void windowButtons(Gfx&);
    void gearIcon(Gfx&, float cx, float cy, float turn, Color fill, Color hole);
    void grid(Gfx&, float x, float y, float w, float h, float cell, float alpha);
    float random01();
    Pipe makeRoute(float w, float h, float k, float step);
    static Pt routePoint(const Pipe&, float distance);
    void roam(Gfx&, Roamer&, float x, float y, float w, float h, float k, float step, float alpha);
    void loadingScreen(Gfx&);
    void dialogBox(Gfx&);

    void editorScreen(Gfx&);
    void pageTitle(Gfx&, const icons::Icon&, const std::string&);
    void uploader(Gfx&, int slot, const std::string& label);
    void param(Gfx&, int n, float x, float y, float w, const icons::Icon&, const std::string& label, float* value,
               float lo, float mid, float hi, int format);
    void spinParam(Gfx&, int n, float x, float y, float w, float* value, int* speed);
    void valueLabel(Gfx&, int n, float rightX, float cy, float value, int format);
    void switchRow(Gfx&, Tween&, int id, float x, float y, bool on, const std::string& label, float labelWidth);
    void sourceSwitch(Gfx&, float x, float y);
    void modeTiles(Gfx&, float x, float y, float w, float h, float gap);
    void shapeTiles(Gfx&, float x, float y, float w, float h, float gap);
    void colorBody(Gfx&, const fx::Look&);
    void colorTab(Gfx&);
    void styleTab(Gfx&);
    void cursorTab(Gfx&);
    void trailTab(Gfx&);
    void particlesTab(Gfx&);
    void metadataTab(Gfx&);
    void checkTab(Gfx&);
    void previewBox(Gfx&, float x, float y, float w, float h, const fx::Look&);
};

}  // namespace ui

#include "screens_home.h"
#include "screens_editor.h"
