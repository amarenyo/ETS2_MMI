#pragma once
#include <string>

namespace mmi {

// Size of the placeholder texture. Matches CreateTexture2D interception.
constexpr unsigned int kPlaceholderWidth = 64;
constexpr unsigned int kPlaceholderHeight = 2048;

// Writes pure-black fallback gps.dds and gps.tobj into Documents folder if missing
// or if they contain the legacy red-framed dummy data.
// This ensures that the red frame can never appear again and the plugin works out-of-the-box.
bool EnsureScreenAssets();

} // namespace mmi
