// Pictures: decoding the PNG and JPG files inside creations, and turning an osu!
// skin (.osk) into a Workshop creation.
#pragma once
#include <string>
#include <vector>
#include "effects.h"

namespace images {

// PNG or JPG bytes to premultiplied BGRA. Fails (false) for anything over the
// creation limits, so a stranger's file can never make the app allocate much.
bool decode(const std::vector<uint8_t>& bytes, fx::Pixels& out);

// Reads an .osk and fills `out` with a full creation holding its cursor and trail
// pictures. On failure `why` says what went wrong, in plain words.
bool importOsk(const std::string& path, wk::Creation& out, std::string& why);

}  // namespace images
