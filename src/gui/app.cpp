#include "app.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "filetypes.hpp"
#include "fonts.hpp"
#include "i18n.hpp"
#include "imgui_internal.h"
#include "theme.hpp"
#include "util.hpp"
#include "widgets.hpp"

namespace fs = std::filesystem;

namespace dux::gui {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kTopBarH = 56.0f;
constexpr float kStatusH = 30.0f;
constexpr float kGap = 10.0f;
constexpr std::size_t kKeepFilesPerDir = 200;
constexpr std::size_t kLargestCount = 300;

std::string fmt(const char* f, const std::string& a) {
    char buf[512];
    std::snprintf(buf, sizeof buf, f, a.c_str());
    return buf;
}

std::string fmt2(const char* f, const std::string& a, const std::string& b) {
    char buf[512];
    std::snprintf(buf, sizeof buf, f, a.c_str(), b.c_str());
    return buf;
}

S category_label(Category c) {
    switch (c) {
        case Category::Image: return S::CatImage;
        case Category::Video: return S::CatVideo;
        case Category::Audio: return S::CatAudio;
        case Category::Archive: return S::CatArchive;
        case Category::Document: return S::CatDocument;
        case Category::Code: return S::CatCode;
        case Category::Binary: return S::CatBinary;
        default: return S::CatOther;
    }
}

float pct(std::uint64_t part, std::uint64_t whole) {
    return whole ? static_cast<float>(static_cast<double>(part) / static_cast<double>(whole)) : 0.0f;
}

}  // namespace

// ============================================================================ lifecycle

App::App(GLFWwindow* window, float dpi_scale) : window_(window), dpi_(dpi_scale) {
    settings_.load();
    set_theme(theme_from_key(settings_.theme));
    apply_lang();
    apply_theme();
    places_ = user_places();
    volumes_ = volumes();
    for (const auto& v : volumes_) volume_space_.push_back(disk_space(v.path));
    std::snprintf(path_buf_, sizeof path_buf_, "%s", settings_.recent.empty() ? home_dir().c_str()
                                                                              : settings_.recent.front().c_str());
}

App::~App() {
    cancel_ = true;
    if (worker_.joinable()) worker_.join();
    settings_.save();
}

void App::apply_theme() {
    apply_style(dpi_);
    ImGui::GetIO().FontDefault = font_body();
}

void App::apply_lang() {
    if (settings_.lang == "ru")
        set_lang(Lang::Ru);
    else if (settings_.lang == "en")
        set_lang(Lang::En);
    else
        set_lang(system_language());
}

void App::set_dpi_scale(float scale) {
    if (std::fabs(scale - dpi_) < 0.01f) return;
    dpi_ = scale;
    apply_theme();
}

bool App::animating() const {
    double now = ImGui::GetTime();
    return screen_ == Screen::Scanning || now - nav_time_ < 0.4 || !toasts_.empty() || about_open_;
}

void App::toast(const std::string& text, bool error) { toasts_.push_back({text, ImGui::GetTime(), error}); }

void App::update_title() {
    std::string title = "dux";
    if (screen_ == Screen::Results && current_) title = current_->name + "  \xE2\x80\x94  dux";
    glfwSetWindowTitle(window_, title.c_str());
}

// ============================================================================ scanning

void App::on_drop(const std::string& path) {
    if (screen_ == Screen::Scanning) return;
    start_scan(path);
}

void App::start_scan(const std::string& input) {
    if (screen_ == Screen::Scanning || input.empty()) return;
    std::error_code ec;
    fs::path p = fs::u8path(input);
    if (!fs::exists(p, ec)) {
        toast(fmt(tr(S::ToastNotFound), input), true);
        return;
    }
    if (!fs::is_directory(p, ec)) p = p.parent_path();
    fs::path abs = fs::absolute(p, ec);
    if (!ec) p = abs.lexically_normal();
    std::string path = p.u8string();
    // "/home/user/" -> "/home/user" (but keep "/" and "C:\")
    while (path.size() > 1 && (path.back() == '/' || path.back() == '\\') && path[path.size() - 2] != ':') path.pop_back();

    if (worker_.joinable()) worker_.join();
    scan_path_ = path;
    settings_.add_recent(path);
    settings_.save();
    std::snprintf(path_buf_, sizeof path_buf_, "%s", path.c_str());

    cancel_ = false;
    done_ = false;
    error_.clear();
    progress_ = std::make_unique<ScanProgress>();
    scan_started_ = ImGui::GetTime();
    screen_ = Screen::Scanning;
    update_title();

    const bool apparent = settings_.apparent_size;
    ScanProgress* prog = progress_.get();
    worker_ = std::thread([this, path, apparent, prog] {
        ScanResult r;
        std::string err;
        try {
            ScanOptions o;
            o.apparent_size = apparent;
            o.collect_types = true;
            o.keep_files = kKeepFilesPerDir;
            o.skip_dirs = system_skip_dirs();
            o.cancel = &cancel_;
            o.progress = prog;
            r = scan(fs::u8path(path), o);
        } catch (const std::exception& e) {
            err = e.what();
        }
        {
            std::lock_guard<std::mutex> lk(result_mu_);
            result_ = std::move(r);
            error_ = err;
        }
        done_ = true;
        glfwPostEmptyEvent();
    });
}

void App::poll_scan() {
    if (screen_ != Screen::Scanning || !done_) return;
    if (worker_.joinable()) worker_.join();
    finish_scan();
}

void App::finish_scan() {
    ScanResult r;
    std::string err;
    {
        std::lock_guard<std::mutex> lk(result_mu_);
        r = std::move(result_);
        err = error_;
    }
    if (!err.empty() || !r.root) {
        toast(fmt(tr(S::ToastFailed), err), true);
        screen_ = root_ ? Screen::Results : Screen::Welcome;
        update_title();
        return;
    }
    if (r.cancelled) {
        toast(tr(S::ToastCancelled));
        screen_ = root_ ? Screen::Results : Screen::Welcome;
        update_title();
        return;
    }

    sort_by_size(*r.root);
    root_ = std::move(r.root);
    stats_ = r.stats;
    types_ = std::move(r.types);
    space_ = disk_space(scan_path_);

    // When a whole volume was scanned, the part of its used space that the scan could not see
    // (snapshots, purgeable space, protected folders) becomes its own block, so totals add up.
    hidden_node_ = nullptr;
    if (space_.ok && is_volume_root(scan_path_) && space_.used > root_->size) {
        const std::uint64_t hidden = space_.used - root_->size;
        const std::uint64_t threshold = std::max<std::uint64_t>(256ULL << 20, space_.capacity / 100);
        if (hidden > threshold) {
            auto n = std::make_unique<Node>();
            n->name = tr(S::HiddenSpace);
            n->size = hidden;
            n->synthetic = true;
            n->parent = root_.get();
            hidden_node_ = n.get();
            root_->size += hidden;
            root_->children.push_back(std::move(n));
            std::stable_sort(root_->children.begin(), root_->children.end(),
                             [](const auto& a, const auto& b) { return a->size > b->size; });
        }
    }

    // Largest files across the whole tree. Exact for the top kKeepFilesPerDir per folder.
    largest_.clear();
    std::vector<const Node*> stack{root_.get()};
    while (!stack.empty()) {
        const Node* n = stack.back();
        stack.pop_back();
        for (const auto& c : n->children) {
            if (c->is_dir)
                stack.push_back(c.get());
            else if (!c->synthetic)
                largest_.push_back(c.get());
        }
    }
    std::size_t k = std::min(kLargestCount, largest_.size());
    std::partial_sort(largest_.begin(), largest_.begin() + static_cast<std::ptrdiff_t>(k), largest_.end(),
                      [](const Node* a, const Node* b) { return a->size > b->size; });
    largest_.resize(k);

    // Restore the folder the user was looking at (after a rescan).
    const Node* target = root_.get();
    if (!restore_path_.empty()) {
        fs::path rel = fs::u8path(restore_path_).lexically_relative(fs::u8path(root_->name));
        if (!rel.empty() && rel.native()[0] != '.') {
            for (const auto& part : rel) {
                const Node* next = nullptr;
                for (const auto& c : target->children)
                    if (c->is_dir && c->name == part.u8string()) next = c.get();
                if (!next) break;
                target = next;
            }
        }
        restore_path_.clear();
    }
    selected_ = nullptr;
    list_hover_ = nullptr;
    ctx_node_ = nullptr;  // never point into the previous tree
    screen_ = Screen::Results;
    navigate(target);
}

void App::navigate(const Node* dir) {
    if (!dir || !dir->is_dir) return;
    current_ = dir;
    rows_dirty_ = true;
    nav_time_ = ImGui::GetTime();
    update_title();
}

