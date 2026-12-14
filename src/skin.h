// The imported osu! skin, kept in ~/.local/share/cursor-trailblazer/skin.
#pragma once
#include <memory>
#include <string>
#include "trail.h"

namespace skin {

// Extracts the images from an .osk, replacing any earlier import. On failure the
// earlier import is left alone and error says why.
bool import(const std::string& oskPath, std::string& error);

std::shared_ptr<const trail::Skin> load();  // null if nothing has been imported

// PNG bytes to premultiplied BGRA. Also used by the tests.
bool decodePng(const unsigned char* data, size_t size, trail::Sprite& out);

}  // namespace skin
