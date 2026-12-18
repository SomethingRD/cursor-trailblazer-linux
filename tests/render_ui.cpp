// Renders the app window to a PNG without any display, for checking the look.
//   render_ui out.png [skin.osk] [--maximized] [--details] [--settings]
#include <cstdio>
#include <cstring>
#include <string>
#include "../src/common.h"
#include "../src/gfx_cairo.h"
#include "../src/images.h"
#include "../src/library.h"

struct TestHost : Host {
    Model m;
    Model& model() override { return m; }
    void apply() override {}
    void toggleStartup() override {}
    void quit() override {}
    void closeWindow() override {}
    void minimizeWindow() override {}
    void toggleMaximize() override {}
    std::vector<std::string> pickImage() override { return {}; }
    std::vector<std::string> pickImport() override { return {}; }
    std::string pickSave(const std::string&, bool) override { return ""; }
    long long fileSize(const std::string& p) override { return library::fileSize(p); }
    bool readFile(const std::string& p, size_t most, std::vector<uint8_t>& out) override { return library::readFile(p, most, out); }
    bool writeFile(const std::string&, const std::vector<uint8_t>&) override { return false; }
    bool importSkin(const std::string& p, wk::Creation& out, std::string& why) override { return images::importOsk(p, out, why); }
    bool store(const wk::Creation&) override { return true; }
    void erase(const std::string&) override {}
    std::string newId() override { static int n = 0; char b[20]; snprintf(b, sizeof b, "%016d", ++n); return b; }
};

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    gfx::loadFonts(argc > 0 && std::getenv("CURSOR_TRAILBLAZER_DATA") ? std::getenv("CURSOR_TRAILBLAZER_DATA")
                                                                       : "data");
    TestHost host;
    host.m.art.decode = images::decode;
    bool maximized = false, details = false, settings = false;
    for (int i = 2; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--maximized")) maximized = true;
        else if (!std::strcmp(argv[i], "--details")) details = true;
        else if (!std::strcmp(argv[i], "--settings")) settings = true;
        else {
            wk::Creation c;
            std::string err;
            if (!images::importOsk(argv[i], c, err)) { std::fprintf(stderr, "import: %s\n", err.c_str()); return 1; }
            c.id = host.newId();
            host.m.creations.push_back(c);
            host.m.fullId = c.id;
        }
    }
    ui::Ui ui(host);
    ui.animations = false;
    ui.maximized = maximized;
    if (maximized) { ui.width = 1600; ui.height = 900; }
    const float scale = 1.f;
    const int w = (int)(ui.width * scale), h = (int)(ui.height * scale);
    std::vector<uint32_t> px((size_t)w * h, 0);
    gfx::CairoGfx g;
    double t = 5.0;
    for (int frame = 0; frame < 3; ++frame) {  // a few frames so tweens settle
        std::fill(px.begin(), px.end(), 0);
        g.begin(px.data(), w, h, w);
        ui.draw(g, t, scale);
        g.end();
        if (frame == 0 && details) ui.mouseUp(1200, 700, t);  // no-op, just to exercise input
        t += 0.5;
    }
    cairo_surface_t* s = cairo_image_surface_create_for_data((unsigned char*)px.data(),
                                                             CAIRO_FORMAT_ARGB32, w, h, w * 4);
    cairo_status_t st = cairo_surface_write_to_png(s, argv[1]);
    cairo_surface_destroy(s);
    return st == CAIRO_STATUS_SUCCESS ? 0 : 1;
}
