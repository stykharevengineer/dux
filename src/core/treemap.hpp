#pragma once

#include <vector>

namespace dux {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
};

// Squarified treemap layout (Bruls, Huizing & van Wijk, 2000).
// Returns one rectangle per input value, in input order. Rectangles tile `bounds`
// with areas proportional to the values; zero or negative values get empty rects.
std::vector<Rect> squarify(const std::vector<double>& values, Rect bounds);

}  // namespace dux
