// Workshop creations: the data, the .cstr / .cstrpak files, and validation.
// Portable C++. Files can come from strangers, so the loader trusts nothing.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <utility>

namespace wk {

constexpr size_t kMaxImageBytes = 10 * 1024 * 1024;
constexpr int kMaxImageSide = 1024;
constexpr size_t kMaxFileBytes = 4 * kMaxImageBytes + 64 * 1024;  // one creation
constexpr size_t kMaxPackItems = 50;
constexpr size_t kMaxPackBytes = 100 * 1024 * 1024;
constexpr int kMaxName = 32, kMaxAuthor = 16, kMaxDescription = 400;  // characters

enum Kind { COLOR = 1, STYLE = 2, FULL = 3 };
enum Shape { RIBBON = 0, DOTS = 1, STAR = 2, HEART = 3 };
// How a trail picture is laid along the path: stamped one by one, repeated
// like tiles, or stretched over the whole trail.
enum TrailMode { DOTTED = 0, TILED = 1, STRETCHED = 2 };

struct Picture {
    std::string name;            // file name it came from
    std::vector<uint8_t> bytes;  // the original PNG or JPG
    int w = 0, h = 0;
    mutable uint64_t key = 0;  // cache key for the decoded picture
    bool empty() const { return bytes.empty(); }
};

// Sliders hold decimals: 100 is normal for a percentage, and the editor lets
// people type exact values. Spin is degrees (a fixed tilt) or, with the matching
// *Speed flag, degrees per second. Switches and choices are whole numbers.
struct Creation {
    std::string id;  // the library's name for it; never read from a file
    int kind = FULL;
    std::string name, author, description;
    // Color
    float hue = 197, sat = 76, bri = 100, colorGlow = 100;
    int twoTone = 0;
    float tailHue = 322;
    int rainbow = 0;
    // Style
    int shape = RIBBON;
    float spacing = 100, taper = 100, fade = 100, styleGlow = 100, thickness = 100;
    int trailMode = DOTTED;
    // Full custom
    float cursorSize = 100, cursorSpin = 0;
    int cursorSpeed = 0;
    int trailColors = 0;  // 1 = no trail picture: a plain ribbon from the color sliders
    float trailSize = 100, trailSpin = 0;
    int trailSpeed = 0;
    int particles = 0;
    float amount = 100, pSpeed = 100, gravity = 100, lifetime = 1500, spread = 100, pSpin = 0;
    int pSpinSpeed = 0;
    // Click bursts
    int bursts = 0;
    float burstAmount = 100, burstLeft = 100, burstRight = 100, burstStrength = 100;
    int ripple = 0;
    Picture cursorImage, trailImage, particleImage, trayIcon;
};

struct IntField { uint16_t tag; int Creation::*member; int lo, hi; };
inline const std::vector<IntField>& intFields() {
    typedef Creation C;
    static const std::vector<IntField> f = {
        {14, &C::twoTone, 0, 1},      {16, &C::rainbow, 0, 1},     {20, &C::shape, 0, 3},
        {32, &C::cursorSpeed, 0, 1},  {42, &C::trailSpeed, 0, 1},  {43, &C::trailMode, 0, 2},
        {44, &C::trailColors, 0, 1},  {50, &C::particles, 0, 1},   {57, &C::pSpinSpeed, 0, 1},
        {70, &C::bursts, 0, 1},       {75, &C::ripple, 0, 1}};
    return f;
}
// Slider values. Files keep them as hundredths, so 12.5 is stored as 1250.
struct FloatField { uint16_t tag; float Creation::*member; float lo, hi; };
inline const std::vector<FloatField>& floatFields() {
    typedef Creation C;
    static const std::vector<FloatField> f = {
        {10, &C::hue, 0, 360},         {11, &C::sat, 0, 100},          {12, &C::bri, 20, 100},
        {13, &C::colorGlow, 0, 200},   {15, &C::tailHue, 0, 360},      {21, &C::spacing, 65, 175},
        {22, &C::taper, 25, 200},      {23, &C::fade, 50, 145},        {24, &C::styleGlow, 0, 200},
        {45, &C::thickness, 40, 250},  {30, &C::cursorSize, 25, 200},  {31, &C::cursorSpin, -360, 360},
        {40, &C::trailSize, 25, 200},  {41, &C::trailSpin, -360, 360}, {51, &C::amount, 25, 250},
        {52, &C::pSpeed, 25, 300},     {53, &C::gravity, 25, 250},     {54, &C::lifetime, 350, 3500},
        {55, &C::spread, 30, 225},     {56, &C::pSpin, -360, 360},     {71, &C::burstAmount, 25, 300},
        {72, &C::burstLeft, 0, 200},   {73, &C::burstRight, 0, 200},   {74, &C::burstStrength, 25, 300}};
    return f;
}
inline bool same(float a, float b) { return std::fabs(a - b) < 0.005f; }
struct PictureField { uint16_t tag; Picture Creation::*member; };
inline const std::vector<PictureField>& pictureFields() {
    static const std::vector<PictureField> f = {{60, &Creation::cursorImage}, {61, &Creation::trailImage},
                                                {62, &Creation::particleImage}, {63, &Creation::trayIcon}};
    return f;
}

// ---------- text ----------

// Keeps well-formed UTF-8 without control characters, up to maxChars characters.
inline std::string cleanText(const std::string& in, int maxChars, bool newlines = false) {
    std::string out;
    int chars = 0;
    for (size_t i = 0; i < in.size() && chars < maxChars;) {
        const unsigned char c = (unsigned char)in[i];
        const int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!len || i + len > in.size()) { ++i; continue; }
        uint32_t cp = len == 1 ? c : c & (0x7F >> len);
        bool ok = true;
        for (int k = 1; k < len; ++k) {
            const unsigned char d = (unsigned char)in[i + k];
            if ((d & 0xC0) != 0x80) { ok = false; break; }
            cp = cp << 6 | (d & 0x3F);
        }
        const uint32_t least[5] = {0, 0, 0x80, 0x800, 0x10000};
        if (!ok || cp < least[len] || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) { ++i; continue; }
        const bool control = cp < 32 || (cp >= 127 && cp < 160) || (cp >= 0x202A && cp <= 0x202E) ||
                             (cp >= 0x2066 && cp <= 0x2069);
        if (!control || (newlines && cp == '\n')) { out.append(in, i, len); ++chars; }
        i += len;
    }
    return out;
}
inline int charCount(const std::string& s) {
    int n = 0;
    for (char c : s) n += ((unsigned char)c & 0xC0) != 0x80;
    return n;
}
inline void popChar(std::string& s) {
    while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
}
inline std::string trimmed(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\n')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\n')) ++i;
    return s.substr(i);
}

