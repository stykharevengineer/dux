#pragma once

#include <string>

namespace dux {

enum class Category : int {
    Image = 0,
    Video,
    Audio,
    Archive,   // archives and disk images
    Document,
    Code,
    Binary,    // executables, libraries, packages
    Other,
    Count
};

// Category of a lower-case extension as returned by extension_of().
Category category_of(const std::string& ext);

}  // namespace dux
