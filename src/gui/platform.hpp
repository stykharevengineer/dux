#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "i18n.hpp"

namespace dux::gui {

// All strings here are UTF-8 on every platform.

std::string home_dir();
std::string config_dir();          // created on first call
Lang system_language();

struct Place {
    S label;                       // translated label
    std::string path;
};
std::vector<Place> user_places();  // Home, Desktop, Documents, ... (only existing ones)

struct Volume {
    std::string label;             // "/", "C:", "Macintosh HD", "USB"
    std::string path;
};
std::vector<Volume> volumes();

struct SpaceInfo {
    bool ok = false;
    std::uint64_t capacity = 0;
    std::uint64_t free = 0;        // available to the user
    std::uint64_t used = 0;        // capacity minus all free blocks
};
SpaceInfo disk_space(const std::string& path);

// True for "/", "C:\" and other mount points: a scan there covers a whole volume.
bool is_volume_root(const std::string& path);

// macOS: opens System Settings > Privacy & Security > Full Disk Access.
bool has_privacy_settings();
void open_privacy_settings();

void reveal_in_file_manager(const std::string& path, bool is_dir);
void open_with_default_app(const std::string& path);

// Command line arguments as UTF-8 (on Windows argv is not UTF-8).
std::vector<std::string> utf8_args(int argc, char** argv);

}  // namespace dux::gui