void App::go_up() {
    if (current_ && current_->parent) {
        const Node* from = current_;
        navigate(current_->parent);
        selected_ = from;
        scroll_to_selected_ = true;
    }
}

std::string App::relative_location(const Node* dir) const {
    std::string out;
    std::vector<const Node*> chain;
    for (const Node* n = dir; n && n != root_.get(); n = n->parent) chain.push_back(n);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        if (!out.empty()) out += "/";
        out += (*it)->name;
    }
    return out.empty() ? "." : out;
}

// ============================================================================ frame

void App::frame() {
    poll_scan();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 origin = vp->Pos, size = vp->Size;
    if (animating()) bg_clock_ += ImGui::GetIO().DeltaTime;
    draw_background(ImGui::GetBackgroundDrawList(), origin, ImVec2(origin.x + size.x, origin.y + size.y), bg_clock_);

    ImGui::SetNextWindowPos(origin);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar();

    switch (screen_) {
        case Screen::Welcome: draw_welcome(origin, size); break;
        case Screen::Scanning: draw_scanning(origin, size); break;
        case Screen::Results: draw_results(origin, size); break;
    }

    std::string picked;
    if (picker_.draw(&picked)) start_scan(picked);
    draw_settings_popup();
    draw_about();
    draw_context_menu();
    ImGui::End();

    draw_toasts();
    handle_shortcuts();
}

void App::handle_shortcuts() {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId)) return;
    const bool ctrl = io.KeyCtrl || io.KeySuper;

    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_O) && screen_ != Screen::Scanning)
        picker_.open(root_ ? root_->name : home_dir());

    switch (screen_) {
        case Screen::Scanning:
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) cancel_ = true;
            break;
        case Screen::Results:
            if (ImGui::IsKeyPressed(ImGuiKey_Backspace) || ImGui::IsKeyPressed(ImGuiKey_MouseX1) ||
                (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_LeftArrow)))
                go_up();
            if (ImGui::IsKeyPressed(ImGuiKey_F5) || (ctrl && ImGui::IsKeyPressed(ImGuiKey_R))) {
                restore_path_ = full_path(current_);
                start_scan(root_->name);
            }
            if (ImGui::IsKeyPressed(ImGuiKey_Escape)) selected_ = nullptr;
            if ((ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) && selected_ &&
                selected_->is_dir)
                navigate(selected_);
            break;
        case Screen::Welcome: break;
    }
}

// ============================================================================ welcome

void App::draw_welcome(ImVec2 origin, ImVec2 size) {
    const Theme& t = theme();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float W = size.x, H = size.y;
    const float cw = std::min(800.0f, W - 80.0f);
    const float x0 = origin.x + (W - cw) * 0.5f;

    float fh = ImGui::GetFrameHeight();
    ImGui::SetCursorScreenPos(ImVec2(origin.x + W - fh * 2 - 26, origin.y + 18));
    if (icon_button("about", Icon::Info, tr(S::About))) about_request_ = true;
    ImGui::SameLine(0, 6);
    if (icon_button("settings", Icon::Gear, tr(S::TipSettings))) {
        settings_request_ = true;
        settings_anchor_ = ImVec2(ImGui::GetItemRectMax().x, ImGui::GetItemRectMax().y + 6);
    }

    // Center logo + card vertically using the card height measured last frame.
    const float block_h = 76.0f + 22.0f + 44.0f + welcome_card_h_ + 40.0f;
    float y = origin.y + std::max(40.0f, (H - block_h) * 0.45f);
    const float mark_r = 38.0f;
    const float word_size = 68.0f;
    ImVec2 word_sz = text_size(font_display(), word_size, "dux");
    float lock_w = mark_r * 2 + 18 + word_sz.x;
    float lx = origin.x + (W - lock_w) * 0.5f;
    logo_mark(dl, ImVec2(lx + mark_r, y + mark_r + 4), mark_r, 0.0f);
    gradient_text(dl, font_display(), word_size, ImVec2(lx + mark_r * 2 + 18, y + mark_r + 4 - word_sz.y * 0.55f), "dux",
                  t.text, mix(t.text, t.accent2, 0.65f));
    y += mark_r * 2 + 22;
    {
        const char* tag = tr(S::Tagline);
        ImVec2 ts = text_size(font_body(), kFontLarge, tag);
        dl->AddText(font_body(), kFontLarge, ImVec2(origin.x + (W - ts.x) * 0.5f, y), t.text_dim, tag);
        y += ts.y + 26;
    }

    ImGui::SetCursorScreenPos(ImVec2(x0, y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 20));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, to_vec4(with_alpha(t.panel, t.dark ? 0.82f : 0.92f)));
    ImGui::BeginChild("card", ImVec2(cw, 0),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    {
        ImDrawList* cdl = ImGui::GetWindowDrawList();
        const float scan_w = ImGui::CalcTextSize(tr(S::Scan)).x + 66;
        const float browse_w = ImGui::CalcTextSize(tr(S::Browse)).x + 60;
        const float input_w = ImGui::GetContentRegionAvail().x - scan_w - browse_w - 16;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12, 10));
        ImGui::SetNextItemWidth(input_w);
        bool enter = ImGui::InputTextWithHint("##path", tr(S::PathHint), path_buf_, sizeof path_buf_,
                                              ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine(0, 8);
        if (button(tr(S::Browse), ButtonKind::Secondary, Icon::Folder, true, ImVec2(browse_w, 0)))
            picker_.open(path_buf_);
        ImGui::SameLine(0, 8);
        if (button(tr(S::Scan), ButtonKind::Primary, Icon::Play, true, ImVec2(scan_w, 0)) || enter)
            start_scan(path_buf_);
        ImGui::PopStyleVar();

        ImGui::Dummy(ImVec2(0, 6));
        section_label(tr(S::QuickStart));
        struct Tile {
            std::string label, path;
            Icon icon;
            const SpaceInfo* space;
        };
        std::vector<Tile> tiles;
        for (const auto& p : places_) tiles.push_back({tr(p.label), p.path, p.label == S::Home ? Icon::Home : Icon::Folder, nullptr});
        for (std::size_t i = 0; i < volumes_.size(); ++i)
            tiles.push_back({volumes_[i].label, volumes_[i].path, Icon::Drive, &volume_space_[i]});

        const float avail = ImGui::GetContentRegionAvail().x;
        const int cols = avail > 680 ? 4 : (avail > 480 ? 3 : 2);
        const float gap = 10;
        const float tw = (avail - gap * (cols - 1)) / cols, th = 62;
        for (std::size_t i = 0; i < tiles.size(); ++i) {
            const Tile& tile = tiles[i];
            if (i % cols != 0) ImGui::SameLine(0, gap);
            ImGui::PushID(static_cast<int>(i));
            ImVec2 p = ImGui::GetCursorScreenPos();
            bool clicked = ImGui::InvisibleButton("tile", ImVec2(tw, th));
            bool hov = ImGui::IsItemHovered();
            ImVec2 e(p.x + tw, p.y + th);
            cdl->AddRectFilled(p, e, hov ? mix(t.panel_alt, t.accent, 0.12f) : t.panel_alt, t.rounding);
            cdl->AddRect(p, e, hov ? with_alpha(t.accent, 0.7f) : t.border, t.rounding);
            ImU32 ic = tile.space ? t.accent2 : t.palette[i % t.palette.size()];
            cdl->AddRectFilled(ImVec2(p.x + 12, p.y + 14), ImVec2(p.x + 46, p.y + 48), with_alpha(ic, 0.16f), t.rounding * 0.8f);
            draw_icon(cdl, tile.icon, ImVec2(p.x + 19, p.y + 21), 20, ic);
            float tx = p.x + 58, tmax = tw - 66;
            std::string name = ellipsize(font_bold(), kFontBody, tile.label, tmax);
            cdl->AddText(font_bold(), kFontBody, ImVec2(tx, p.y + 12), t.text, name.c_str());
            if (tile.space && tile.space->ok) {
                float frac = std::clamp(1.0f - pct(tile.space->free, tile.space->capacity), 0.0f, 1.0f);
                ImVec2 bp(tx, p.y + 34), be(tx + tmax, p.y + 38);
                cdl->AddRectFilled(bp, be, with_alpha(t.text, 0.1f), 2);
                ImU32 bc = frac > 0.9f ? t.bad : (frac > 0.75f ? t.warn : t.accent2);
                gradient_fill(cdl, bp, ImVec2(bp.x + (be.x - bp.x) * frac, be.y), bc, lighten(bc, 0.2f), 2);
                std::string s = fmt2(tr(S::FreeOf), human_size(tile.space->free), human_size(tile.space->capacity));
                s = ellipsize(font_body(), 11.0f, s, tmax);
                cdl->AddText(font_body(), 11.0f, ImVec2(tx, p.y + 42), t.text_dim, s.c_str());
            } else {
                std::string sub = ellipsize_middle(font_body(), 12.0f, tile.path, tmax);
                cdl->AddText(font_body(), 12.0f, ImVec2(tx, p.y + 34), t.text_dim, sub.c_str());
            }
            if (hov) tooltip(tile.path.c_str());
            if (clicked) start_scan(tile.path);
            ImGui::PopID();
        }

        if (!settings_.recent.empty()) {
            ImGui::Dummy(ImVec2(0, 8));
            ImVec2 lp = ImGui::GetCursorScreenPos();
            float right_edge = lp.x + ImGui::GetContentRegionAvail().x;
            section_label(tr(S::Recent));
            {
                // right-aligned text link on the label line
                ImVec2 after = ImGui::GetCursorScreenPos();
                ImVec2 ts = text_size(font_body(), 12.0f, tr(S::Clear));
                ImGui::SetCursorScreenPos(ImVec2(right_edge - ts.x, lp.y));
                if (ImGui::InvisibleButton("clear_recent", ImVec2(ts.x, 15))) {
                    settings_.recent.clear();
                    settings_.save();
                }
                bool h = ImGui::IsItemHovered();
                cdl->AddText(font_body(), 12.0f, ImVec2(right_edge - ts.x, lp.y), h ? t.accent2 : t.text_faint, tr(S::Clear));
                ImGui::SetCursorScreenPos(after);
            }
            std::string go;
            for (std::size_t i = 0; i < settings_.recent.size(); ++i) {
                const std::string& r = settings_.recent[i];
                ImGui::PushID(static_cast<int>(i) + 1000);
                ImVec2 p = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable("##recent", false, 0, ImVec2(0, 28))) go = r;
                bool hov = ImGui::IsItemHovered();
                draw_icon(cdl, Icon::Clock, ImVec2(p.x + 6, p.y + 7), 14, hov ? t.accent : t.text_faint);
                std::string s = ellipsize_middle(font_body(), kFontBody, r, ImGui::GetContentRegionAvail().x - 40);
                cdl->AddText(ImVec2(p.x + 30, p.y + 5), hov ? t.text : t.text_dim, s.c_str());
                ImGui::PopID();
            }
            if (!go.empty()) start_scan(go);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    welcome_card_h_ = ImGui::GetItemRectSize().y;
    y = ImGui::GetItemRectMax().y + 16;

    {
        const char* hint = tr(S::DropHint);
        ImVec2 ts = text_size(font_body(), kFontSmall, hint);
        float hx = origin.x + (W - ts.x - 20) * 0.5f;
        draw_icon(dl, Icon::Info, ImVec2(hx, y + 1), 14, t.text_faint);
        dl->AddText(font_body(), kFontSmall, ImVec2(hx + 20, y), t.text_faint, hint);
    }

    ImVec2 cs = brand_credit(dl, ImVec2(0, 0), 12.0f, false);
    float by = origin.y + H - 46;
    if (by > y + 40) {
        brand_credit(dl, ImVec2(origin.x + (W - cs.x) * 0.5f, by), 12.0f);
        std::string ver = std::string("v") + DUX_VERSION;
        ImVec2 vs = text_size(font_body(), 11.0f, ver.c_str());
        dl->AddText(font_body(), 11.0f, ImVec2(origin.x + (W - vs.x) * 0.5f, by + 19), t.text_faint, ver.c_str());
    }
}

