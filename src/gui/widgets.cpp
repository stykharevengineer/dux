#include "widgets.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <vector>

#include "fonts.hpp"
#include "imgui_internal.h"
#include "theme.hpp"

namespace dux::gui {

namespace {

constexpr float kPi = 3.14159265358979f;

void arrow_head(ImDrawList* dl, ImVec2 tip, float angle, float len, ImU32 col) {
    ImVec2 l(tip.x - std::cos(angle - 0.6f) * len, tip.y - std::sin(angle - 0.6f) * len);
    ImVec2 r(tip.x - std::cos(angle + 0.6f) * len, tip.y - std::sin(angle + 0.6f) * len);
    dl->AddTriangleFilled(tip, l, r, col);
}

}  // namespace

void draw_icon(ImDrawList* dl, Icon icon, ImVec2 p, float s, ImU32 col) {
    const float t = std::max(1.2f, s / 11.0f);  // stroke
    const ImVec2 c(p.x + s * 0.5f, p.y + s * 0.5f);
    auto P = [&](float x, float y) { return ImVec2(p.x + x * s, p.y + y * s); };

    switch (icon) {
        case Icon::Folder: {
            dl->AddRectFilled(P(0.08f, 0.2f), P(0.46f, 0.36f), col, s * 0.08f, ImDrawFlags_RoundCornersTop);
            dl->AddRectFilled(P(0.08f, 0.3f), P(0.92f, 0.82f), col, s * 0.1f);
            dl->AddRectFilled(P(0.08f, 0.38f), P(0.92f, 0.42f), with_alpha(IM_COL32_WHITE, 0.18f));
            break;
        }
        case Icon::File: {
            ImVec2 pts[] = {P(0.22f, 0.08f), P(0.6f, 0.08f), P(0.8f, 0.28f), P(0.8f, 0.92f), P(0.22f, 0.92f)};
            dl->AddConvexPolyFilled(pts, 5, col);
            dl->AddTriangleFilled(P(0.6f, 0.08f), P(0.8f, 0.28f), P(0.6f, 0.28f), with_alpha(IM_COL32_WHITE, 0.35f));
            break;
        }
        case Icon::Up:
            dl->AddLine(P(0.5f, 0.85f), P(0.5f, 0.25f), col, t);
            arrow_head(dl, P(0.5f, 0.15f), -kPi / 2, s * 0.32f, col);
            break;
        case Icon::Back:
            dl->AddLine(P(0.85f, 0.5f), P(0.25f, 0.5f), col, t);
            arrow_head(dl, P(0.15f, 0.5f), kPi, s * 0.32f, col);
            break;
        case Icon::Refresh: {
            float r = s * 0.32f;
            dl->PathArcTo(c, r, -kPi * 0.35f, kPi * 1.35f, 24);
            dl->PathStroke(col, 0, t);
            float a = -kPi * 0.35f;
            ImVec2 tip(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
            arrow_head(dl, ImVec2(tip.x + s * 0.06f, tip.y + s * 0.08f), a + kPi * 0.62f, s * 0.26f, col);
            break;
        }
        case Icon::Home: {
            ImVec2 roof[] = {P(0.12f, 0.5f), P(0.5f, 0.14f), P(0.88f, 0.5f)};
            dl->AddPolyline(roof, 3, col, 0, t);
            dl->AddRect(P(0.24f, 0.44f), P(0.76f, 0.86f), col, s * 0.04f, 0, t);
            dl->AddRectFilled(P(0.43f, 0.6f), P(0.57f, 0.86f), col);
            break;
        }
        case Icon::Gear: {
            float r_out = s * 0.42f, r_in = s * 0.3f;
            const int teeth = 8;
            for (int i = 0; i < teeth; ++i) {
                float a = i * 2 * kPi / teeth;
                float w = 0.22f;
                ImVec2 q[] = {
                    ImVec2(c.x + std::cos(a - w) * r_in, c.y + std::sin(a - w) * r_in),
                    ImVec2(c.x + std::cos(a - w * 0.6f) * r_out, c.y + std::sin(a - w * 0.6f) * r_out),
                    ImVec2(c.x + std::cos(a + w * 0.6f) * r_out, c.y + std::sin(a + w * 0.6f) * r_out),
                    ImVec2(c.x + std::cos(a + w) * r_in, c.y + std::sin(a + w) * r_in),
                };
                dl->AddConvexPolyFilled(q, 4, col);
            }
            dl->AddCircle(c, s * 0.24f, col, 24, t * 1.6f);
            break;
        }
        case Icon::Search:
            dl->AddCircle(P(0.43f, 0.43f), s * 0.26f, col, 24, t);
            dl->AddLine(P(0.62f, 0.62f), P(0.86f, 0.86f), col, t * 1.4f);
            break;
        case Icon::Close:
            dl->AddLine(P(0.22f, 0.22f), P(0.78f, 0.78f), col, t);
            dl->AddLine(P(0.78f, 0.22f), P(0.22f, 0.78f), col, t);
            break;
        case Icon::Drive: {
            dl->AddRect(P(0.08f, 0.3f), P(0.92f, 0.72f), col, s * 0.1f, 0, t);
            dl->AddLine(P(0.08f, 0.56f), P(0.92f, 0.56f), col, t * 0.8f);
            dl->AddCircleFilled(P(0.76f, 0.64f), s * 0.045f, col);
            break;
        }
        case Icon::Copy:
            dl->AddRect(P(0.3f, 0.3f), P(0.86f, 0.86f), col, s * 0.08f, 0, t);
            dl->AddRect(P(0.14f, 0.14f), P(0.66f, 0.66f), with_alpha(col, 0.7f), s * 0.08f, 0, t);
            break;
        case Icon::Reveal: {
            ImVec2 box[] = {P(0.5f, 0.18f), P(0.18f, 0.18f), P(0.18f, 0.82f), P(0.82f, 0.82f), P(0.82f, 0.5f)};
            dl->AddPolyline(box, 5, col, 0, t);
            dl->AddLine(P(0.46f, 0.54f), P(0.8f, 0.2f), col, t);
            arrow_head(dl, P(0.86f, 0.14f), -kPi / 4, s * 0.28f, col);
            break;
        }
        case Icon::Info:
            dl->AddCircle(c, s * 0.4f, col, 32, t);
            dl->AddCircleFilled(P(0.5f, 0.3f), t * 0.9f, col);
            dl->AddLine(P(0.5f, 0.44f), P(0.5f, 0.74f), col, t * 1.2f);
            break;
        case Icon::Warning: {
            ImVec2 tri[] = {P(0.5f, 0.1f), P(0.92f, 0.86f), P(0.08f, 0.86f)};
            dl->AddPolyline(tri, 3, col, ImDrawFlags_Closed, t);
            dl->AddLine(P(0.5f, 0.36f), P(0.5f, 0.6f), col, t * 1.2f);
            dl->AddCircleFilled(P(0.5f, 0.73f), t * 0.85f, col);
            break;
        }
        case Icon::Chevron: {
            ImVec2 v[] = {P(0.38f, 0.22f), P(0.64f, 0.5f), P(0.38f, 0.78f)};
            dl->AddPolyline(v, 3, col, 0, t);
            break;
        }
        case Icon::Play: {
            dl->AddTriangleFilled(P(0.3f, 0.18f), P(0.84f, 0.5f), P(0.3f, 0.82f), col);
            break;
        }
        case Icon::Clock:
            dl->AddCircle(c, s * 0.4f, col, 32, t);
            dl->AddLine(c, P(0.5f, 0.24f), col, t);
            dl->AddLine(c, P(0.7f, 0.6f), col, t);
            break;
        case Icon::Layers: {
            for (int i = 0; i < 3; ++i) {
                float y = 0.3f + i * 0.18f;
                ImVec2 d[] = {P(0.5f, y - 0.16f), P(0.9f, y), P(0.5f, y + 0.16f), P(0.1f, y)};
                if (i == 0)
                    dl->AddConvexPolyFilled(d, 4, col);
                else
                    dl->AddPolyline(d + 1, 3, with_alpha(col, 1.0f - i * 0.25f), 0, t);
            }
            break;
        }
        case Icon::Grid: {
            float g = 0.06f;
            dl->AddRectFilled(P(0.1f, 0.1f), P(0.6f - g, 0.9f), col, s * 0.05f);
            dl->AddRectFilled(P(0.6f + g * 0.2f, 0.1f), P(0.9f, 0.5f - g * 0.5f), col, s * 0.05f);
            dl->AddRectFilled(P(0.6f + g * 0.2f, 0.5f + g * 0.5f), P(0.9f, 0.9f), with_alpha(col, 0.6f), s * 0.05f);
            break;
        }
        case Icon::Star: {
            ImVec2 pts[10];
            for (int i = 0; i < 10; ++i) {
                float a = -kPi / 2 + i * kPi / 5;
                float r = (i % 2 == 0) ? s * 0.45f : s * 0.2f;
                pts[i] = ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
            }
            dl->AddConcavePolyFilled(pts, 10, col);
            break;
        }
    }
}

void tooltip(const char* text) {
    if (text && *text && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_NoSharedDelay)) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 6));
        ImGui::SetTooltip("%s", text);
        ImGui::PopStyleVar();
    }
}

