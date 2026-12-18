#include "treemap_view.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "filetypes.hpp"
#include "fonts.hpp"
#include "i18n.hpp"
#include "platform.hpp"
#include "theme.hpp"
#include "treemap.hpp"
#include "util.hpp"
#include "widgets.hpp"

namespace dux::gui {

namespace {

constexpr float kMinNest = 26.0f;   // smallest block that still shows its children
constexpr float kHeaderH = 18.0f;   // folder title strip

ImU32 fade(ImU32 c, float a) {
    float base = static_cast<float>((c >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
    return with_alpha(c, base * a);
}

std::string format_count(const char* fmt, std::uint64_t n) {
    char buf[128];
    std::snprintf(buf, sizeof buf, fmt, with_commas(n).c_str());
    return buf;
}

}  // namespace

ImU32 TreemapView::folder_color(std::size_t index) {
    const auto& p = theme().palette;
    return p[index % p.size()];
}

ImU32 TreemapView::type_color(const Node& file) {
    return theme().category[static_cast<int>(category_of(extension_of(file.name)))];
}

TreemapView::Events TreemapView::draw(const Node& dir, ImVec2 size, const Node* selected, int max_depth,
                                      ColorMode mode, float appear) {
    Events ev;
    const Theme& t = theme();
    dl_ = ImGui::GetWindowDrawList();
    alpha_ = 1.0f - (1.0f - appear) * (1.0f - appear);  // ease-out
    hits_.clear();

    ImVec2 pos = ImGui::GetCursorScreenPos();
    size.x = std::max(size.x, 50.0f);
    size.y = std::max(size.y, 50.0f);
    ImGui::InvisibleButton("##treemap", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    const bool item_hovered = ImGui::IsItemHovered();
    ImVec2 end(pos.x + size.x, pos.y + size.y);

    dl_->AddRectFilled(pos, end, with_alpha(darken(t.panel, t.dark ? 0.35f : 0.03f), 0.9f), t.rounding);
    dl_->PushClipRect(pos, end, true);

    bool any = dir.hidden_size > 0;
    for (const auto& c : dir.children) any = any || c->size > 0;
    if (!any) {
        const char* msg = tr(S::EmptyFolder);
        ImVec2 ts = text_size(font_body(), kFontLarge, msg);
        dl_->AddText(font_body(), kFontLarge, ImVec2(pos.x + (size.x - ts.x) * 0.5f, pos.y + (size.y - ts.y) * 0.5f),
                     t.text_dim, msg);
    } else {
        layout(dir, ImVec2(pos.x + 3, pos.y + 3), ImVec2(end.x - 3, end.y - 3), 0, max_depth, t.accent, mode);
    }

    const Hit* hover = nullptr;
    if (item_hovered) {
        ImVec2 m = ImGui::GetMousePos();
        for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
            if (m.x >= it->min.x && m.x < it->max.x && m.y >= it->min.y && m.y < it->max.y) {
                hover = &*it;
                break;
            }
    }
    if (selected) {
        for (const Hit& h : hits_)
            if (h.node == selected && h.hidden_size == 0) {
                dl_->AddRect(ImVec2(h.min.x - 1, h.min.y - 1), ImVec2(h.max.x + 1, h.max.y + 1), with_alpha(t.accent2, 0.35f), 0, 0, 5.0f);
                dl_->AddRect(h.min, h.max, t.accent2, 0, 0, 2.5f);
                break;
            }
    }
    if (hover) {
        ImU32 hc = t.dark ? IM_COL32(255, 255, 255, 230) : IM_COL32(20, 20, 40, 220);
        dl_->AddRect(hover->min, hover->max, hc, 0, 0, 1.5f);
    }
    dl_->PopClipRect();
    dl_->AddRect(pos, end, t.border, t.rounding);

    if (hover) {
        ev.hovered = hover->node;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ev.clicked = hover->node;
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) ev.activated = hover->node;
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) ev.context = hover->node;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
        ImGui::BeginTooltip();
        const Node* n = hover->node;
        if (n && n->synthetic && !hover->hidden_size) {
            ImGui::PushFont(font_bold(), kFontBody);
            ImGui::TextUnformatted(n->name.c_str());
            ImGui::PopFont();
            ImGui::PushFont(font_bold(), kFontLarge);
            ImGui::TextColored(to_vec4(t.warn), "%s", human_size(n->size).c_str());
            ImGui::PopFont();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24);
            ImGui::TextColored(to_vec4(t.text_dim), "%s", tr(S::HiddenSpaceTip));
            if (has_privacy_settings()) ImGui::TextColored(to_vec4(t.accent2), "%s", tr(S::FullDiskAccessHint));
            ImGui::PopTextWrapPos();
        } else if (hover->hidden_size) {
            ImGui::PushFont(font_bold(), kFontBody);
            ImGui::TextUnformatted(format_count(tr(S::SmallerFiles), hover->hidden_count).c_str());
            ImGui::PopFont();
            ImGui::TextColored(to_vec4(t.text_dim), "%s", human_size(hover->hidden_size).c_str());
        } else if (n) {
            ImGui::PushFont(font_bold(), kFontBody);
            ImGui::TextUnformatted(n->name.c_str());
            ImGui::PopFont();
            std::string path = ellipsize_middle(font_body(), kFontSmall, full_path(n), 460.0f);
            ImGui::PushFont(nullptr, kFontSmall);
            ImGui::TextColored(to_vec4(t.text_dim), "%s", path.c_str());
            ImGui::PopFont();
            ImGui::Spacing();
            double pct = dir.size ? 100.0 * static_cast<double>(n->size) / static_cast<double>(dir.size) : 0.0;
            ImGui::PushFont(font_bold(), kFontLarge);
            ImGui::TextColored(to_vec4(t.accent2), "%s", human_size(n->size).c_str());
            ImGui::PopFont();
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(to_vec4(t.text_dim), "%.1f%%", pct);
            if (n->is_dir) {
                ImGui::TextColored(to_vec4(t.text_dim), "%s %s", with_commas(n->file_count).c_str(),
                                   tr(S::StatusFiles));
            }
        }
        ImGui::EndTooltip();
        ImGui::PopStyleVar();
    } else if (item_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        ev.clicked_empty = true;
    }
    return ev;
}

void TreemapView::draw_block(ImVec2 a, ImVec2 b, ImU32 c, bool frame) {
    const Theme& t = theme();
    if (t.mono) {  // CRT wireframe look
        dl_->AddRectFilled(a, b, fade(darken(c, frame ? 0.88f : 0.72f), alpha_));
        dl_->AddRect(a, b, fade(with_alpha(c, frame ? 0.45f : 0.85f), alpha_));
        return;
    }
    if (frame) {
        dl_->AddRectFilled(a, b, fade(darken(c, t.dark ? 0.5f : 0.12f), alpha_));
        return;
    }
    ImU32 tl = lighten(c, t.dark ? 0.2f : 0.28f);
    ImU32 br = darken(c, t.dark ? 0.32f : 0.12f);
    dl_->AddRectFilledMultiColor(a, b, fade(tl, alpha_), fade(c, alpha_), fade(br, alpha_), fade(c, alpha_));
}

void TreemapView::draw_label(ImVec2 a, ImVec2 b, const char* name, std::uint64_t size, ImU32 bg, bool header) {
    const Theme& t = theme();
    float w = b.x - a.x, h = b.y - a.y;
    ImU32 col;
    if (t.mono)
        col = bg;  // text in the block's own phosphor color
    else
        col = (!header && luminance(bg) > 0.6f) || (header && !t.dark) ? IM_COL32(18, 18, 32, 235) : IM_COL32(255, 255, 255, 240);
    col = fade(col, alpha_);
    ImFont* bold = font_bold();
    ImFont* body = font_body();
    const float fs = 12.5f;
    if (header) {
        if (w < 40) return;
        std::string sz = human_size(size);
        float szw = text_size(body, fs, sz.c_str()).x;
        std::string label = ellipsize(bold, fs, name, w - 12 - (w > szw + 70 ? szw + 8 : 0));
        dl_->AddText(bold, fs, ImVec2(a.x + 5, a.y + 2), col, label.c_str());
        if (w > szw + 70) dl_->AddText(body, fs, ImVec2(b.x - szw - 5, a.y + 2), fade(col, 0.7f), sz.c_str());
        return;
    }
    if (w < 36 || h < 17) return;
    std::string label = ellipsize(bold, fs, name, w - 10);
    dl_->AddText(bold, fs, ImVec2(a.x + 5, a.y + 3), col, label.c_str());
    if (h > 32) {
        std::string sz = human_size(size);
        dl_->AddText(body, fs, ImVec2(a.x + 5, a.y + 17), fade(col, 0.75f), sz.c_str());
    }
}

void TreemapView::draw_synthetic(ImVec2 a, ImVec2 b, const Node& n) {
    const Theme& t = theme();
    dl_->AddRectFilled(a, b, fade(mix(t.hidden, t.warn, t.dark ? 0.18f : 0.25f), alpha_));
    dl_->PushClipRect(a, b, true);
    ImU32 hatch = fade(with_alpha(t.warn, 0.22f), alpha_);
    float h = b.y - a.y;
    for (float x = a.x - h; x < b.x; x += 9.0f) dl_->AddLine(ImVec2(x, b.y), ImVec2(x + h, a.y), hatch, 1.5f);
    dl_->PopClipRect();
    dl_->AddRect(a, b, fade(with_alpha(t.warn, 0.6f), alpha_));
    float w = b.x - a.x;
    if (w > 60 && h > 22) {
        draw_icon(dl_, Icon::Warning, ImVec2(a.x + 6, a.y + 5), 13.0f, fade(t.warn, alpha_));
        std::string label = ellipsize(font_bold(), 12.5f, n.name, w - 32);
        dl_->AddText(font_bold(), 12.5f, ImVec2(a.x + 24, a.y + 4), fade(t.text, alpha_), label.c_str());
        if (h > 38) dl_->AddText(font_body(), 12.5f, ImVec2(a.x + 24, a.y + 19), fade(t.text_dim, alpha_), human_size(n.size).c_str());
    }
}

void TreemapView::draw_hidden(ImVec2 a, ImVec2 b, std::uint64_t count) {
    const Theme& t = theme();
    dl_->AddRectFilled(a, b, fade(t.hidden, alpha_));
    dl_->PushClipRect(a, b, true);
    ImU32 hatch = fade(with_alpha(t.text, 0.08f), alpha_);
    float h = b.y - a.y;
    for (float x = a.x - h; x < b.x; x += 7.0f) dl_->AddLine(ImVec2(x, b.y), ImVec2(x + h, a.y), hatch);
    dl_->PopClipRect();
    if (b.x - a.x > 60 && h > 18) {
        std::string s = "+" + with_commas(count);
        dl_->AddText(font_body(), 12.0f, ImVec2(a.x + 5, a.y + 3), fade(t.text_dim, alpha_), s.c_str());
    }
}

void TreemapView::layout(const Node& dir, ImVec2 min, ImVec2 max, int depth, int max_depth, ImU32 family,
                         ColorMode mode) {
    const Theme& t = theme();
    if (max.x - min.x < 2 || max.y - min.y < 2) return;

    std::vector<double> values;
    std::vector<const Node*> nodes;
    values.reserve(dir.children.size() + 1);
    for (const auto& c : dir.children) {
        if (c->size == 0) continue;
        values.push_back(static_cast<double>(c->size));
        nodes.push_back(c.get());
    }
    if (dir.hidden_size) {
        values.push_back(static_cast<double>(dir.hidden_size));
        nodes.push_back(nullptr);
    }
    auto rects = squarify(values, Rect{min.x, min.y, max.x - min.x, max.y - min.y});

    const ImU32 neutral = t.mono ? t.text_faint : mix(t.panel_alt, t.text, t.dark ? 0.18f : 0.22f);

    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const Rect& r = rects[i];
        if (r.w < 1.5f || r.h < 1.5f) continue;
        ImVec2 a(r.x + 0.5f, r.y + 0.5f), b(r.x + r.w - 0.5f, r.y + r.h - 0.5f);

        if (!nodes[i]) {
            draw_hidden(a, b, dir.hidden_count);
            hits_.push_back({&dir, a, b, depth, dir.hidden_size, dir.hidden_count});
            continue;
        }
        const Node& n = *nodes[i];

        if (n.synthetic) {
            draw_synthetic(a, b, n);
            hits_.push_back({&n, a, b, depth, 0, 0});
            continue;
        }

        ImU32 color;
        if (mode == ColorMode::Folders) {
            if (depth == 0) {
                color = folder_color(i);
            } else {
                float k = 0.06f * static_cast<float>(i % 4);
                color = (depth % 2) ? lighten(family, 0.06f + k) : darken(family, 0.04f + k);
            }
        } else {
            color = n.is_dir ? neutral : type_color(n);
        }

        const float w = b.x - a.x, h = b.y - a.y;
        const bool nest = n.is_dir && depth + 1 < max_depth && w >= kMinNest && h >= kMinNest &&
                          (!n.children.empty() || n.hidden_size > 0);
        if (nest) {
            const bool header = w > 60 && h > 44;
            draw_block(a, b, color, true);
            hits_.push_back({&n, a, b, depth, 0, 0});
            if (header) draw_label(a, ImVec2(b.x, a.y + kHeaderH), n.name.c_str(), n.size, color, true);
            ImVec2 ia(a.x + pad_, a.y + (header ? kHeaderH : pad_)), ib(b.x - pad_, b.y - pad_);
            layout(n, ia, ib, depth + 1, max_depth, color, mode);
        } else {
            draw_block(a, b, color, false);
            hits_.push_back({&n, a, b, depth, 0, 0});
            float reserve = 0;
            if (n.is_dir && w > 52 && h > 17 && !t.mono) {
                // a small folder glyph distinguishes collapsed folders from files
                draw_icon(dl_, Icon::Folder, ImVec2(b.x - 15, a.y + 4), 11.0f, fade(IM_COL32(255, 255, 255, 110), alpha_));
                reserve = 16;
            }
            draw_label(a, ImVec2(b.x - reserve, b.y), n.name.c_str(), n.size, color, false);
        }
    }
}

}  // namespace dux::gui
