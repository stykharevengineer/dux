#include "folder_picker.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

#include "fonts.hpp"
#include "i18n.hpp"
#include "imgui.h"
#include "platform.hpp"
#include "theme.hpp"
#include "widgets.hpp"

namespace fs = std::filesystem;

namespace dux::gui {

namespace {
const char* kPopup = "##folder_picker";

bool less_ci(const std::string& a, const std::string& b) {
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y));
    });
}
}  // namespace

void FolderPicker::open(const std::string& start_dir) {
    navigate(start_dir.empty() ? home_dir() : start_dir);
    open_requested_ = true;
}

void FolderPicker::navigate(const std::string& dir) {
    cwd_ = dir;
    subdirs_.clear();
    selected_ = -1;
    error_ = false;
    std::error_code ec;
    fs::directory_iterator it(fs::u8path(dir), fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        error_ = true;
        return;
    }
    for (fs::directory_iterator end; it != end; it.increment(ec)) {
        if (ec) break;
        std::error_code e2;
        if (it->is_directory(e2) && !it->is_symlink(e2)) subdirs_.push_back(it->path().filename().u8string());
    }
    std::sort(subdirs_.begin(), subdirs_.end(), less_ci);
}

bool FolderPicker::draw(std::string* out) {
    const Theme& t = theme();
    if (open_requested_) {
        ImGui::OpenPopup(kPopup);
        open_requested_ = false;
    }
    ImVec2 vp = ImGui::GetMainViewport()->Size;
    ImGui::SetNextWindowSize(ImVec2(std::min(820.0f, vp.x - 60), std::min(560.0f, vp.y - 60)), ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
    bool picked = false;
    if (ImGui::BeginPopupModal(kPopup, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushFont(font_bold(), kFontTitle * 0.85f);
        ImGui::TextUnformatted(tr(S::PickerTitle));
        ImGui::PopFont();
        ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - ImGui::GetFrameHeight());
        if (icon_button("close", Icon::Close, tr(S::Close))) ImGui::CloseCurrentPopup();

        // Path bar
        fs::path cur = fs::u8path(cwd_);
        bool has_parent = cur.has_parent_path() && cur.parent_path() != cur;
        ImGui::BeginDisabled(!has_parent);
        if (icon_button("up", Icon::Up, tr(S::Up))) navigate(cur.parent_path().u8string());
        ImGui::EndDisabled();
        ImGui::SameLine();
        std::string shown = ellipsize_middle(font_body(), ImGui::GetFontSize(), cwd_, ImGui::GetContentRegionAvail().x - 16);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(to_vec4(t.text_dim), "%s", shown.c_str());

        float footer = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y * 2;
        ImVec2 avail = ImGui::GetContentRegionAvail();
        float side = 190;

        // Places
        ImGui::BeginChild("places", ImVec2(side, avail.y - footer), ImGuiChildFlags_Borders);
        section_label(tr(S::Places));
        for (const auto& p : user_places()) {
            ImGui::PushID(p.path.c_str());
            if (ImGui::Selectable("##p", cwd_ == p.path, 0, ImVec2(0, 24))) navigate(p.path);
            ImVec2 mn = ImGui::GetItemRectMin();
            draw_icon(ImGui::GetWindowDrawList(), p.label == S::Home ? Icon::Home : Icon::Folder,
                      ImVec2(mn.x + 2, mn.y + 5), 14, t.accent);
            ImGui::GetWindowDrawList()->AddText(ImVec2(mn.x + 24, mn.y + 4), t.text, tr(p.label));
            ImGui::PopID();
        }
        ImGui::Spacing();
        section_label(tr(S::Volumes));
        for (const auto& v : volumes()) {
            ImGui::PushID(v.path.c_str());
            if (ImGui::Selectable("##v", cwd_ == v.path, 0, ImVec2(0, 24))) navigate(v.path);
            ImVec2 mn = ImGui::GetItemRectMin();
            draw_icon(ImGui::GetWindowDrawList(), Icon::Drive, ImVec2(mn.x + 2, mn.y + 5), 14, t.accent2);
            std::string label = ellipsize(font_body(), ImGui::GetFontSize(), v.label, side - 50);
            ImGui::GetWindowDrawList()->AddText(ImVec2(mn.x + 24, mn.y + 4), t.text, label.c_str());
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::SameLine();

        // Folder list
        ImGui::BeginChild("list", ImVec2(0, avail.y - footer), ImGuiChildFlags_Borders);
        if (error_) {
            ImGui::TextColored(to_vec4(t.bad), "%s", tr(S::CannotOpen));
        } else if (subdirs_.empty()) {
            ImGui::TextColored(to_vec4(t.text_dim), "%s", tr(S::NoSubfolders));
        }
        std::string go;
        for (int i = 0; i < static_cast<int>(subdirs_.size()); ++i) {
            const std::string& name = subdirs_[static_cast<std::size_t>(i)];
            ImGui::PushID(i);
            if (ImGui::Selectable("##d", selected_ == i, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, 24))) {
                selected_ = i;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) go = (fs::u8path(cwd_) / fs::u8path(name)).u8string();
            }
            ImVec2 mn = ImGui::GetItemRectMin();
            draw_icon(ImGui::GetWindowDrawList(), Icon::Folder, ImVec2(mn.x + 4, mn.y + 5), 14,
                      t.palette[static_cast<std::size_t>(i) % t.palette.size()]);
            ImGui::GetWindowDrawList()->AddText(ImVec2(mn.x + 26, mn.y + 4), t.text, name.c_str());
            ImGui::PopID();
        }
        if (!go.empty()) navigate(go);
        ImGui::EndChild();

        // Footer
        ImGui::Spacing();
        std::string target = cwd_;
        if (selected_ >= 0) target = (fs::u8path(cwd_) / fs::u8path(subdirs_[static_cast<std::size_t>(selected_)])).u8string();
        float bw = ImGui::CalcTextSize(tr(S::ScanThis)).x + 80;
        float cw = ImGui::CalcTextSize(tr(S::Cancel)).x + 40;
        std::string tgt = ellipsize_middle(font_body(), ImGui::GetFontSize(), target,
                                           ImGui::GetContentRegionAvail().x - bw - cw - 30);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(to_vec4(t.text_dim), "%s", tgt.c_str());
        ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - bw - cw - 8);
        if (button(tr(S::Cancel), ButtonKind::Ghost, Icon::Close, false, ImVec2(cw, 0))) ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (button(tr(S::ScanThis), ButtonKind::Primary, Icon::Play, true, ImVec2(bw, 0)) ||
            ImGui::IsKeyPressed(ImGuiKey_Enter)) {
            *out = target;
            picked = true;
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    return picked;
}

}  // namespace dux::gui