bool icon_button(const char* id, Icon icon, const char* tip, bool active) {
    const Theme& t = theme();
    float h = ImGui::GetFrameHeight();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(id, ImVec2(h, h));
    bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImU32 bg = active ? with_alpha(t.accent, 0.22f)
                      : held ? with_alpha(t.accent, 0.28f) : hovered ? with_alpha(t.accent, 0.14f) : 0;
    if (bg) dl->AddRectFilled(pos, ImVec2(pos.x + h, pos.y + h), bg, ImGui::GetStyle().FrameRounding);
    float is = h * 0.56f;
    ImU32 col = (active || hovered) ? t.text : t.text_dim;
    draw_icon(dl, icon, ImVec2(pos.x + (h - is) * 0.5f, pos.y + (h - is) * 0.5f), is, col);
    tooltip(tip);
    return pressed;
}

void gradient_fill(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 left, ImU32 right, float rounding) {
    int start = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, IM_COL32_WHITE, rounding);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, start, dl->VtxBuffer.Size, a, ImVec2(b.x, a.y), left, right);
}

bool button(const char* label, ButtonKind kind, Icon icon, bool with_icon, ImVec2 size) {
    const Theme& t = theme();
    const ImGuiStyle& st = ImGui::GetStyle();
    const char* label_end = ImGui::FindRenderedTextEnd(label);
    ImVec2 ts = ImGui::CalcTextSize(label, label_end);
    float icon_s = ImGui::GetFontSize() * 1.05f;
    float content_w = ts.x + (with_icon ? icon_s + st.ItemInnerSpacing.x : 0);
    if (size.x <= 0) size.x = content_w + st.FramePadding.x * 2.6f;
    if (size.y <= 0) size.y = ImGui::GetFrameHeight();

    ImVec2 pos = ImGui::GetCursorScreenPos();
    bool pressed = ImGui::InvisibleButton(label, size);
    bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 end(pos.x + size.x, pos.y + size.y);
    float r = st.FrameRounding;

    ImU32 fg = t.text;
    switch (kind) {
        case ButtonKind::Primary: {
            ImU32 a = t.accent, b = t.dark ? mix(t.accent, t.accent2, 0.55f) : mix(t.accent, t.accent2, 0.35f);
            if (hovered) {
                a = lighten(a, 0.08f);
                b = lighten(b, 0.08f);
            }
            if (held) {
                a = darken(a, 0.1f);
                b = darken(b, 0.1f);
            }
            if (hovered && t.dark) dl->AddRect(ImVec2(pos.x - 2, pos.y - 2), ImVec2(end.x + 2, end.y + 2), with_alpha(t.accent, 0.35f), r + 2, 0, 2.0f);
            gradient_fill(dl, pos, end, a, b, r);
            fg = t.on_accent;
            break;
        }
        case ButtonKind::Secondary: {
            ImU32 bg = held ? mix(t.panel_alt, t.accent, 0.3f) : hovered ? mix(t.panel_alt, t.accent, 0.16f) : t.panel_alt;
            dl->AddRectFilled(pos, end, bg, r);
            dl->AddRect(pos, end, hovered ? with_alpha(t.accent, 0.6f) : t.border, r);
            break;
        }
        case ButtonKind::Ghost: {
            if (hovered || held) dl->AddRectFilled(pos, end, with_alpha(t.accent, held ? 0.25f : 0.13f), r);
            fg = hovered ? t.text : t.text_dim;
            break;
        }
    }
    float x = pos.x + (size.x - content_w) * 0.5f;
    float y = pos.y + (size.y - ts.y) * 0.5f;
    if (with_icon) {
        draw_icon(dl, icon, ImVec2(x, pos.y + (size.y - icon_s) * 0.5f), icon_s, fg);
        x += icon_s + st.ItemInnerSpacing.x;
    }
    dl->AddText(ImVec2(x, y), fg, label, label_end);
    return pressed;
}

