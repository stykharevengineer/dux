#include "theme.hpp"

#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dux::gui {

namespace {

constexpr ImU32 rgb(std::uint32_t hex, std::uint8_t a = 255) {
    return IM_COL32((hex >> 16) & 0xFF, (hex >> 8) & 0xFF, hex & 0xFF, a);
}

const Theme kThemes[] = {
    // ------------------------------------------------------------- Nebula
    {
        "nebula", S::ThemeNebula, true, Decor::Stars, false, 10.0f,
        rgb(0x0B0820), rgb(0x160D36),
        rgb(0x7C3AED, 46), rgb(0x0891B2, 40),
        rgb(0x1A1440, 220), rgb(0x241B52, 235), rgb(0x34296E),
        rgb(0xEEEBFF), rgb(0xA49DD6), rgb(0x6B63A3),
        rgb(0x8B5CF6), rgb(0x22D3EE), rgb(0xFFFFFF),
        rgb(0x34D399), rgb(0xFBBF24), rgb(0xF87171),
        rgb(0x3A3170),
        {rgb(0x8B5CF6), rgb(0x22D3EE), rgb(0xF472B6), rgb(0xFBBF24), rgb(0x34D399), rgb(0x60A5FA),
         rgb(0xFB923C), rgb(0xA3E635), rgb(0xFB7185), rgb(0x2DD4BF), rgb(0x818CF8), rgb(0xE879F9)},
        {rgb(0xF472B6), rgb(0x8B5CF6), rgb(0x22D3EE), rgb(0xFBBF24), rgb(0x60A5FA), rgb(0x34D399),
         rgb(0xFB923C), rgb(0x6E67A6)},
    },
    // ------------------------------------------------------------- Daylight
    {
        "daylight", S::ThemeDaylight, false, Decor::Dots, false, 8.0f,
        rgb(0xF6F7FC), rgb(0xE8EBF7),
        rgb(0x6366F1, 26), rgb(0x0EA5E9, 22),
        rgb(0xFFFFFF, 235), rgb(0xF1F3FB), rgb(0xD9DEEE),
        rgb(0x1B1F3B), rgb(0x5E6489), rgb(0x9AA0BF),
        rgb(0x4F46E5), rgb(0x0EA5E9), rgb(0xFFFFFF),
        rgb(0x059669), rgb(0xD97706), rgb(0xDC2626),
        rgb(0xC9CEE2),
        {rgb(0x6366F1), rgb(0x0EA5E9), rgb(0xEC4899), rgb(0xF59E0B), rgb(0x10B981), rgb(0x3B82F6),
         rgb(0xF97316), rgb(0x84CC16), rgb(0xF43F5E), rgb(0x14B8A6), rgb(0x8B5CF6), rgb(0xD946EF)},
        {rgb(0xEC4899), rgb(0x6366F1), rgb(0x0EA5E9), rgb(0xF59E0B), rgb(0x3B82F6), rgb(0x10B981),
         rgb(0xF97316), rgb(0xA3A9C6)},
    },
    // ------------------------------------------------------------- Phosphor
    {
        "phosphor", S::ThemePhosphor, true, Decor::Scanlines, true, 2.0f,
        rgb(0x040A06), rgb(0x07140B),
        rgb(0x39FF88, 20), rgb(0xFFB000, 14),
        rgb(0x0A1A0F, 230), rgb(0x0F2516), rgb(0x1D4A2A),
        rgb(0xB8FFCB), rgb(0x5DB27A), rgb(0x346B47),
        rgb(0x39FF88), rgb(0xFFB000), rgb(0x03140A),
        rgb(0x39FF88), rgb(0xFFB000), rgb(0xFF5F56),
        rgb(0x163A22),
        {rgb(0x39FF88), rgb(0xFFB000), rgb(0x1FC46A), rgb(0xFFD166), rgb(0x7CFFB2), rgb(0xFF8C42),
         rgb(0x10A35A), rgb(0xD4FF6B), rgb(0xFF6B35), rgb(0x5CE1C6), rgb(0x9BE564), rgb(0xE8A33D)},
        {rgb(0xFFB000), rgb(0x39FF88), rgb(0x5CE1C6), rgb(0xFF8C42), rgb(0x7CFFB2), rgb(0xD4FF6B),
         rgb(0xFF6B35), rgb(0x2F6B45)},
    },
};

ThemeId g_theme = ThemeId::Nebula;

// Deterministic hash -> [0,1)
float hash01(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return static_cast<float>(x & 0xFFFFFF) / static_cast<float>(0x1000000);
}

// True radial gradient: a triangle mesh with per-vertex alpha, interpolated by the GPU.
void soft_glow(ImDrawList* dl, ImVec2 c, float radius, ImU32 color) {
    const int seg = 96, rings = 10;
    const float base_a = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    const ImVec2 uv = dl->_Data->TexUvWhitePixel;
    const int vtx = 1 + seg * rings;
    const int idx = seg * 3 + (rings - 1) * seg * 6;
    dl->PrimReserve(idx, vtx);
    const auto base = static_cast<unsigned int>(dl->_VtxCurrentIdx);
    dl->PrimWriteVtx(c, uv, with_alpha(color, base_a));
    for (int r = 1; r <= rings; ++r) {
        float f = 1.0f - static_cast<float>(r) / rings;
        float a = base_a * f * f * (3.0f - 2.0f * f);  // smoothstep falloff
        float rr = radius * static_cast<float>(r) / rings;
        for (int k = 0; k < seg; ++k) {
            float ang = static_cast<float>(k) / seg * 6.2831853f;
            dl->PrimWriteVtx(ImVec2(c.x + std::cos(ang) * rr, c.y + std::sin(ang) * rr), uv, with_alpha(color, a));
        }
    }
    auto I = [&](unsigned int i) { dl->PrimWriteIdx(static_cast<ImDrawIdx>(base + i)); };
    for (int k = 0; k < seg; ++k) {
        I(0);
        I(1 + static_cast<unsigned int>(k));
        I(1 + static_cast<unsigned int>((k + 1) % seg));
    }
    for (int r = 0; r < rings - 1; ++r) {
        unsigned int in0 = 1 + static_cast<unsigned int>(r * seg), out0 = in0 + seg;
        for (int k = 0; k < seg; ++k) {
            unsigned int a = static_cast<unsigned int>(k), b = static_cast<unsigned int>((k + 1) % seg);
            I(in0 + a); I(out0 + a); I(out0 + b);
            I(in0 + a); I(out0 + b); I(in0 + b);
        }
    }
}

}  // namespace

