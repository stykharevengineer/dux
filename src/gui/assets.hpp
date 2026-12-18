#pragma once

#include <cstddef>

// Binary assets embedded at build time by cmake/EmbedFiles.cmake.
namespace dux_assets {

#define DUX_ASSET(name)                    \
    extern const unsigned char name[];     \
    extern const std::size_t name##_size;

DUX_ASSET(font_ui_regular)      // Inter Regular (subset)
DUX_ASSET(font_ui_bold)         // Inter SemiBold (subset)
DUX_ASSET(font_display)         // Montserrat ExtraBold (subset)
DUX_ASSET(font_mono_regular)    // Anonymous Pro Regular
DUX_ASSET(font_mono_bold)       // Anonymous Pro Bold
DUX_ASSET(icon_32)              // raw RGBA 32x32
DUX_ASSET(icon_64)              // raw RGBA 64x64
DUX_ASSET(icon_128)             // raw RGBA 128x128

#undef DUX_ASSET

}  // namespace dux_assets
