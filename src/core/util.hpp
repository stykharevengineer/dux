#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace dux {

// Shell-style glob: '*' matches any run of characters, '?' matches one.
bool glob_match(std::string_view pattern, std::string_view text);

// 1536 -> "1.5K", 3221225472 -> "3.0G" (binary units).
std::string human_size(std::uint64_t bytes);

// 1234567 -> "1,234,567"
std::string with_commas(std::uint64_t n);

// Escapes a string for use inside JSON double quotes.
std::string json_escape(std::string_view s);

}  // namespace dux