const Theme& theme() { return kThemes[static_cast<int>(g_theme)]; }
ThemeId theme_id() { return g_theme; }
void set_theme(ThemeId id) { g_theme = id; }
const Theme& theme_by_id(ThemeId id) { return kThemes[static_cast<int>(id)]; }

ThemeId theme_from_key(const std::string& key) {
    for (int i = 0; i < static_cast<int>(ThemeId::Count); ++i)
        if (key == kThemes[i].key) return static_cast<ThemeId>(i);
    return ThemeId::Nebula;
}

ImVec4 to_vec4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

ImU32 with_alpha(ImU32 c, float a) {
    a = std::clamp(a, 0.0f, 1.0f);
    return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a * 255.0f + 0.5f) << IM_COL32_A_SHIFT);
}

ImU32 mix(ImU32 a, ImU32 b, float t) {
    ImVec4 x = to_vec4(a), y = to_vec4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t,
                                                 x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
}

ImU32 lighten(ImU32 c, float amount) {
    ImU32 white = (c & IM_COL32_A_MASK) | 0x00FFFFFF;
    return mix(c, white, amount);
}

ImU32 darken(ImU32 c, float amount) {
    ImU32 black = c & IM_COL32_A_MASK;
    return mix(c, black, amount);
}

float luminance(ImU32 c) {
    ImVec4 v = to_vec4(c);
    return 0.2126f * v.x + 0.7152f * v.y + 0.0722f * v.z;
}

