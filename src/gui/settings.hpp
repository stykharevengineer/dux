#pragma once

#include <string>
#include <vector>

namespace dux::gui {

// Persistent user preferences, stored as key=value lines in config_dir()/settings.ini.
struct Settings {
    std::string theme = "nebula";
    std::string lang;              // "en" / "ru"; empty = system language
    int depth = 3;                 // treemap nesting depth, 1..4
    int color_mode = 0;            // 0 = by folder, 1 = by file type
    bool apparent_size = false;
    std::vector<std::string> recent;

    void add_recent(const std::string& path);
    void load();
    void save() const;
};

}  // namespace dux::gui
