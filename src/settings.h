// The settings file: ~/.config/cursor-trailblazer/config.ini
#pragma once
#include "model.h"

namespace settings {

// Fills the model from the file. Anything missing or out of range keeps its default.
// defaultDot is what "Dot cursor" starts as when the file has no opinion.
void load(Model& model, bool defaultDot);
void save(const Model& model);

// The unit tests and --print-config read these too.
std::string path();

}  // namespace settings
