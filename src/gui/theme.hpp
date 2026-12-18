#pragma once

#include <array>
#include <string>

#include "filetypes.hpp"
#include "i18n.hpp"
#include "imgui.h"

namespace dux::gui {

enum class ThemeId { Nebula = 0, Daylight, Phosphor, Count };

enum class Decor { Stars, Dots, Scanlines };

struct Theme {
    const char* key;               // stored in settings
    S name;
    bool dark;
    Decor decor;
    bool mono;                     // use the monospace font for the whole UI
    float rounding;

    ImU32 bg_top, bg_bottom;       // window background gradient
    ImU32 glow_a, glow_b;          // decorative glows
    ImU32 panel, panel_alt, border;
    ImU32 text, text_dim, text_faint;
    ImU32 accent, accent2, on_accent;
    ImU32 good, warn, bad;
    ImU32 hidden;                  // "N smaller files" blocks
    std::array<ImU32, 12> palette;                                 // treemap folder colors
    std::array<ImU32, static_cast<int>(Category::Count)> category;  // by file type
};

const Theme& theme();
ThemeId theme_id();
void set_theme(ThemeId id);
ThemeId theme_from_key(const std::string& key);
const Theme& theme_by_id(ThemeId id);

// Pushes the theme into ImGui's style. `scale` is the DPI scale.
void apply_style(float scale);

// Draws the themed background (gradient + decoration) into the background draw list.
void draw_background(ImDrawList* dl, ImVec2 min, ImVec2 max, float time);

// Color helpers
ImU32 with_alpha(ImU32 c, float a);
ImU32 mix(ImU32 a, ImU32 b, float t);
ImU32 lighten(ImU32 c, float amount);   // towards white
ImU32 darken(ImU32 c, float amount);    // towards black
float luminance(ImU32 c);
ImVec4 to_vec4(ImU32 c);

}  // namespace dux::gui
