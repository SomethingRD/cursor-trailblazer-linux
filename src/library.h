// The creations saved on this computer, one .cstr file each, in
// ~/.local/share/cursor-trailblazer/library. Also the small file helpers around it.
#pragma once
#include <string>
#include <vector>
#include "creation.h"

namespace library {

long long fileSize(const std::string& path);  // -1 if missing or not a regular file
// Reads at most `most` bytes from the start of a file.
bool readFile(const std::string& path, size_t most, std::vector<uint8_t>& out);
// Writes beside the target first, so a failure never leaves half a file.
bool writeFile(const std::string& path, const std::vector<uint8_t>& data);

std::string newId();  // the moment of creation, so sorting ids puts creations in order
bool store(const wk::Creation& c);
void erase(const std::string& id);
std::vector<wk::Creation> load();  // everything that still reads as a creation, oldest first

}  // namespace library