// ============================================================================ scanning

void App::draw_scanning(ImVec2 origin, ImVec2 size) {
    const Theme& t = theme();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float W = size.x, H = size.y;
    const float time = static_cast<float>(ImGui::GetTime());
    const float elapsed = static_cast<float>(ImGui::GetTime() - scan_started_);

    const float R = std::min(110.0f, H * 0.16f);
    ImVec2 c(origin.x + W * 0.5f, origin.y + H * 0.32f);
    dl->AddCircleFilled(c, R, with_alpha(t.panel, 0.6f), 96);
    for (int i = 1; i <= 4; ++i) dl->AddCircle(c, R * i / 4.0f, with_alpha(t.accent, 0.18f + 0.05f * i), 96, 1.0f);
    dl->AddLine(ImVec2(c.x - R, c.y), ImVec2(c.x + R, c.y), with_alpha(t.accent, 0.15f));
    dl->AddLine(ImVec2(c.x, c.y - R), ImVec2(c.x, c.y + R), with_alpha(t.accent, 0.15f));
    const float ang = time * 2.2f;
    const int trail = 36;
    for (int i = 0; i < trail; ++i) {
        float a1 = ang - i * 0.035f, a0 = a1 - 0.037f;
        dl->PathLineTo(c);
        dl->PathArcTo(c, R - 1, a0, a1, 3);
        dl->PathFillConvex(with_alpha(t.accent2, 0.32f * (1.0f - static_cast<float>(i) / trail)));
    }
    dl->AddLine(c, ImVec2(c.x + std::cos(ang) * R, c.y + std::sin(ang) * R), t.accent2, 2.0f);
    for (int i = 0; i < 9; ++i) {  // blips that light up when the sweep passes
        float ba = static_cast<float>(i) * 2.399f;
        float br = R * (0.25f + 0.7f * std::fmod(static_cast<float>(i) * 0.37f, 1.0f));
        float diff = std::fmod(ang - ba + 100 * kPi, 2 * kPi);
        float glow = std::max(0.0f, 1.0f - diff / 2.5f);
        ImVec2 bp(c.x + std::cos(ba) * br, c.y + std::sin(ba) * br);
        dl->AddCircleFilled(bp, 3.0f + glow * 2.0f, with_alpha(t.palette[static_cast<std::size_t>(i) % 4], 0.15f + glow * 0.85f));
    }
    logo_mark(dl, c, R * 0.2f, time * 1.5f);

    float y = c.y + R + 34;
    {
        int dots = static_cast<int>(time * 2.5f) % 4;
        std::string title = std::string(tr(S::Scanning)) + std::string(static_cast<std::size_t>(dots), '.');
        ImVec2 ts = text_size(font_bold(), kFontTitle, tr(S::Scanning));
        dl->AddText(font_bold(), kFontTitle, ImVec2(origin.x + (W - ts.x) * 0.5f, y), t.text, title.c_str());
        y += ts.y + 6;
        std::string p = ellipsize_middle(font_body(), kFontBody, scan_path_, W - 160);
        ImVec2 ps = text_size(font_body(), kFontBody, p.c_str());
        dl->AddText(font_body(), kFontBody, ImVec2(origin.x + (W - ps.x) * 0.5f, y), t.text_dim, p.c_str());
        y += ps.y + 26;
    }

    std::uint64_t files = progress_ ? progress_->files.load() : 0;
    std::uint64_t dirs = progress_ ? progress_->dirs.load() : 0;
    std::uint64_t bytes = progress_ ? progress_->bytes.load() : 0;
    double rate = elapsed > 0.05f ? static_cast<double>(files + dirs) / elapsed : 0.0;
    struct Stat {
        S label;
        std::string value;
        ImU32 color;
    } stats[] = {
        {S::Files, with_commas(files), t.palette[0]},
        {S::Folders, with_commas(dirs), t.palette[1]},
        {S::Size, human_size(bytes), t.palette[2]},
        {S::Speed, fmt(tr(S::PerSec), with_commas(static_cast<std::uint64_t>(rate))), t.palette[3]},
    };
    const float card_w = std::min(170.0f, (W - 120) / 4), card_h = 76, gap = 12;
    float x = origin.x + (W - (card_w * 4 + gap * 3)) * 0.5f;
    for (const Stat& s : stats) {
        ImVec2 a(x, y), b(x + card_w, y + card_h);
        dl->AddRectFilled(a, b, t.panel, t.rounding);
        dl->AddRect(a, b, t.border, t.rounding);
        dl->AddRectFilled(ImVec2(a.x, a.y + 14), ImVec2(a.x + 3, b.y - 14), s.color, 2);
        std::string v = ellipsize(font_bold(), 22.0f, s.value, card_w - 28);
        dl->AddText(font_bold(), 22.0f, ImVec2(a.x + 16, a.y + 14), t.text, v.c_str());
        dl->AddText(font_body(), kFontSmall, ImVec2(a.x + 16, a.y + 46), t.text_dim, tr(s.label));
        x += card_w + gap;
    }
    y += card_h + 18;

    if (progress_) {
        std::string cur = ellipsize_middle(font_body(), 12.0f, progress_->current(), std::min(720.0f, W - 120));
        ImVec2 cs = text_size(font_body(), 12.0f, cur.c_str());
        dl->AddText(font_body(), 12.0f, ImVec2(origin.x + (W - cs.x) * 0.5f, y), t.text_faint, cur.c_str());
    }
    y += 26;
    char el[64];
    std::snprintf(el, sizeof el, "%s  %02d:%02d", tr(S::Elapsed), static_cast<int>(elapsed) / 60, static_cast<int>(elapsed) % 60);
    ImVec2 es = text_size(font_body(), kFontSmall, el);
    dl->AddText(font_body(), kFontSmall, ImVec2(origin.x + (W - es.x) * 0.5f, y), t.text_dim, el);
    y += 30;

    float bw = ImGui::CalcTextSize(tr(S::Cancel)).x + 70;
    ImGui::SetCursorScreenPos(ImVec2(origin.x + (W - bw) * 0.5f, y));
    if (button(tr(S::Cancel), ButtonKind::Secondary, Icon::Close, true, ImVec2(bw, 0))) cancel_ = true;

    ImVec2 cs = brand_credit(dl, ImVec2(0, 0), 12.0f, false);
    if (origin.y + H - 46 > y + 60) brand_credit(dl, ImVec2(origin.x + (W - cs.x) * 0.5f, origin.y + H - 46), 12.0f);
}