void apply_style(float scale) {
    const Theme& t = theme();
    ImGuiStyle& s = ImGui::GetStyle();
    s = ImGuiStyle();
    s.FontSizeBase = 15.0f;
    s.FontScaleDpi = scale;

    s.WindowPadding = ImVec2(14, 12);
    s.FramePadding = ImVec2(10, 7);
    s.CellPadding = ImVec2(8, 5);
    s.ItemSpacing = ImVec2(8, 8);
    s.ItemInnerSpacing = ImVec2(6, 6);
    s.ScrollbarSize = 12;
    s.GrabMinSize = 10;
    s.WindowBorderSize = 0;
    s.ChildBorderSize = 1;
    s.PopupBorderSize = 1;
    s.FrameBorderSize = 0;
    s.TabBorderSize = 0;
    s.TabBarBorderSize = 1;
    s.TabBarOverlineSize = 2;
    s.WindowRounding = t.rounding;
    s.ChildRounding = t.rounding;
    s.FrameRounding = t.rounding * 0.7f;
    s.PopupRounding = t.rounding;
    s.ScrollbarRounding = t.rounding;
    s.GrabRounding = t.rounding * 0.6f;
    s.TabRounding = t.rounding * 0.6f;
    s.SelectableTextAlign = ImVec2(0, 0.5f);
    s.HoverDelayNormal = 0.35f;

    ImVec4* c = s.Colors;
    auto V = [](ImU32 col) { return to_vec4(col); };
    auto A = [&](ImU32 col, float a) { return V(with_alpha(col, a)); };

    c[ImGuiCol_Text] = V(t.text);
    c[ImGuiCol_TextDisabled] = V(t.text_dim);
    c[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ChildBg] = V(t.panel);
    c[ImGuiCol_PopupBg] = V(with_alpha(t.panel_alt, 0.98f));
    c[ImGuiCol_Border] = V(t.border);
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = V(t.panel_alt);
    c[ImGuiCol_FrameBgHovered] = V(mix(t.panel_alt, t.accent, 0.12f));
    c[ImGuiCol_FrameBgActive] = V(mix(t.panel_alt, t.accent, 0.22f));
    c[ImGuiCol_TitleBg] = V(t.panel);
    c[ImGuiCol_TitleBgActive] = V(t.panel_alt);
    c[ImGuiCol_TitleBgCollapsed] = V(t.panel);
    c[ImGuiCol_MenuBarBg] = V(t.panel);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = A(t.text_dim, 0.25f);
    c[ImGuiCol_ScrollbarGrabHovered] = A(t.text_dim, 0.45f);
    c[ImGuiCol_ScrollbarGrabActive] = A(t.accent, 0.7f);
    c[ImGuiCol_CheckMark] = V(t.accent);
    c[ImGuiCol_SliderGrab] = V(t.accent);
    c[ImGuiCol_SliderGrabActive] = V(t.accent2);
    c[ImGuiCol_Button] = V(t.panel_alt);
    c[ImGuiCol_ButtonHovered] = V(mix(t.panel_alt, t.accent, 0.18f));
    c[ImGuiCol_ButtonActive] = V(mix(t.panel_alt, t.accent, 0.32f));
    c[ImGuiCol_Header] = A(t.accent, 0.24f);
    c[ImGuiCol_HeaderHovered] = A(t.accent, 0.13f);
    c[ImGuiCol_HeaderActive] = A(t.accent, 0.32f);
    c[ImGuiCol_Separator] = V(t.border);
    c[ImGuiCol_SeparatorHovered] = A(t.accent, 0.6f);
    c[ImGuiCol_SeparatorActive] = V(t.accent);
    c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripHovered] = A(t.accent, 0.5f);
    c[ImGuiCol_ResizeGripActive] = V(t.accent);
    c[ImGuiCol_InputTextCursor] = V(t.accent);
    c[ImGuiCol_Tab] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TabHovered] = A(t.accent, 0.16f);
    c[ImGuiCol_TabSelected] = A(t.accent, 0.20f);
    c[ImGuiCol_TabSelectedOverline] = V(t.accent);
    c[ImGuiCol_TabDimmed] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TabDimmedSelected] = A(t.accent, 0.12f);
    c[ImGuiCol_TabDimmedSelectedOverline] = A(t.accent, 0.5f);
    c[ImGuiCol_PlotLines] = V(t.accent);
    c[ImGuiCol_PlotLinesHovered] = V(t.accent2);
    c[ImGuiCol_PlotHistogram] = V(t.accent);
    c[ImGuiCol_PlotHistogramHovered] = V(t.accent2);
    c[ImGuiCol_TableHeaderBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableBorderStrong] = V(t.border);
    c[ImGuiCol_TableBorderLight] = A(t.border, 0.6f);
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = A(t.text, t.dark ? 0.025f : 0.03f);
    c[ImGuiCol_TextLink] = V(t.accent2);
    c[ImGuiCol_TextSelectedBg] = A(t.accent, 0.35f);
    c[ImGuiCol_TreeLines] = V(t.border);
    c[ImGuiCol_DragDropTarget] = V(t.accent2);
    c[ImGuiCol_DragDropTargetBg] = A(t.accent2, 0.1f);
    c[ImGuiCol_UnsavedMarker] = V(t.accent);
    c[ImGuiCol_NavCursor] = V(t.accent2);
    c[ImGuiCol_NavWindowingHighlight] = V(t.accent2);
    c[ImGuiCol_NavWindowingDimBg] = A(t.bg_top, 0.6f);
    c[ImGuiCol_ModalWindowDimBg] = A(t.dark ? 0x00000000u : t.bg_bottom, t.dark ? 0.55f : 0.5f);

    s.ScaleAllSizes(scale);
}

