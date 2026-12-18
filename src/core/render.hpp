#pragma once

#include <cstddef>
#include <ostream>

#include "scanner.hpp"

namespace dux {

struct RenderOptions {
    int max_depth = 2;          // levels below the root to show
    std::size_t top_n = 10;     // children per directory (0 = all)
    double min_percent = 0.0;   // hide entries below this share of the total
    bool color = true;
    bool ascii = false;         // plain ASCII bars and tree lines
    bool bytes = false;         // exact byte counts instead of 1.2G
    int bar_width = 20;
};

void render_tree(std::ostream& os, const Node& root, const RenderOptions& opts);
void render_json(std::ostream& os, const Node& root, const RenderOptions& opts);

}  // namespace dux
