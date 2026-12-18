#pragma once

#include "imgui.h"

namespace dux::gui {

// Unscaled font sizes (DPI scale is applied globally by ImGui).
constexpr float kFontSmall = 13.0f;
constexpr float kFontBody = 15.0f;
constexpr float kFontLarge = 18.0f;
constexpr float kFontTitle = 24.0f;

void load_fonts();

// Theme-aware font choices.
ImFont* font_body();
ImFont* font_bold();
ImFont* font_display();
ImFont* font_mono();

}  // namespace dux::gui