void draw_background(ImDrawList* dl, ImVec2 min, ImVec2 max, float time) {
    const Theme& t = theme();
    dl->AddRectFilledMultiColor(min, max, t.bg_top, t.bg_top, t.bg_bottom, t.bg_bottom);
    const float w = max.x - min.x, h = max.y - min.y;
    const float diag = std::sqrt(w * w + h * h);

    switch (t.decor) {
        case Decor::Stars: {
            soft_glow(dl, ImVec2(min.x + w * 0.12f, min.y + h * 0.08f), diag * 0.42f, t.glow_a);
            soft_glow(dl, ImVec2(min.x + w * 0.92f, min.y + h * 0.95f), diag * 0.38f, t.glow_b);
            const int count = static_cast<int>(w * h / 9000.0f);
            for (int i = 0; i < count; ++i) {
                float x = min.x + hash01(static_cast<std::uint32_t>(i * 3 + 1)) * w;
                float y = min.y + hash01(static_cast<std::uint32_t>(i * 3 + 2)) * h;
                float m = hash01(static_cast<std::uint32_t>(i * 3 + 3));
                float tw = 0.55f + 0.45f * std::sin(time * (0.6f + m * 1.4f) + m * 40.0f);
                float a = (0.12f + 0.55f * m * m) * tw;
                float r = m > 0.93f ? 1.6f : (m > 0.6f ? 1.1f : 0.7f);
                dl->AddCircleFilled(ImVec2(x, y), r, with_alpha(t.text, a), 8);
                if (m > 0.975f) {  // a few bright stars with a cross flare
                    ImU32 fc = with_alpha(t.accent2, a * 0.5f);
                    dl->AddLine(ImVec2(x - 4, y), ImVec2(x + 4, y), fc);
                    dl->AddLine(ImVec2(x, y - 4), ImVec2(x, y + 4), fc);
                }
            }
            break;
        }
        case Decor::Dots: {
            soft_glow(dl, ImVec2(min.x + w * 0.85f, min.y + h * 0.05f), diag * 0.4f, t.glow_a);
            soft_glow(dl, ImVec2(min.x + w * 0.05f, min.y + h * 0.95f), diag * 0.35f, t.glow_b);
            const float step = 24.0f;
            ImU32 dot = with_alpha(t.text_faint, 0.35f);
            for (float y = min.y + step * 0.5f; y < max.y; y += step)
                for (float x = min.x + step * 0.5f; x < max.x; x += step) dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 1.5f, y + 1.5f), dot);
            break;
        }
        case Decor::Scanlines: {
            soft_glow(dl, ImVec2(min.x + w * 0.5f, min.y + h * 0.45f), diag * 0.55f, t.glow_a);
            ImU32 grid = with_alpha(t.accent, 0.035f);
            for (float x = min.x; x < max.x; x += 48.0f) dl->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), grid);
            for (float y = min.y; y < max.y; y += 48.0f) dl->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), grid);
            ImU32 line = IM_COL32(0, 0, 0, 70);
            for (float y = min.y; y < max.y; y += 3.0f) dl->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), line);
            // vignette
            ImU32 edge = IM_COL32(0, 0, 0, 150), clear = IM_COL32(0, 0, 0, 0);
            float vw = w * 0.18f, vh = h * 0.2f;
            dl->AddRectFilledMultiColor(min, ImVec2(min.x + vw, max.y), edge, clear, clear, edge);
            dl->AddRectFilledMultiColor(ImVec2(max.x - vw, min.y), max, clear, edge, edge, clear);
            dl->AddRectFilledMultiColor(min, ImVec2(max.x, min.y + vh), edge, edge, clear, clear);
            dl->AddRectFilledMultiColor(ImVec2(min.x, max.y - vh), max, clear, clear, edge, edge);
            break;
        }
    }
}

}  // namespace dux::gui