// ============================================================================ results

void App::draw_results(ImVec2 origin, ImVec2 size) {
    if (!current_) return;
    draw_top_bar(origin, size.x, kTopBarH);

    const float body_y = origin.y + kTopBarH + kGap;
    const float body_h = size.y - kTopBarH - kStatusH - kGap * 2;
    ImGui::SetCursorScreenPos(ImVec2(origin.x + kGap, body_y));
    draw_side_panel(body_h);
    ImGui::SameLine(0, kGap);
    draw_map_panel(body_h);

    draw_status_bar(ImVec2(origin.x, origin.y + size.y - kStatusH), size.x, kStatusH);
}

void App::draw_top_bar(ImVec2 origin, float width, float height) {
    const Theme& t = theme();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height), with_alpha(t.panel, t.dark ? 0.75f : 0.88f));
    dl->AddLine(ImVec2(origin.x, origin.y + height), ImVec2(origin.x + width, origin.y + height), t.border);

    const float fh = ImGui::GetFrameHeight();
    const float cy = origin.y + (height - fh) * 0.5f;

    // Logo (click = new scan screen)
    ImGui::SetCursorScreenPos(ImVec2(origin.x + 14, cy));
    ImVec2 lp = ImGui::GetCursorScreenPos();
    float word_w = text_size(font_display(), 24.0f, "dux").x;
    if (ImGui::InvisibleButton("logo", ImVec2(30 + word_w, fh))) {
        screen_ = Screen::Welcome;
        update_title();
    }
    tooltip(tr(S::TipNewScan));
    logo_mark(dl, ImVec2(lp.x + 12, lp.y + fh * 0.5f), 12.0f, 0.0f);
    gradient_text(dl, font_display(), 24.0f, ImVec2(lp.x + 30, lp.y + (fh - 24) * 0.5f - 1), "dux", t.text,
                  mix(t.text, t.accent2, 0.65f));

    // Right-side controls (laid out from the right edge)
    const char* color_labels[] = {tr(S::ColorFolders), tr(S::ColorTypes)};
    const char* depth_labels[] = {"1", "2", "3", "4"};
    auto seg_w = [&](const char* const* labels, int n) {
        float w = 4;
        for (int i = 0; i < n; ++i) w += ImGui::CalcTextSize(labels[i]).x + ImGui::GetStyle().FramePadding.x * 2;
        return w;
    };
    const float sp = 8;
    float right = origin.x + width - 14;
    float w_icons = fh * 3 + sp * 2;
    float w_depth = seg_w(depth_labels, 4), w_color = seg_w(color_labels, 2);
    float w_depth_lbl = ImGui::CalcTextSize(tr(S::Depth)).x, w_color_lbl = ImGui::CalcTextSize(tr(S::ColorBy)).x;
    float group_w = w_icons + 18 + w_depth + w_depth_lbl + sp + 18 + w_color + w_color_lbl + sp;
    float gx = right - group_w;

    ImGui::SetCursorScreenPos(ImVec2(gx, cy));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(to_vec4(t.text_dim), "%s", tr(S::ColorBy));
    ImGui::SameLine(0, sp);
    if (segmented("color", &settings_.color_mode, color_labels, 2)) settings_.save();
    ImGui::SameLine(0, 18);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(to_vec4(t.text_dim), "%s", tr(S::Depth));
    ImGui::SameLine(0, sp);
    int depth_idx = settings_.depth - 1;
    if (segmented("depth", &depth_idx, depth_labels, 4)) {
        settings_.depth = depth_idx + 1;
        settings_.save();
    }
    ImGui::SameLine(0, 18);
    if (icon_button("rescan", Icon::Refresh, tr(S::TipRescan))) {
        restore_path_ = full_path(current_);
        start_scan(root_->name);
    }
    ImGui::SameLine(0, sp);
    if (icon_button("newscan", Icon::Search, tr(S::TipNewScan))) picker_.open(root_->name);
    ImGui::SameLine(0, sp);
    if (icon_button("settings", Icon::Gear, tr(S::TipSettings))) {
        settings_request_ = true;
        settings_anchor_ = ImVec2(ImGui::GetItemRectMax().x, ImGui::GetItemRectMax().y + 6);
    }

    // Up + breadcrumb between logo and controls
    float bx = lp.x + 30 + word_w + 22;
    dl->AddLine(ImVec2(bx - 11, origin.y + 14), ImVec2(bx - 11, origin.y + height - 14), t.border);
    ImGui::SetCursorScreenPos(ImVec2(bx, cy));
    ImGui::BeginDisabled(current_->parent == nullptr);
    if (icon_button("up", Icon::Up, tr(S::TipUp))) go_up();
    ImGui::EndDisabled();
    ImGui::SameLine(0, 6);
    draw_breadcrumb(gx - ImGui::GetCursorScreenPos().x - 20);
}

void App::draw_breadcrumb(float max_width) {
    const Theme& t = theme();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    std::vector<const Node*> chain;
    for (const Node* n = current_; n; n = n->parent) chain.push_back(n);
    std::reverse(chain.begin(), chain.end());

    const float fs = ImGui::GetFontSize();
    const float chev = 16, padx = 8;
    std::vector<std::string> labels;
    for (std::size_t i = 0; i < chain.size(); ++i)
        labels.push_back(i == 0 ? ellipsize_middle(font_body(), fs, chain[i]->name, 260)
                                : ellipsize(font_body(), fs, chain[i]->name, 200));
    auto width_of = [&](std::size_t i) {
        return text_size(i + 1 == chain.size() ? font_bold() : font_body(), fs, labels[i].c_str()).x + padx * 2;
    };
    // Collapse middle crumbs into "…" while too wide.
    std::vector<bool> shown(chain.size(), true);
    auto total = [&] {
        float w = 0;
        bool ell = false;
        for (std::size_t i = 0; i < chain.size(); ++i) {
            if (shown[i]) w += width_of(i) + chev;
            else if (!ell) {
                w += 30 + chev;
                ell = true;
            }
        }
        return w;
    };
    for (std::size_t i = 1; i + 1 < chain.size() && total() > max_width; ++i) shown[i] = false;

    const float fh = ImGui::GetFrameHeight();
    bool ell_drawn = false;
    for (std::size_t i = 0; i < chain.size(); ++i) {
        if (!shown[i]) {
            if (ell_drawn) continue;
            ell_drawn = true;
            ImGui::PushID("ell");
            ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("e", ImVec2(30, fh))) {
                std::size_t j = i;
                while (j + 1 < chain.size() && !shown[j + 1]) ++j;
                navigate(chain[j]);
            }
            dl->AddText(ImVec2(p.x + 8, p.y + (fh - fs) * 0.5f), t.text_dim, "\xE2\x80\xA6");
            ImGui::PopID();
            ImGui::SameLine(0, 0);
        } else {
            bool last = i + 1 == chain.size();
            ImGui::PushID(static_cast<int>(i));
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = width_of(i);
            if (ImGui::InvisibleButton("c", ImVec2(w, fh)) && !last) navigate(chain[i]);
            bool hov = ImGui::IsItemHovered();
            if (hov && !last) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + fh), with_alpha(t.accent, 0.12f), ImGui::GetStyle().FrameRounding);
            if (i == 0) tooltip(chain[0]->name.c_str());
            dl->AddText(last ? font_bold() : font_body(), fs, ImVec2(p.x + padx, p.y + (fh - fs) * 0.5f),
                        last ? t.text : (hov ? t.text : t.text_dim), labels[i].c_str());
            ImGui::PopID();
            ImGui::SameLine(0, 0);
        }
        if (i + 1 < chain.size()) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            draw_icon(dl, Icon::Chevron, ImVec2(p.x + 2, p.y + (fh - 12) * 0.5f), 12, t.text_faint);
            ImGui::Dummy(ImVec2(chev, fh));
            ImGui::SameLine(0, 0);
        }
    }
    ImGui::NewLine();
}