// A name that is safe to suggest as a Windows file name.
inline std::string safeFileName(const std::string& name) {
    std::string out;
    for (char c : cleanText(name, 60))
        if (!std::strchr("\\/:*?\"<>|", c)) out += c;
    while (!out.empty() && (out.back() == '.' || out.back() == ' ')) out.pop_back();
    while (!out.empty() && (out.front() == '.' || out.front() == ' ')) out.erase(out.begin());
    if (out.empty()) return "My creation";
    std::string stem = out.substr(0, out.find('.'));
    for (char& c : stem) c = (char)(c >= 'a' && c <= 'z' ? c - 32 : c);
    const bool device = stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
                        (stem.size() == 4 && (stem.compare(0, 3, "COM") == 0 || stem.compare(0, 3, "LPT") == 0) &&
                         stem[3] >= '0' && stem[3] <= '9');
    return device ? "_" + out : out;
}

// ---------- images ----------

enum ImageCheck { IMAGE_OK, NOT_AN_IMAGE, TOO_MANY_BYTES, TOO_MANY_PIXELS };

// Reads the size from a PNG or JPG header, without decoding anything.
inline bool imageSize(const std::vector<uint8_t>& b, int& w, int& h) {
    auto be = [&](size_t at, int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; ++i) v = v << 8 | b[at + i];
        return v;
    };
    static const uint8_t png[8] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    if (b.size() >= 33 && std::memcmp(b.data(), png, 8) == 0) {
        if (be(8, 4) != 13 || std::memcmp(b.data() + 12, "IHDR", 4) != 0) return false;
        const uint32_t pw = be(16, 4), ph = be(20, 4);
        if (!pw || !ph || pw > 0x7FFFFF || ph > 0x7FFFFF) return false;
        w = (int)pw;
        h = (int)ph;
        return true;
    }
    if (b.size() < 4 || b[0] != 0xFF || b[1] != 0xD8) return false;
    int found = 0, fw = 0, fh = 0;
    for (size_t i = 2; i + 4 <= b.size();) {
        if (b[i] != 0xFF) { ++i; continue; }
        const uint8_t m = b[i + 1];
        if (m == 0xFF) { ++i; continue; }
        if (m == 0x00 || m == 0x01 || (m >= 0xD0 && m <= 0xD8)) { i += 2; continue; }
        if (m == 0xD9 || m == 0xDA) break;  // the picture data starts: no more headers
        const size_t len = be(i + 2, 2);
        if (len < 2 || i + 2 + len > b.size()) return false;
        if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
            if (len < 7 || ++found > 1) return false;  // two sizes would be a trick
            fh = (int)be(i + 5, 2);
            fw = (int)be(i + 7, 2);
        }
        i += 2 + len;
    }
    if (found != 1 || !fw || !fh) return false;
    w = fw;
    h = fh;
    return true;
}

