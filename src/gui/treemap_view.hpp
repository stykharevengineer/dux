#pragma once

#include <cstdint>
#include <vector>

#include "imgui.h"
#include "scanner.hpp"

namespace dux::gui {

enum class ColorMode { Folders = 0, Types = 1 };

// Nested squarified treemap of a directory, drawn with ImGui's draw list.
class TreemapView {
public:
    struct Events {
        const Node* hovered = nullptr;
        const Node* clicked = nullptr;         // single click on a node
        const Node* activated = nullptr;       // double click on a node
        const Node* context = nullptr;         // right click on a node
        bool clicked_empty = false;
    };

    // Draws `dir` into a region of `size` at the cursor. `appear` in [0,1] fades in after navigation.
    Events draw(const Node& dir, ImVec2 size, const Node* selected, int max_depth, ColorMode mode, float appear);

    // Folder-mode color for the i-th (size-ranked) child of the current directory.
    static ImU32 folder_color(std::size_t index);
    static ImU32 type_color(const Node& file);

private:
    struct Hit {
        const Node* node;
        ImVec2 min, max;
        int depth;
        std::uint64_t hidden_size;   // > 0 for "N smaller files" blocks
        std::uint64_t hidden_count;
    };

    void layout(const Node& dir, ImVec2 min, ImVec2 max, int depth, int max_depth, ImU32 family, ColorMode mode);
    void draw_block(ImVec2 min, ImVec2 max, ImU32 color, bool is_dir_frame);
    void draw_label(ImVec2 min, ImVec2 max, const char* name, std::uint64_t size, ImU32 bg, bool header);
    void draw_hidden(ImVec2 min, ImVec2 max, std::uint64_t count);
    void draw_synthetic(ImVec2 min, ImVec2 max, const Node& node);

    ImDrawList* dl_ = nullptr;
    float alpha_ = 1.0f;
    float pad_ = 2.0f;
    std::vector<Hit> hits_;
};

}  // namespace dux::gui