bool segmented(const char* id, int* value, const char* const* labels, int count) {
    const Theme& t = theme();
    const ImGuiStyle& st = ImGui::GetStyle();
    ImGui::PushID(id);
    float h = ImGui::GetFrameHeight();
    float pad = st.FramePadding.x;
    float total = 0;
    std::vector<float> widths(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        widths[static_cast<std::size_t>(i)] = ImGui::CalcTextSize(labels[i]).x + pad * 2;
        total += widths[static_cast<std::size_t>(i)];
    }
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos, ImVec2(pos.x + total + 4, pos.y + h), t.panel_alt, st.FrameRounding + 2);
    dl->AddRect(pos, ImVec2(pos.x + total + 4, pos.y + h), t.border, st.FrameRounding + 2);
    bool changed = false;
    float x = pos.x + 2;
    for (int i = 0; i < count; ++i) {
        float w = widths[static_cast<std::size_t>(i)];
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("seg", ImVec2(w, h))) {
            if (*value != i) changed = true;
            *value = i;
        }
        bool hovered = ImGui::IsItemHovered();
        ImGui::PopID();
        ImVec2 a(x, pos.y + 2), b(x + w, pos.y + h - 2);
        bool sel = *value == i;
        if (sel)
            gradient_fill(dl, a, b, t.accent, mix(t.accent, t.accent2, t.dark ? 0.45f : 0.3f), st.FrameRounding);
        else if (hovered)
            dl->AddRectFilled(a, b, with_alpha(t.accent, 0.12f), st.FrameRounding);
        ImVec2 ts = ImGui::CalcTextSize(labels[i]);
        dl->AddText(ImVec2(x + (w - ts.x) * 0.5f, pos.y + (h - ts.y) * 0.5f),
                    sel ? t.on_accent : (hovered ? t.text : t.text_dim), labels[i]);
        x += w;
    }
    ImGui::SetCursorScreenPos(pos);
    ImGui::Dummy(ImVec2(total + 4, h));
    ImGui::PopID();
    return changed;
}