inline ImageCheck checkImage(const std::vector<uint8_t>& b, int& w, int& h) {
    w = h = 0;
    if (b.size() > kMaxImageBytes) {
        imageSize(b, w, h);
        return TOO_MANY_BYTES;
    }
    if (!imageSize(b, w, h)) return NOT_AN_IMAGE;
    return w > kMaxImageSide || h > kMaxImageSide ? TOO_MANY_PIXELS : IMAGE_OK;
}

// ---------- files ----------

struct Writer {
    std::vector<uint8_t> out;
    void raw(const void* p, size_t n) { out.insert(out.end(), (const uint8_t*)p, (const uint8_t*)p + n); }
    void u16(uint32_t v) { out.push_back(v & 255); out.push_back(v >> 8 & 255); }
    void u32(uint32_t v) { u16(v & 0xFFFF); u16(v >> 16); }
    void field(uint16_t tag, const void* p, size_t n) { u16(tag); u32((uint32_t)n); raw(p, n); }
};

struct Reader {
    const uint8_t* p;
    size_t n, at = 0;
    bool ok = true;
    Reader(const uint8_t* data, size_t size) : p(data), n(size) {}
    const uint8_t* take(size_t len) {
        if (!ok || len > n - at) { ok = false; return nullptr; }
        const uint8_t* r = p + at;
        at += len;
        return r;
    }
    uint32_t u16() { const uint8_t* b = take(2); return b ? b[0] | b[1] << 8 : 0; }
    uint32_t u32() { const uint32_t lo = u16(), hi = u16(); return lo | hi << 16; }
};

inline std::vector<uint8_t> save(const Creation& c) {
    Writer w;
    uint32_t count = 0;
    w.raw("CSTR", 4);
    w.u16(2);  // version 2: slider values are hundredths (version 1 held whole numbers)
    w.u16(0);  // field count, filled in below
    auto integer = [&](uint16_t tag, int v) {
        Writer b;
        b.u32((uint32_t)v);
        w.field(tag, b.out.data(), 4);
        ++count;
    };
    auto text = [&](uint16_t tag, const std::string& s) { w.field(tag, s.data(), s.size()); ++count; };
    integer(1, c.kind);
    text(2, c.name);
    text(3, c.author);
    text(4, c.description);
    for (const IntField& f : intFields()) integer(f.tag, c.*f.member);
    for (const FloatField& f : floatFields()) integer(f.tag, (int)std::lround(c.*f.member * 100));
    for (const PictureField& f : pictureFields()) {
        const Picture& p = c.*f.member;
        if (p.empty()) continue;
        Writer b;
        b.u16((uint32_t)p.name.size());
        b.raw(p.name.data(), p.name.size());
        b.raw(p.bytes.data(), p.bytes.size());
        w.field(f.tag, b.out.data(), b.out.size());
        ++count;
    }
    w.out[6] = count & 255;
    w.out[7] = count >> 8 & 255;
    return w.out;
}

// Returns false and says why if the bytes are not a sound creation.
inline bool load(const uint8_t* data, size_t size, Creation& out, std::string& error) {
    if (size > kMaxFileBytes) { error = "That file is too big."; return false; }
    Reader r(data, size);
    const uint8_t* magic = r.take(4);
    if (!magic || std::memcmp(magic, "CSTR", 4) != 0) { error = "That isn't a .cstr file."; return false; }
    const uint32_t version = r.u16();
    if (version < 1 || version > 2) { error = "Made by a newer Cursor Trailblazer."; return false; }
    const uint32_t count = r.u16();
    Creation c;
    bool haveKind = false;
    for (uint32_t i = 0; i < count && r.ok; ++i) {
        const uint16_t tag = (uint16_t)r.u16();
        const uint32_t len = r.u32();
        const uint8_t* b = r.take(len);
        if (!b) break;
        Reader v(b, len);
        const int number = len == 4 ? (int32_t)v.u32() : 0;
        const std::string text((const char*)b, tag >= 2 && tag <= 4 ? std::min<uint32_t>(len, 4096) : 0);
        if (tag == 1) {
            if (number < COLOR || number > FULL) { error = "Unknown kind of creation."; return false; }
            c.kind = number;
            haveKind = true;
        } else if (tag == 2) {
            c.name = cleanText(text, kMaxName);
        } else if (tag == 3) {
            c.author = cleanText(text, kMaxAuthor);
        } else if (tag == 4) {
            c.description = cleanText(text, kMaxDescription, true);
        }
        for (const IntField& f : intFields())
            if (f.tag == tag && len == 4) c.*f.member = std::clamp(number, f.lo, f.hi);
        for (const FloatField& f : floatFields())
            if (f.tag == tag && len == 4)
                c.*f.member = std::clamp(version == 1 ? (float)number : number / 100.f, f.lo, f.hi);
        for (const PictureField& f : pictureFields()) {
            if (f.tag != tag) continue;
            Reader body(b, len);
            const uint32_t nameLen = body.u16();
            const uint8_t* name = body.take(nameLen);
            if (!name) { error = "A picture in the file is damaged."; return false; }
            Picture p;
            p.name = cleanText(std::string((const char*)name, nameLen), 80);
            p.bytes.assign(b + body.at, b + len);
            if (checkImage(p.bytes, p.w, p.h) != IMAGE_OK) {
                error = "A picture in the file breaks the limits (PNG or JPG, 10 MB, 1024x1024).";
                return false;
            }
            c.*f.member = std::move(p);
        }
    }
    if (!r.ok || !haveKind) { error = "The file is damaged."; return false; }
    out = std::move(c);
    return true;
}

