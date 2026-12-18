#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "folder_picker.hpp"
#include "imgui.h"
#include "platform.hpp"
#include "scanner.hpp"
#include "settings.hpp"
#include "treemap_view.hpp"

struct GLFWwindow;

namespace dux::gui {

class App {
public:
    App(GLFWwindow* window, float dpi_scale);
    ~App();

    void frame();                         // builds the whole UI for one frame
    bool animating() const;               // true while something moves on screen
    void set_dpi_scale(float scale);
    void start_scan(const std::string& path);
    void on_drop(const std::string& path);

private:
    enum class Screen { Welcome, Scanning, Results };
    enum class SortBy { Size, Name, Files };

    struct Toast {
        std::string text;
        double time;
        bool error;
    };

    void apply_theme();
    void apply_lang();

    void draw_welcome(ImVec2 origin, ImVec2 size);
    void draw_scanning(ImVec2 origin, ImVec2 size);
    void draw_results(ImVec2 origin, ImVec2 size);

    void draw_top_bar(ImVec2 origin, float width, float height);
    void draw_breadcrumb(float max_width);
    void draw_side_panel(float height);
    void draw_contents_tab();
    void draw_largest_tab();
    void draw_types_tab();
    void draw_map_panel(float height);
    void draw_status_bar(ImVec2 origin, float width, float height);

    void draw_settings_popup();
    void draw_about();
    void draw_context_menu();
    void draw_toasts();

    void poll_scan();
    void finish_scan();
    void navigate(const Node* dir);
    void go_up();
    void rebuild_rows();
    void open_context(const Node* node);
    void toast(const std::string& text, bool error = false);
    void handle_shortcuts();
    void update_title();
    std::string relative_location(const Node* dir) const;

    GLFWwindow* window_;
    float dpi_;
    Settings settings_;
    Screen screen_ = Screen::Welcome;
    FolderPicker picker_;
    TreemapView treemap_;

    std::thread worker_;
    std::atomic<bool> cancel_{false};
    std::atomic<bool> done_{false};
    std::unique_ptr<ScanProgress> progress_;
    std::mutex result_mu_;
    ScanResult result_;
    std::string error_;
    std::string scan_path_;
    std::string restore_path_;            // folder to reopen after a rescan
    double scan_started_ = 0;

    std::unique_ptr<Node> root_;
    Node* hidden_node_ = nullptr;         // "Hidden & system space" block, if any
    ScanStats stats_;
    std::vector<TypeStat> types_;
    std::vector<const Node*> largest_;
    SpaceInfo space_;
    const Node* current_ = nullptr;
    const Node* selected_ = nullptr;
    const Node* list_hover_ = nullptr;
    const Node* ctx_node_ = nullptr;
    bool ctx_request_ = false;
    double nav_time_ = -10;

    std::vector<std::size_t> rows_;       // indices into current_->children
    SortBy sort_by_ = SortBy::Size;
    bool sort_desc_ = true;
    bool rows_dirty_ = true;
    bool scroll_to_selected_ = false;

    char path_buf_[2048] = {};
    std::vector<Place> places_;
    std::vector<Volume> volumes_;
    std::vector<SpaceInfo> volume_space_;
    float welcome_card_h_ = 300.0f;

    bool about_request_ = false;
    bool about_open_ = false;            // the About dialog animates its logo
    float bg_clock_ = 0.0f;              // advances only while animating, so idle frames don't jump
    bool settings_request_ = false;
    ImVec2 settings_anchor_{0, 0};
    std::vector<Toast> toasts_;
};

}  // namespace dux::gui
