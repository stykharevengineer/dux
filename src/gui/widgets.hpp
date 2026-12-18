#pragma once

#include <string>

#include "imgui.h"

namespace dux::gui {

enum class Icon {
    Folder, File, Up, Back, Refresh, Home, Gear, Search, Close, Drive, Copy, Reveal, Info, Warning,
    Chevron, Play, Clock, Layers, Grid, Star
};

enum class ButtonKind { Primary, Secondary, Ghost };

void draw_icon(ImDrawList* dl, Icon icon, ImVec2 pos, float size, ImU32 col);

// Square button with an icon and a tooltip. `active` draws it highlighted.
bool icon_button(const char* id, Icon icon, const char* tooltip, bool active = false);

// Button with optional icon. size.x == 0 -> fit to text.
bool button(const char* label, ButtonKind kind, Icon icon = Icon::Star, bool with_icon = false,
            ImVec2 size = ImVec2(0, 0));

// Pill-shaped segmented control. Returns true when the value changed.
bool segmented(const char* id, int* value, const char* const* labels, int count);

// Horizontal bar showing `fraction` filled, drawn at the cursor.
void size_bar(ImVec2 size, float fraction, ImU32 color);

void tooltip(const char* text);

// Small, letter-spaced, upper-case heading ("QUICK START").
void section_label(const char* text);
// Upper-cases Latin and Cyrillic letters of a UTF-8 string.
std::string to_upper(const std::string& s);

// Text helpers
ImVec2 text_size(ImFont* font, float size, const char* text, const char* end = nullptr);
std::string ellipsize(ImFont* font, float size, const std::string& text, float max_width);
// Middle ellipsis keeps the end of a path visible: "/home/…/projects/dux".
std::string ellipsize_middle(ImFont* font, float size, const std::string& text, float max_width);
void gradient_text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text, ImU32 left,
                   ImU32 right);
// Letter-spaced text; returns its width.
float spaced_text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text, float spacing,
                  ImU32 col, bool measure_only = false);
void gradient_fill(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 left, ImU32 right, float rounding);

// Branding
void logo_mark(ImDrawList* dl, ImVec2 center, float radius, float rotation);
// "a STYKHAREV PRODUCTION" credit. Returns its size. If `draw` is false, only measures.
ImVec2 brand_credit(ImDrawList* dl, ImVec2 pos, float size, bool draw = true);

}  // namespace dux::gui