inline std::vector<uint8_t> savePack(const std::vector<const Creation*>& items) {
    Writer w;
    w.raw("CPAK", 4);
    w.u16(1);
    w.u16((uint32_t)items.size());
    for (const Creation* c : items) {
        const std::vector<uint8_t> one = save(*c);
        w.u32((uint32_t)one.size());
        w.raw(one.data(), one.size());
    }
    return w.out;
}

// Opens a .cstr or a .cstrpak. A pack is all or nothing.
inline bool loadAny(const std::vector<uint8_t>& data, std::vector<Creation>& out, std::string& error) {
    out.clear();
    if (data.size() >= 4 && std::memcmp(data.data(), "CPAK", 4) == 0) {
        if (data.size() > kMaxPackBytes) { error = "That pack is over 100 MB."; return false; }
        Reader r(data.data(), data.size());
        r.take(4);
        if (r.u16() != 1) { error = "Made by a newer Cursor Trailblazer."; return false; }
        const uint32_t count = r.u16();
        if (!count || count > kMaxPackItems) { error = "A pack holds 1 to 50 creations."; return false; }
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t len = r.u32();
            const uint8_t* b = r.take(len);
            Creation c;
            if (!b || !load(b, len, c, error)) {
                if (!b) error = "The pack is damaged.";
                out.clear();
                return false;
            }
            out.push_back(std::move(c));
        }
        return true;
    }
    Creation c;
    if (!load(data.data(), data.size(), c, error)) return false;
    out.push_back(std::move(c));
    return true;
}

// ---------- validation ----------

enum Tab { TAB_LOOK, TAB_CURSOR, TAB_TRAIL, TAB_PARTICLES, TAB_META, TAB_CHECK };

struct Issue {
    bool problem;  // problems block exporting; warnings don't
    std::string text;
    int tab;  // where to fix it
};

inline std::vector<Issue> validate(const Creation& c) {
    std::vector<Issue> out;
    if (trimmed(c.name).empty()) out.push_back({true, "Give your creation a name", TAB_META});
    if (trimmed(c.author).empty()) out.push_back({true, "Sign it with your name", TAB_META});
    if (c.kind == FULL) {
        if (c.cursorImage.empty() && c.trailImage.empty() && !c.particles && !c.bursts && !c.trailColors &&
            same(c.cursorSize, 100) && same(c.trailSize, 100) && same(c.spacing, 100) && same(c.fade, 100) &&
            same(c.cursorSpin, 0) && same(c.trailSpin, 0))
            out.push_back({false, "Nothing is customised yet", TAB_CURSOR});
        const struct { const Picture* p; const char* what; int tab; } pictures[3] = {
            {&c.cursorImage, "Cursor", TAB_CURSOR}, {&c.trailImage, "Trail", TAB_TRAIL},
            {&c.particleImage, "Particle", TAB_PARTICLES}};
        for (const auto& it : pictures)
            if (!it.p->empty() && !(it.p == &c.trailImage && c.trailColors) && (it.p->w > 512 || it.p->h > 512))
                out.push_back({false, std::string(it.what) + " image is large and will be shrunk a lot", it.tab});
        if (c.particles && c.amount * c.lifetime > 150 * 2500)
            out.push_back({false, "Lots of long-lived particles may slow older PCs", TAB_PARTICLES});
        if (c.trayIcon.empty()) out.push_back({false, "No tray icon: the normal one is used", TAB_META});
    }
    if (c.kind == STYLE && !c.trailImage.empty() && (c.trailImage.w > 512 || c.trailImage.h > 512))
        out.push_back({false, "Trail image is large and will be shrunk a lot", TAB_LOOK});
    if (trimmed(c.description).empty()) out.push_back({false, "A description helps people pick it", TAB_META});
    std::stable_sort(out.begin(), out.end(), [](const Issue& a, const Issue& b) { return a.problem > b.problem; });
    return out;
}
inline int problemCount(const Creation& c) {
    int n = 0;
    for (const Issue& i : validate(c)) n += i.problem;
    return n;
}

}  // namespace wk