void App::draw_side_panel(float height) {
    const float W = ImGui::GetMainViewport()->Size.x;
    ImGui::SetNextWindowSizeConstraints(ImVec2(300, height), ImVec2(std::max(320.0f, W * 0.62f), height));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
    ImGui::BeginChild("side", ImVec2(std::clamp(W * 0.37f, 340.0f, 560.0f), height),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX | ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar);
    if (ImGui::BeginTabBar("tabs")) {
        if (ImGui::BeginTabItem(tr(S::TabContents))) {
            draw_contents_tab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr(S::TabLargest))) {
            draw_largest_tab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tr(S::TabTypes))) {
            draw_types_tab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void App::rebuild_rows() {
    rows_.clear();
    for (std::size_t i = 0; i < current_->children.size(); ++i) rows_.push_back(i);
    const auto& ch = current_->children;
    std::stable_sort(rows_.begin(), rows_.end(), [&](std::size_t a, std::size_t b) {
        const Node& x = *ch[a];
        const Node& y = *ch[b];
        int c = 0;
        switch (sort_by_) {
            case SortBy::Size: c = x.size < y.size ? -1 : (x.size > y.size ? 1 : 0); break;
            case SortBy::Files: c = x.file_count < y.file_count ? -1 : (x.file_count > y.file_count ? 1 : 0); break;
            case SortBy::Name: c = x.name < y.name ? -1 : (x.name > y.name ? 1 : 0); break;
        }
        if (c == 0) return a < b;
        return sort_desc_ ? c > 0 : c < 0;
    });
    rows_dirty_ = false;
}

void App::open_context(const Node* node) {
    ctx_node_ = node;
    ctx_request_ = true;
}

void App::draw_contents_tab() {
    const Theme& t = theme();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool by_type = settings_.color_mode == 1;

    ImGui::Dummy(ImVec2(0, 2));
    ImGui::PushFont(font_bold(), kFontLarge);
    std::string title = ellipsize(font_bold(), kFontLarge, current_->name, ImGui::GetContentRegionAvail().x);
    ImGui::TextUnformatted(title.c_str());
    ImGui::PopFont();
    ImGui::PushFont(nullptr, kFontSmall);
    ImGui::TextColored(to_vec4(t.accent2), "%s", human_size(current_->size).c_str());
    ImGui::SameLine();
    ImGui::TextColored(to_vec4(t.text_dim), "\xC2\xB7  %s  \xC2\xB7  %s %s",
                       fmt(tr(S::Items), with_commas(current_->children.size() + current_->hidden_count)).c_str(),
                       with_commas(current_->file_count).c_str(), tr(S::StatusFiles));
    if (root_ && current_ != root_.get()) {
        ImGui::SameLine();
        ImGui::TextColored(to_vec4(t.text_faint), "\xC2\xB7  %.1f%% %s", 100.0f * pct(current_->size, root_->size), tr(S::OfTotal));
    }
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 2));

    if (rows_dirty_) rebuild_rows();

    const ImGuiTableFlags flags = ImGuiTableFlags_Sortable | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
                                  ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX |
                                  ImGuiTableFlags_BordersInnerH;
    list_hover_ = nullptr;
    if (!ImGui::BeginTable("contents", 4, flags)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    auto fit = [](S header, float min_w) { return std::max(min_w, ImGui::CalcTextSize(tr(header)).x + 18.0f); };
    ImGui::TableSetupColumn(tr(S::ColName), ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_PreferSortAscending);
    ImGui::TableSetupColumn(tr(S::ColSize), ImGuiTableColumnFlags_DefaultSort | ImGuiTableColumnFlags_PreferSortDescending, fit(S::ColSize, 64));
    ImGui::TableSetupColumn(tr(S::ColShare), ImGuiTableColumnFlags_NoSort, 92);
    ImGui::TableSetupColumn(tr(S::ColFiles), ImGuiTableColumnFlags_PreferSortDescending, fit(S::ColFiles, 58));
    ImGui::TableHeadersRow();

    if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs()) {
        if (specs->SpecsDirty && specs->SpecsCount > 0) {
            const auto& s = specs->Specs[0];
            sort_by_ = s.ColumnIndex == 0 ? SortBy::Name : (s.ColumnIndex == 3 ? SortBy::Files : SortBy::Size);
            sort_desc_ = s.SortDirection == ImGuiSortDirection_Descending;
            rebuild_rows();
            specs->SpecsDirty = false;
        }
    }

    const float row_h = 28;
    const float fs = ImGui::GetFontSize();

    if (current_->parent) {
        ImGui::TableNextRow(0, row_h);
        ImGui::TableSetColumnIndex(0);
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##up", false, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0, row_h))) go_up();
        draw_icon(dl, Icon::Up, ImVec2(p.x + 10, p.y + 7), 14, t.text_dim);
        dl->AddText(ImVec2(p.x + 34, p.y + (row_h - fs) * 0.5f), t.text_dim, tr(S::UpOneLevel));
    }

    const auto& ch = current_->children;
    for (std::size_t r = 0; r < rows_.size(); ++r) {
        const std::size_t idx = rows_[r];
        const Node* n = ch[idx].get();
        ImGui::TableNextRow(0, row_h);
        ImGui::TableSetColumnIndex(0);
        ImGui::PushID(static_cast<int>(idx));
        ImVec2 p = ImGui::GetCursorScreenPos();
        const bool sel = n == selected_;
        if (sel && scroll_to_selected_) {
            ImGui::SetScrollHereY(0.4f);
            scroll_to_selected_ = false;
        }
        if (ImGui::Selectable("##row", sel, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick,
                              ImVec2(0, row_h))) {
            selected_ = n;
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                if (n->is_dir)
                    navigate(n);
                else if (!n->synthetic)
                    reveal_in_file_manager(full_path(n), false);
            }
        }
        if (ImGui::IsItemHovered()) list_hover_ = n;
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
            selected_ = n;
            open_context(n);
        }

        if (n->synthetic && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24);
            ImGui::TextUnformatted(tr(S::HiddenSpaceTip));
            if (has_privacy_settings()) ImGui::TextColored(to_vec4(t.accent2), "%s", tr(S::FullDiskAccessHint));
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        ImU32 swatch = n->synthetic ? t.warn
                       : (by_type && !n->is_dir) ? TreemapView::type_color(*n)
                                                 : (by_type ? t.text_faint : TreemapView::folder_color(idx));
        float colw = ImGui::GetContentRegionAvail().x;
        dl->AddRectFilled(ImVec2(p.x + 2, p.y + 7), ImVec2(p.x + 5, p.y + row_h - 7), swatch, 2);
        draw_icon(dl, n->synthetic ? Icon::Warning : (n->is_dir ? Icon::Folder : Icon::File), ImVec2(p.x + 12, p.y + 6), 16,
                  n->synthetic ? t.warn : (n->is_dir ? mix(swatch, t.text, 0.15f) : with_alpha(t.text_dim, 0.8f)));
        std::string name = ellipsize(font_body(), fs, n->name, colw - 40);
        dl->AddText(ImVec2(p.x + 36, p.y + (row_h - fs) * 0.5f), t.text, name.c_str());

        ImGui::TableSetColumnIndex(1);
        std::string sz = human_size(n->size);
        float sw = ImGui::CalcTextSize(sz.c_str()).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - sw);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (row_h - fs) * 0.5f - 2);
        ImGui::TextUnformatted(sz.c_str());

        ImGui::TableSetColumnIndex(2);
        float f = pct(n->size, current_->size);
        ImVec2 bp = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(bp.x, bp.y + row_h * 0.5f - 3));
        size_bar(ImVec2(46, 6), f, swatch);
        char pbuf[16];
        std::snprintf(pbuf, sizeof pbuf, f >= 0.0995f ? "%.0f%%" : "%.1f%%", f * 100.0f);
        dl->AddText(font_body(), kFontSmall, ImVec2(bp.x + 52, bp.y + (row_h - kFontSmall) * 0.5f - 1), t.text_dim, pbuf);

        ImGui::TableSetColumnIndex(3);
        std::string fc = n->is_dir ? with_commas(n->file_count) : "";
        float fw = ImGui::CalcTextSize(fc.c_str()).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - fw);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (row_h - fs) * 0.5f - 2);
        ImGui::TextColored(to_vec4(t.text_dim), "%s", fc.c_str());
        ImGui::PopID();
    }

    if (current_->hidden_count) {
        ImGui::TableNextRow(0, row_h);
        ImGui::TableSetColumnIndex(0);
        ImVec2 p = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(ImVec2(p.x + 2, p.y + 7), ImVec2(p.x + 5, p.y + row_h - 7), t.hidden, 2);
        draw_icon(dl, Icon::Layers, ImVec2(p.x + 12, p.y + 6), 16, t.text_faint);
        std::string s = fmt(tr(S::SmallerFiles), with_commas(current_->hidden_count));
        dl->AddText(ImVec2(p.x + 36, p.y + (row_h - fs) * 0.5f), t.text_dim, s.c_str());
        ImGui::Dummy(ImVec2(0, row_h));
        ImGui::TableSetColumnIndex(1);
        std::string sz = human_size(current_->hidden_size);
        float sw = ImGui::CalcTextSize(sz.c_str()).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - sw);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (row_h - fs) * 0.5f - 2);
        ImGui::TextColored(to_vec4(t.text_dim), "%s", sz.c_str());
    }
    ImGui::EndTable();
}

