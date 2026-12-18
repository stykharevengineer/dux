#include "render.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "util.hpp"

namespace dux {

namespace {

const char* const RESET = "\033[0m";
const char* const DIM = "\033[2m";
const char* const DIR_COLOR = "\033[1;34m";

const char* size_color(std::uint64_t bytes) {
    if (bytes >= (1ULL << 30)) return "\033[1;31m";  // >= 1G  red
    if (bytes >= (1ULL << 20)) return "\033[33m";    // >= 1M  yellow
    return "\033[32m";                               // green
}

struct Selection {
    std::vector<const Node*> shown;
    std::uint64_t rest_size = 0;
    std::uint64_t rest_count = 0;  // entries (dirs + files) not shown
};

double percent(std::uint64_t part, std::uint64_t total) {
    return total ? 100.0 * static_cast<double>(part) / static_cast<double>(total) : 0.0;
}

// Picks the children to display: largest first, limited by top_n and min_percent.
Selection select_children(const Node& n, const RenderOptions& o, std::uint64_t total) {
    std::vector<const Node*> all;
    all.reserve(n.children.size());
    for (const auto& c : n.children) all.push_back(c.get());
    std::sort(all.begin(), all.end(), [](const Node* a, const Node* b) {
        return a->size != b->size ? a->size > b->size : a->name < b->name;
    });
    Selection s;
    s.rest_size = n.hidden_size;
    s.rest_count = n.hidden_count;
    for (const Node* c : all) {
        bool fits = (o.top_n == 0 || s.shown.size() < o.top_n) && percent(c->size, total) >= o.min_percent;
        if (fits) {
            s.shown.push_back(c);
        } else {
            s.rest_size += c->size;
            s.rest_count += c->is_dir ? 1 : c->file_count;
        }
    }
    return s;
}

class TreePrinter {
public:
    TreePrinter(std::ostream& os, const RenderOptions& o, std::uint64_t total)
        : os_(os), o_(o), total_(total) {
        if (o.ascii) {
            full_ = "#"; empty_ = "."; tee_ = "|- "; elbow_ = "`- "; pipe_ = "|  "; more_ = "...";
        } else {
            full_ = "\u2588"; empty_ = "\u2591"; tee_ = "\u251c\u2500 "; elbow_ = "\u2514\u2500 ";
            pipe_ = "\u2502  "; more_ = "\u2026";
        }
    }

    void print(const Node& n, const std::string& prefix, bool last, int depth) {
        std::string branch = depth == 0 ? "" : prefix + (last ? elbow_ : tee_);
        std::string label = n.name;
        if (n.is_dir && depth > 0) label += "/";
        line(n.size, branch, label, n.is_dir ? DIR_COLOR : nullptr);

        if (!n.is_dir || depth >= o_.max_depth) return;
        Selection sel = select_children(n, o_, total_);
        std::string child_prefix = depth == 0 ? "" : prefix + (last ? "   " : pipe_);
        bool has_rest = sel.rest_count > 0;
        for (std::size_t i = 0; i < sel.shown.size(); ++i)
            print(*sel.shown[i], child_prefix, i + 1 == sel.shown.size() && !has_rest, depth + 1);
        if (has_rest) {
            std::string label = more_ + std::string(" ") + with_commas(sel.rest_count) + " more";
            line(sel.rest_size, child_prefix + elbow_, label, DIM);
        }
    }

private:
    std::ostream& os_;
    const RenderOptions& o_;
    std::uint64_t total_;
    std::string full_, empty_, tee_, elbow_, pipe_, more_;

    std::string paint(const std::string& s, const char* c) const {
        return (o_.color && c) ? std::string(c) + s + RESET : s;
    }

    void line(std::uint64_t size, const std::string& branch, const std::string& label, const char* label_color) {
        std::string sz = o_.bytes ? with_commas(size) : human_size(size);
        int width = o_.bytes ? 15 : 6;
        if (static_cast<int>(sz.size()) < width) sz.insert(0, static_cast<std::size_t>(width) - sz.size(), ' ');

        double pct = percent(size, total_);
        char pbuf[16];
        std::snprintf(pbuf, sizeof pbuf, "%3.0f%%", pct);

        int filled = static_cast<int>(std::lround(pct * o_.bar_width / 100.0));
        filled = std::clamp(filled, 0, o_.bar_width);
        std::string bar;
        for (int i = 0; i < filled; ++i) bar += full_;
        std::string rest;
        for (int i = filled; i < o_.bar_width; ++i) rest += empty_;

        os_ << paint(sz, size_color(size)) << ' ' << pbuf << ' '
            << paint(bar, "\033[36m") << paint(rest, DIM) << ' '
            << paint(branch, DIM) << paint(label, label_color) << '\n';
    }
};

void json_node(std::ostream& os, const Node& n, const RenderOptions& o, std::uint64_t total, int depth) {
    os << "{\"name\":\"" << json_escape(n.name) << "\",\"type\":\"" << (n.is_dir ? "dir" : "file")
       << "\",\"size\":" << n.size << ",\"files\":" << n.file_count;
    if (n.is_dir && depth < o.max_depth) {
        Selection sel = select_children(n, o, total);
        os << ",\"children\":[";
        for (std::size_t i = 0; i < sel.shown.size(); ++i) {
            if (i) os << ',';
            json_node(os, *sel.shown[i], o, total, depth + 1);
        }
        os << ']';
        if (sel.rest_count)
            os << ",\"other\":{\"entries\":" << sel.rest_count << ",\"size\":" << sel.rest_size << '}';
    }
    os << '}';
}

}  // namespace

void render_tree(std::ostream& os, const Node& root, const RenderOptions& opts) {
    TreePrinter p(os, opts, root.size);
    p.print(root, "", true, 0);
}

void render_json(std::ostream& os, const Node& root, const RenderOptions& opts) {
    json_node(os, root, opts, root.size, 0);
}

}  // namespace dux
