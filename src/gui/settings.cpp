#include "settings.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "platform.hpp"

namespace fs = std::filesystem;

namespace dux::gui {

namespace {
fs::path settings_file() { return fs::u8path(config_dir()) / "settings.ini"; }
constexpr std::size_t kMaxRecent = 6;
}  // namespace

void Settings::add_recent(const std::string& path) {
    recent.erase(std::remove(recent.begin(), recent.end(), path), recent.end());
    recent.insert(recent.begin(), path);
    if (recent.size() > kMaxRecent) recent.resize(kMaxRecent);
}

void Settings::load() {
    std::ifstream in(settings_file());
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        try {
            if (key == "theme") theme = value;
            else if (key == "lang") lang = value;
            else if (key == "depth") depth = std::clamp(std::stoi(value), 1, 4);
            else if (key == "color_mode") color_mode = std::clamp(std::stoi(value), 0, 1);
            else if (key == "apparent_size") apparent_size = value == "1";
            else if (key == "recent" && recent.size() < kMaxRecent && !value.empty()) recent.push_back(value);
        } catch (...) {
            // ignore malformed values
        }
    }
}

void Settings::save() const {
    std::ofstream out(settings_file(), std::ios::trunc);
    out << "theme=" << theme << '\n'
        << "lang=" << lang << '\n'
        << "depth=" << depth << '\n'
        << "color_mode=" << color_mode << '\n'
        << "apparent_size=" << (apparent_size ? 1 : 0) << '\n';
    for (const auto& r : recent) out << "recent=" << r << '\n';
}

}  // namespace dux::gui