void App::draw_largest_tab() {
    const Theme& t = theme();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit |
                                  ImGuiTableFlags_PadOuterX | ImGuiTableFlags_BordersInnerH;
    ImGui::Dummy(ImVec2(0, 2));
    if (!ImGui::BeginTable("largest", 3, flags)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(tr(S::ColName), ImGuiTableColumnFlags_WidthStretch, 0.55f);
    ImGui::TableSetupColumn(tr(S::ColSize), 0, std::max(64.0f, ImGui::CalcTextSize(tr(S::ColSize)).x + 12.0f));
    ImGui::TableSetupColumn(tr(S::ColLocation), ImGuiTableColumnFlags_WidthStretch, 0.45f);
    ImGui::TableHeadersRow();
    const float row_h = 40, fs = ImGui::GetFontSize();
    ImGuiListClipper clip;
    clip.Begin(static_cast<int>(largest_.size()), row_h);
    while (clip.Step()) {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const Node* n = largest_[static_cast<std::size_t>(i)];
            ImGui::TableNextRow(0, row_h);
            ImGui::TableSetColumnIndex(0);
            ImGui::PushID(i);
            ImVec2 p = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##f", n == selected_, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick,
                                  ImVec2(0, row_h))) {
                navigate(n->parent);
                selected_ = n;
                scroll_to_selected_ = true;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) reveal_in_file_manager(full_path(n), false);
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) open_context(n);
            float colw = ImGui::GetContentRegionAvail().x;
            ImU32 col = TreemapView::type_color(*n);
            draw_icon(dl, Icon::File, ImVec2(p.x + 4, p.y + 11), 18, col);
            char rank[16];
            std::snprintf(rank, sizeof rank, "#%d", i + 1);
            std::string name = ellipsize(font_body(), fs, n->name, colw - 34);
            dl->AddText(ImVec2(p.x + 30, p.y + 4), t.text, name.c_str());
            dl->AddText(font_body(), 11.5f, ImVec2(p.x + 30, p.y + 22), t.text_faint, rank);

            ImGui::TableSetColumnIndex(1);
            std::string sz = human_size(n->size);
            float sw = ImGui::CalcTextSize(sz.c_str()).x;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - sw);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (row_h - fs) * 0.5f - 2);
            ImGui::TextColored(to_vec4(t.accent2), "%s", sz.c_str());

            ImGui::TableSetColumnIndex(2);
            std::string loc = ellipsize_middle(font_body(), kFontSmall, relative_location(n->parent), ImGui::GetContentRegionAvail().x);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (row_h - kFontSmall) * 0.5f - 2);
            ImGui::PushFont(nullptr, kFontSmall);
            ImGui::TextColored(to_vec4(t.text_dim), "%s", loc.c_str());
            ImGui::PopFont();
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
}

void App::draw_types_tab() {
    const Theme& t = theme();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    constexpr int kCats = static_cast<int>(Category::Count);
    std::uint64_t cat_size[kCats] = {}, cat_count[kCats] = {}, total = 0;
    for (const auto& ts : types_) {
        int c = static_cast<int>(category_of(ts.ext));
        cat_size[c] += ts.size;
        cat_count[c] += ts.count;
        total += ts.size;
    }
    int order[kCats];
    for (int i = 0; i < kCats; ++i) order[i] = i;
    std::sort(order, order + kCats, [&](int a, int b) { return cat_size[a] > cat_size[b]; });

    ImGui::Dummy(ImVec2(0, 4));
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x, h = 16;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), with_alpha(t.text, 0.06f), t.rounding);
    float x = p.x;
    for (int k = 0; k < kCats; ++k) {
        int c = order[k];
        float seg = w * pct(cat_size[c], total);
        if (seg < 1) continue;
        ImDrawFlags fl = 0;
        dl->AddRectFilled(ImVec2(x, p.y), ImVec2(x + seg, p.y + h), t.category[static_cast<std::size_t>(c)],
                          k == 0 ? t.rounding : 0, k == 0 ? ImDrawFlags_RoundCornersLeft : fl);
        x += seg;
    }
    ImGui::Dummy(ImVec2(w, h + 6));

    const float right_edge = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    for (int k = 0; k < kCats; ++k) {
        int c = order[k];
        if (!cat_count[c]) continue;
        ImVec2 q = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(ImVec2(q.x, q.y + 4), ImVec2(q.x + 10, q.y + 14), t.category[static_cast<std::size_t>(c)], 3);
        ImGui::Dummy(ImVec2(16, 18));
        ImGui::SameLine(0, 0);
        ImGui::TextUnformatted(tr(category_label(static_cast<Category>(c))));
        std::string right = human_size(cat_size[c]);
        char pb[16];
        std::snprintf(pb, sizeof pb, "%5.1f%%", 100.0f * pct(cat_size[c], total));
        float rw = ImGui::CalcTextSize(right.c_str()).x + 60;
        ImGui::SameLine(right_edge - rw);
        ImGui::TextColored(to_vec4(t.text), "%s", right.c_str());
        ImGui::SameLine(right_edge - 48);
        ImGui::TextColored(to_vec4(t.text_dim), "%s", pb);
    }
    ImGui::Dummy(ImVec2(0, 6));

    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit |
                                  ImGuiTableFlags_PadOuterX | ImGuiTableFlags_BordersInnerH;
    if (!ImGui::BeginTable("types", 4, flags)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    auto fit = [](S header, float min_w) { return std::max(min_w, ImGui::CalcTextSize(tr(header)).x + 12.0f); };
    ImGui::TableSetupColumn(tr(S::ColType), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(tr(S::ColSize), 0, fit(S::ColSize, 64));
    ImGui::TableSetupColumn(tr(S::ColShare), 0, 92);
    ImGui::TableSetupColumn(tr(S::ColCount), 0, fit(S::ColCount, 64));
    ImGui::TableHeadersRow();
    const float row_h = 26, fs = ImGui::GetFontSize();
    ImGuiListClipper clip;
    clip.Begin(static_cast<int>(std::min<std::size_t>(types_.size(), 500)), row_h);
    while (clip.Step()) {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
            const TypeStat& ts = types_[static_cast<std::size_t>(i)];
            ImU32 col = t.category[static_cast<std::size_t>(category_of(ts.ext))];
            ImGui::TableNextRow(0, row_h);
            ImGui::TableSetColumnIndex(0);
            ImVec2 q = ImGui::GetCursorScreenPos();
            dl->AddRectFilled(ImVec2(q.x + 2, q.y + 8), ImVec2(q.x + 12, q.y + 18), col, 3);
            std::string label = ts.ext.empty() ? tr(S::NoExt) : "." + ts.ext;
            dl->AddText(ImVec2(q.x + 20, q.y + (row_h - fs) * 0.5f), ts.ext.empty() ? t.text_dim : t.text, label.c_str());
            ImGui::Dummy(ImVec2(0, row_h));
            ImGui::TableSetColumnIndex(1);
            std::string sz = human_size(ts.size);
            float sw = ImGui::CalcTextSize(sz.c_str()).x;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - sw);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (row_h - fs) * 0.5f - 2);
            ImGui::TextUnformatted(sz.c_str());
            ImGui::TableSetColumnIndex(2);
            ImVec2 bp = ImGui::GetCursorScreenPos();
            float f = pct(ts.size, total);
            ImGui::SetCursorScreenPos(ImVec2(bp.x, bp.y + row_h * 0.5f - 3));
            size_bar(ImVec2(46, 6), f, col);
            char pb[16];
            std::snprintf(pb, sizeof pb, f >= 0.0995f ? "%.0f%%" : "%.1f%%", f * 100.0f);
            dl->AddText(font_body(), kFontSmall, ImVec2(bp.x + 52, bp.y + (row_h - kFontSmall) * 0.5f - 1), t.text_dim, pb);
            ImGui::TableSetColumnIndex(3);
            std::string cnt = with_commas(ts.count);
            float cw = ImGui::CalcTextSize(cnt.c_str()).x;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - cw);
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (row_h - fs) * 0.5f - 2);
            ImGui::TextColored(to_vec4(t.text_dim), "%s", cnt.c_str());
        }
    }
    ImGui::EndTable();
}

