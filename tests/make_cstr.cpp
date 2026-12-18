// make_cstr out.cstr: writes a creation with particles and click bursts, for testing.
#include <cstdio>
#include "../src/creation.h"
int main(int argc, char** argv) {
    wk::Creation c;
    c.kind = wk::FULL;
    c.name = "Sparkler";
    c.author = "test";
    c.trailColors = 1;
    c.hue = 320;
    c.particles = 1;
    c.bursts = 1;
    c.ripple = 1;
    std::vector<uint8_t> data = wk::save(c);
    FILE* f = std::fopen(argv[1], "wb");
    std::fwrite(data.data(), 1, data.size(), f);
    return std::fclose(f);
}