void size_bar(ImVec2 size, float fraction, ImU32 color) {
    const Theme& t = theme();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float r = std::min(size.y * 0.5f, theme().rounding);
    dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), with_alpha(t.text, t.dark ? 0.07f : 0.08f), r);
    float w = std::max(fraction > 0 ? 2.0f : 0.0f, size.x * std::min(1.0f, fraction));
    if (w > 0) gradient_fill(dl, pos, ImVec2(pos.x + w, pos.y + size.y), color, lighten(color, 0.25f), r);
    ImGui::Dummy(size);
}

ImVec2 text_size(ImFont* font, float size, const char* text, const char* end) {
    return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text, end);
}

std::string ellipsize(ImFont* font, float size, const std::string& text, float max_width) {
    if (max_width <= 0) return {};
    if (text_size(font, size, text.c_str()).x <= max_width) return text;
    static const char* kEll = "\xE2\x80\xA6";  // …
    float ell = text_size(font, size, kEll).x;
    const char* rem = nullptr;
    font->CalcTextSizeA(size, std::max(0.0f, max_width - ell), 0.0f, text.c_str(), text.c_str() + text.size(), &rem);
    return std::string(text.c_str(), rem) + kEll;
}

std::string ellipsize_middle(ImFont* font, float size, const std::string& text, float max_width) {
    if (text_size(font, size, text.c_str()).x <= max_width) return text;
    static const char* kEll = "\xE2\x80\xA6";
    // Keep as much of the tail as fits in ~60% of the width, then fill the head.
    std::size_t n = text.size();
    std::size_t tail_start = n;
    float budget_tail = max_width * 0.6f;
    while (tail_start > 0) {
        std::size_t prev = tail_start - 1;
        while (prev > 0 && (static_cast<unsigned char>(text[prev]) & 0xC0) == 0x80) --prev;
        if (text_size(font, size, text.c_str() + prev, text.c_str() + n).x > budget_tail) break;
        tail_start = prev;
    }
    std::string tail = text.substr(tail_start);
    float rest = max_width - text_size(font, size, tail.c_str()).x - text_size(font, size, kEll).x;
    const char* rem = nullptr;
    font->CalcTextSizeA(size, std::max(0.0f, rest), 0.0f, text.c_str(), text.c_str() + tail_start, &rem);
    return std::string(text.c_str(), rem) + kEll + tail;
}