void App::draw_map_panel(float height) {
    const Theme& t = theme();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
    ImGui::BeginChild("map", ImVec2(ImGui::GetContentRegionAvail().x - kGap, height),
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    ImGui::PushFont(font_bold(), kFontTitle * 0.9f);
    std::string title = ellipsize(font_bold(), kFontTitle * 0.9f, current_->name, ImGui::GetContentRegionAvail().x * 0.6f);
    ImGui::TextUnformatted(title.c_str());
    ImGui::PopFont();
    ImGui::SameLine(0, 12);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 5);
    ImGui::PushFont(font_bold(), kFontBody);
    ImGui::TextColored(to_vec4(t.accent2), "%s", human_size(current_->size).c_str());
    ImGui::PopFont();

    const bool by_type = settings_.color_mode == 1;
    float legend_h = by_type ? 26.0f : 0.0f;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float appear = std::clamp(static_cast<float>(ImGui::GetTime() - nav_time_) / 0.25f, 0.0f, 1.0f);
    const Node* highlight = list_hover_ ? list_hover_ : selected_;
    auto ev = treemap_.draw(*current_, ImVec2(avail.x, avail.y - legend_h), highlight, settings_.depth,
                            by_type ? ColorMode::Types : ColorMode::Folders, appear);
    if (ev.clicked) selected_ = ev.clicked->is_dir || ev.clicked->parent ? ev.clicked : nullptr;
    if (ev.clicked && ev.clicked == current_) selected_ = nullptr;  // hidden-files block
    if (ev.clicked_empty) selected_ = nullptr;
    if (ev.activated) {
        // Double click enters the folder under the cursor (for a file: the folder that holds it).
        const Node* target = ev.activated->is_dir ? ev.activated : ev.activated->parent;
        if (target && target != current_) {
            navigate(target);
            if (!ev.activated->is_dir) selected_ = ev.activated;
        }
    }
    if (ev.context && ev.context != current_) {
        selected_ = ev.context;
        open_context(ev.context);
    }
    if (ev.clicked && selected_) scroll_to_selected_ = true;

    if (by_type) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float x = p.x;
        for (int c = 0; c < static_cast<int>(Category::Count); ++c) {
            const char* name = tr(category_label(static_cast<Category>(c)));
            float w = text_size(font_body(), 12.0f, name).x;
            if (x + w + 24 > p.x + avail.x) break;
            dl->AddRectFilled(ImVec2(x, p.y + 9), ImVec2(x + 10, p.y + 19), t.category[static_cast<std::size_t>(c)], 3);
            dl->AddText(font_body(), 12.0f, ImVec2(x + 15, p.y + 7), t.text_dim, name);
            x += w + 30;
        }
        ImGui::Dummy(ImVec2(avail.x, legend_h - 4));
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void App::draw_status_bar(ImVec2 origin, float width, float height) {
    const Theme& t = theme();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 end(origin.x + width, origin.y + height);
    dl->AddRectFilled(origin, end, with_alpha(t.panel, t.dark ? 0.8f : 0.92f));
    dl->AddLine(origin, ImVec2(end.x, origin.y), t.border);
    const float fs = 12.5f;
    const float ty = origin.y + (height - fs) * 0.5f;

    char buf[512];
    std::snprintf(buf, sizeof buf, "%s  \xC2\xB7  %s %s  \xC2\xB7  %s %s  \xC2\xB7  %s %.2f s",
                  human_size(root_->size).c_str(), with_commas(stats_.files).c_str(), tr(S::StatusFiles),
                  with_commas(stats_.dirs).c_str(), tr(S::StatusFolders), tr(S::StatusIn), stats_.seconds);
    float x = origin.x + 14;
    draw_icon(dl, Icon::Drive, ImVec2(x, ty), 13, t.text_dim);
    x += 20;
    dl->AddText(font_body(), fs, ImVec2(x, ty), t.text_dim, buf);
    x += text_size(font_body(), fs, buf).x + 16;
    if (stats_.errors) {
        std::string e = fmt(tr(S::Unreadable), with_commas(stats_.errors));
        float ew = 19 + text_size(font_body(), fs, e.c_str()).x;
        ImGui::SetCursorScreenPos(ImVec2(x - 4, origin.y));
        if (ImGui::InvisibleButton("unreadable", ImVec2(ew + 8, height)) && has_privacy_settings()) open_privacy_settings();
        const bool hov = ImGui::IsItemHovered();
        if (hov && has_privacy_settings()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        tooltip(tr(has_privacy_settings() ? S::UnreadableTipMac : S::UnreadableTip));
        ImU32 wc = hov ? lighten(t.warn, 0.2f) : t.warn;
        draw_icon(dl, Icon::Warning, ImVec2(x, ty - 1), 14, wc);
        dl->AddText(font_body(), fs, ImVec2(x + 19, ty), wc, e.c_str());
        if (hov && has_privacy_settings()) dl->AddLine(ImVec2(x + 19, ty + fs + 1), ImVec2(x + ew, ty + fs + 1), wc);
    }

    // Right: credit (opens About) and disk usage
    ImVec2 cs = brand_credit(dl, ImVec2(0, 0), 11.0f, false);
    ImVec2 cp(end.x - cs.x - 16, origin.y + (height - 11) * 0.5f);
    ImGui::SetCursorScreenPos(ImVec2(cp.x - 4, origin.y));
    if (ImGui::InvisibleButton("credit", ImVec2(cs.x + 8, height))) about_request_ = true;
    brand_credit(dl, cp, 11.0f);
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    if (space_.ok && space_.capacity) {
        std::string s = fmt2(tr(S::FreeOf), human_size(space_.free), human_size(space_.capacity));
        float sw = text_size(font_body(), fs, s.c_str()).x;
        float bx = cp.x - 28 - sw - 90;
        float frac = std::clamp(1.0f - pct(space_.free, space_.capacity), 0.0f, 1.0f);
        ImU32 bc = frac > 0.9f ? t.bad : (frac > 0.75f ? t.warn : t.accent2);
        float by = origin.y + height * 0.5f - 3;
        dl->AddText(font_body(), fs, ImVec2(bx - text_size(font_body(), fs, tr(S::Disk)).x - 8, ty), t.text_faint, tr(S::Disk));
        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + 80, by + 6), with_alpha(t.text, 0.1f), 3);
        gradient_fill(dl, ImVec2(bx, by), ImVec2(bx + 80 * frac, by + 6), bc, lighten(bc, 0.2f), 3);
        dl->AddText(font_body(), fs, ImVec2(bx + 90, ty), t.text_dim, s.c_str());
        dl->AddLine(ImVec2(cp.x - 14, origin.y + 8), ImVec2(cp.x - 14, end.y - 8), t.border);
    }
}

// ============================================================================ overlays

