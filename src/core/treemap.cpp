#include "treemap.hpp"

#include <algorithm>
#include <limits>
#include <numeric>

namespace dux {

namespace {

// Worst aspect ratio of a row with total area `sum`, largest item `big`,
// smallest item `small`, laid along a side of length `side`.
double worst_ratio(double sum, double big, double small, double side) {
    double s2 = side * side, sum2 = sum * sum;
    return std::max(s2 * big / sum2, sum2 / (s2 * small));
}

}  // namespace

std::vector<Rect> squarify(const std::vector<double>& values, Rect bounds) {
    const std::size_t n = values.size();
    std::vector<Rect> out(n, Rect{bounds.x, bounds.y, 0, 0});
    if (n == 0 || bounds.w <= 0 || bounds.h <= 0) return out;

    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return values[a] > values[b]; });

    double total = 0;
    for (double v : values)
        if (v > 0) total += v;
    if (total <= 0) return out;

    const double scale = static_cast<double>(bounds.w) * bounds.h / total;
    double x = bounds.x, y = bounds.y, w = bounds.w, h = bounds.h;

    std::size_t i = 0;
    while (i < n && values[order[i]] > 0) {
        const double side = std::min(w, h);
        double sum = 0, prev = std::numeric_limits<double>::infinity();
        std::size_t j = i;
        while (j < n && values[order[j]] > 0) {
            double a = values[order[j]] * scale;
            double cand = worst_ratio(sum + a, values[order[i]] * scale, a, side);
            if (j > i && cand > prev) break;
            prev = cand;
            sum += a;
            ++j;
        }
        const bool last_row = j >= n || values[order[j]] <= 0;

        if (w >= h) {  // vertical strip on the left
            double cw = last_row ? w : sum / h;
            double cy = y;
            for (std::size_t k = i; k < j; ++k) {
                double ch = (k + 1 == j) ? (y + h - cy) : values[order[k]] * scale / cw;
                out[order[k]] = Rect{static_cast<float>(x), static_cast<float>(cy), static_cast<float>(cw),
                                     static_cast<float>(ch)};
                cy += ch;
            }
            x += cw;
            w = std::max(0.0, w - cw);
        } else {  // horizontal strip on top
            double rh = last_row ? h : sum / w;
            double cx = x;
            for (std::size_t k = i; k < j; ++k) {
                double cw = (k + 1 == j) ? (x + w - cx) : values[order[k]] * scale / rh;
                out[order[k]] = Rect{static_cast<float>(cx), static_cast<float>(y), static_cast<float>(cw),
                                     static_cast<float>(rh)};
                cx += cw;
            }
            y += rh;
            h = std::max(0.0, h - rh);
        }
        i = j;
    }
    return out;
}

}  // namespace dux