void gradient_text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text, ImU32 left, ImU32 right) {
    int start = dl->VtxBuffer.Size;
    dl->AddText(font, size, pos, IM_COL32_WHITE, text);
    float w = text_size(font, size, text).x;
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, start, dl->VtxBuffer.Size, pos, ImVec2(pos.x + w, pos.y), left, right);
}

float spaced_text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* text, float spacing, ImU32 col,
                  bool measure_only) {
    float x = pos.x;
    const char* s = text;
    const char* end = text + std::strlen(text);
    while (s < end) {
        unsigned int cp = 0;
        int len = ImTextCharFromUtf8(&cp, s, end);
        if (len <= 0) break;
        float w = text_size(font, size, s, s + len).x;
        if (!measure_only) dl->AddText(font, size, ImVec2(x, pos.y), col, s, s + len);
        x += w + spacing;
        s += len;
    }
    return x - pos.x - spacing;
}

void section_label(const char* text) {
    const Theme& t = theme();
    std::string up = to_upper(text);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = spaced_text(ImGui::GetWindowDrawList(), font_bold(), 11.5f, p, up.c_str(), 1.2f, t.text_faint);
    ImGui::Dummy(ImVec2(w, 15));
}

std::string to_upper(const std::string& s) {
    std::string out;
    const char* p = s.c_str();
    const char* end = p + s.size();
    while (p < end) {
        unsigned int c = 0;
        int len = ImTextCharFromUtf8(&c, p, end);
        if (len <= 0) break;
        if (c >= 'a' && c <= 'z') c -= 32;
        else if (c >= 0x430 && c <= 0x44F) c -= 32;   // а..я
        else if (c >= 0x450 && c <= 0x45F) c -= 80;   // ѐ..џ (incl. ё)
        char buf[5];
        int n = ImTextCharToUtf8(buf, c);
        out.append(buf, static_cast<std::size_t>(n));
        p += len;
    }
    return out;
}

void logo_mark(ImDrawList* dl, ImVec2 c, float radius, float rotation) {
    const Theme& t = theme();
    const float th = radius * 0.2f;
    // Outer ring: four "partitions" like a disk usage chart.
    const float parts[] = {0.44f, 0.26f, 0.18f, 0.12f};
    const ImU32 cols[] = {t.accent, t.accent2, t.palette[2], t.palette[3]};
    const float gap = 0.06f;
    float a = -kPi / 2 + rotation;
    for (int i = 0; i < 4; ++i) {
        float span = parts[i] * 2 * kPi;
        dl->PathArcTo(c, radius - th * 0.5f, a + gap, a + span - gap, 40);
        dl->PathStroke(cols[i], 0, th);
        a += span;
    }
    // Inner ring
    const float r2 = radius * 0.56f, th2 = radius * 0.14f;
    a = -kPi / 2 - rotation * 1.6f;
    dl->PathArcTo(c, r2, a + gap, a + kPi * 1.25f - gap, 32);
    dl->PathStroke(with_alpha(t.text, 0.85f), 0, th2);
    dl->PathArcTo(c, r2, a + kPi * 1.25f + gap, a + 2 * kPi - gap, 32);
    dl->PathStroke(with_alpha(t.text, 0.3f), 0, th2);
    // Core
    dl->AddCircleFilled(c, radius * 0.16f, t.accent2, 24);
    dl->AddCircleFilled(c, radius * 0.07f, t.bg_top, 16);
}

ImVec2 brand_credit(ImDrawList* dl, ImVec2 pos, float size, bool draw) {
    const Theme& t = theme();
    ImFont* light = font_body();
    ImFont* bold = font_bold();
    const char* a = "a";
    const char* name = "STYKHAREV PRODUCTION";
    float spacing = size * 0.22f;
    float aw = text_size(light, size, a).x;
    float gap = size * 0.45f;
    float nw = spaced_text(dl, bold, size, pos, name, spacing, 0, true);
    ImVec2 total(aw + gap + nw, size);
    if (!draw) return total;
    dl->AddText(light, size, pos, t.text_dim, a);
    // Draw letters in white, then tint them with the accent gradient.
    int start = dl->VtxBuffer.Size;
    ImVec2 np(pos.x + aw + gap, pos.y);
    spaced_text(dl, bold, size, np, name, spacing, IM_COL32_WHITE);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, start, dl->VtxBuffer.Size, np, ImVec2(np.x + nw, np.y),
                                                  t.accent, t.accent2);
    return total;
}

}  // namespace dux::gui