void App::draw_context_menu() {
    if (ctx_request_) {
        ImGui::OpenPopup("##ctx");
        ctx_request_ = false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 4));
    if (ImGui::BeginPopup("##ctx")) {
        const Theme& t = theme();
        const Node* n = screen_ == Screen::Results ? ctx_node_ : nullptr;
        if (!n) ImGui::CloseCurrentPopup();
        if (n) {
            ImGui::PushFont(font_bold(), kFontBody);
            ImGui::TextUnformatted(ellipsize(font_bold(), kFontBody, n->name, 280).c_str());
            ImGui::PopFont();
            ImGui::TextColored(to_vec4(t.text_dim), "%s", human_size(n->size).c_str());
            ImGui::Separator();
            if (n->synthetic) {
                ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22);
                ImGui::TextColored(to_vec4(t.text_dim), "%s", tr(S::HiddenSpaceTip));
                ImGui::PopTextWrapPos();
                if (has_privacy_settings()) {
                    ImGui::Spacing();
                    if (button(tr(S::OpenPrivacySettings), ButtonKind::Primary, Icon::Gear, true)) {
                        open_privacy_settings();
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::EndPopup();
                ImGui::PopStyleVar(2);
                return;
            }
            auto item = [&](Icon icon, const char* label) {
                ImVec2 p = ImGui::GetCursorScreenPos();
                bool r = ImGui::Selectable((std::string("      ") + label).c_str(), false, 0, ImVec2(260, 24));
                draw_icon(ImGui::GetWindowDrawList(), icon, ImVec2(p.x + 2, p.y + 5), 14, t.accent);
                return r;
            };
            if (item(n->is_dir ? Icon::Folder : Icon::File, tr(S::MenuOpen))) {
                if (n->is_dir)
                    navigate(n);
                else
                    open_with_default_app(full_path(n));
            }
            if (item(Icon::Reveal, tr(S::MenuReveal))) reveal_in_file_manager(full_path(n), n->is_dir);
            if (item(Icon::Copy, tr(S::MenuCopy))) {
                ImGui::SetClipboardText(full_path(n).c_str());
                toast(tr(S::ToastCopied));
            }
            if (n->is_dir && item(Icon::Search, tr(S::MenuScanHere))) start_scan(full_path(n));
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
}

void App::draw_settings_popup() {
    if (settings_request_) {
        ImGui::OpenPopup("##settings");
        settings_request_ = false;
    }
    ImGui::SetNextWindowPos(settings_anchor_, ImGuiCond_Appearing, ImVec2(1.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
    if (ImGui::BeginPopup("##settings")) {
        const Theme& cur = theme();
        section_label(tr(S::Theme));
        for (int i = 0; i < static_cast<int>(ThemeId::Count); ++i) {
            const Theme& th = theme_by_id(static_cast<ThemeId>(i));
            if (i) ImGui::SameLine(0, 10);
            ImGui::PushID(i);
            ImVec2 p = ImGui::GetCursorScreenPos();
            const float w = 128, h = 82;
            if (ImGui::InvisibleButton("theme", ImVec2(w, h + 22)) && theme_id() != static_cast<ThemeId>(i)) {
                set_theme(static_cast<ThemeId>(i));
                settings_.theme = th.key;
                settings_.save();
                apply_theme();
            }
            bool hov = ImGui::IsItemHovered();
            bool sel = theme_id() == static_cast<ThemeId>(i);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 e(p.x + w, p.y + h);
            dl->AddRectFilledMultiColor(p, e, th.bg_top, th.bg_top, th.bg_bottom, th.bg_bottom);
            const float pad = 8;
            ImVec2 a(p.x + pad, p.y + pad + 10), b(e.x - pad, e.y - pad);
            float mw = b.x - a.x, mh = b.y - a.y;
            dl->AddRectFilled(a, ImVec2(a.x + mw * 0.55f, b.y), th.palette[0]);
            dl->AddRectFilled(ImVec2(a.x + mw * 0.55f + 2, a.y), ImVec2(b.x, a.y + mh * 0.6f), th.palette[1]);
            dl->AddRectFilled(ImVec2(a.x + mw * 0.55f + 2, a.y + mh * 0.6f + 2), ImVec2(a.x + mw * 0.8f, b.y), th.palette[2]);
            dl->AddRectFilled(ImVec2(a.x + mw * 0.8f + 2, a.y + mh * 0.6f + 2), b, th.palette[3]);
            dl->AddRectFilled(ImVec2(p.x + pad, p.y + 6), ImVec2(p.x + pad + 26, p.y + 10), th.accent, 2);
            dl->AddRect(p, e, sel ? cur.accent : (hov ? with_alpha(cur.accent, 0.5f) : cur.border), 6, 0, sel ? 2.5f : 1.0f);
            const char* name = tr(th.name);
            ImVec2 ts = ImGui::CalcTextSize(name);
            dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, e.y + 4), sel ? cur.text : cur.text_dim, name);
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0, 6));
        section_label(tr(S::Language));
        int li = lang() == Lang::Ru ? 1 : 0;
        const char* langs[] = {"English", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9"};
        if (segmented("lang", &li, langs, 2)) {
            settings_.lang = li == 1 ? "ru" : "en";
            settings_.save();
            apply_lang();
            if (hidden_node_) hidden_node_->name = tr(S::HiddenSpace);
            places_ = user_places();
        }
        ImGui::Dummy(ImVec2(0, 6));
        section_label(tr(S::SizeMode));
        int sm = settings_.apparent_size ? 1 : 0;
        const char* modes[] = {tr(S::SizeDisk), tr(S::SizeApparent)};
        if (segmented("size", &sm, modes, 2)) {
            settings_.apparent_size = sm == 1;
            settings_.save();
        }
        ImGui::Dummy(ImVec2(0, 8));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 2));
        if (button(tr(S::About), ButtonKind::Ghost, Icon::Info, true)) {
            about_request_ = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void App::draw_about() {
    if (about_request_) {
        ImGui::OpenPopup("##about");
        about_request_ = false;
    }
    const Theme& t = theme();
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(460, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28, 26));
    about_open_ = ImGui::BeginPopupModal("##about", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings |
                                                               ImGuiWindowFlags_AlwaysAutoResize);
    if (about_open_) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float W = ImGui::GetContentRegionAvail().x;
        ImVec2 p = ImGui::GetCursorScreenPos();
        const float r = 34, ws = 54;
        ImVec2 wsz = text_size(font_display(), ws, "dux");
        float lw = r * 2 + 14 + wsz.x;
        float lx = p.x + (W - lw) * 0.5f;
        logo_mark(dl, ImVec2(lx + r, p.y + r), r, static_cast<float>(ImGui::GetTime()) * 0.25f);
        gradient_text(dl, font_display(), ws, ImVec2(lx + r * 2 + 14, p.y + r - wsz.y * 0.55f), "dux", t.text,
                      mix(t.text, t.accent2, 0.65f));
        ImGui::Dummy(ImVec2(W, r * 2 + 12));

        auto centered = [&](const char* text, ImU32 col, ImFont* f, float size) {
            ImVec2 ts = text_size(f, size, text);
            ImVec2 q = ImGui::GetCursorScreenPos();
            dl->AddText(f, size, ImVec2(q.x + (W - ts.x) * 0.5f, q.y), col, text);
            ImGui::Dummy(ImVec2(W, ts.y + 4));
        };
        std::string ver = std::string("v") + DUX_VERSION;
        centered(tr(S::AboutLine), t.text, font_body(), kFontLarge);
        centered(ver.c_str(), t.text_faint, font_body(), kFontSmall);
        ImGui::Dummy(ImVec2(0, 10));

        ImVec2 cs = brand_credit(dl, ImVec2(0, 0), 15.0f, false);
        ImVec2 q = ImGui::GetCursorScreenPos();
        dl->AddLine(ImVec2(q.x, q.y + 8), ImVec2(q.x + (W - cs.x) * 0.5f - 14, q.y + 8), t.border);
        dl->AddLine(ImVec2(q.x + (W + cs.x) * 0.5f + 14, q.y + 8), ImVec2(q.x + W, q.y + 8), t.border);
        brand_credit(dl, ImVec2(q.x + (W - cs.x) * 0.5f, q.y), 15.0f);
        ImGui::Dummy(ImVec2(W, cs.y + 14));

        centered("\xC2\xA9 2026 stykharev production", t.text_dim, font_body(), kFontSmall);
        centered(tr(S::License), t.text_dim, font_body(), kFontSmall);
        centered(tr(S::BuiltWith), t.text_faint, font_body(), kFontSmall);
        ImGui::Dummy(ImVec2(0, 12));
        float bw = 140;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (W - bw) * 0.5f);
        if (button(tr(S::Close), ButtonKind::Primary, Icon::Close, false, ImVec2(bw, 0)) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void App::draw_toasts() {
    const Theme& t = theme();
    const double now = ImGui::GetTime();
    toasts_.erase(std::remove_if(toasts_.begin(), toasts_.end(), [&](const Toast& x) { return now - x.time > 3.5; }),
                  toasts_.end());
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    float y = vp->Pos.y + vp->Size.y - kStatusH - 16;
    for (auto it = toasts_.rbegin(); it != toasts_.rend(); ++it) {
        float age = static_cast<float>(now - it->time);
        float a = std::min(1.0f, age / 0.15f) * std::min(1.0f, (3.5f - age) / 0.4f);
        ImVec2 ts = text_size(font_body(), kFontBody, it->text.c_str());
        float w = ts.x + 52, h = 40;
        ImVec2 p(vp->Pos.x + vp->Size.x - w - 18, y - h);
        dl->AddRectFilled(ImVec2(p.x, p.y + 3), ImVec2(p.x + w, p.y + h + 3), IM_COL32(0, 0, 0, static_cast<int>(60 * a)), t.rounding);
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), with_alpha(t.panel_alt, a), t.rounding);
        dl->AddRect(p, ImVec2(p.x + w, p.y + h), with_alpha(it->error ? t.bad : t.accent, 0.8f * a), t.rounding);
        draw_icon(dl, it->error ? Icon::Warning : Icon::Info, ImVec2(p.x + 14, p.y + 12), 16,
                  with_alpha(it->error ? t.bad : t.accent2, a));
        dl->AddText(font_body(), kFontBody, ImVec2(p.x + 38, p.y + (h - ts.y) * 0.5f), with_alpha(t.text, a), it->text.c_str());
        y -= h + 8;
    }
}

}  // namespace dux::gui
