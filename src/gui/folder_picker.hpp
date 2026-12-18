#pragma once

#include <string>
#include <vector>

namespace dux::gui {

// Themed in-app folder browser (no GTK/Cocoa dependency).
class FolderPicker {
public:
    void open(const std::string& start_dir);
    // Call every frame. Returns true once when the user picked a folder (written to *out).
    bool draw(std::string* out);

private:
    void navigate(const std::string& dir);

    bool open_requested_ = false;
    std::string cwd_;
    std::vector<std::string> subdirs_;
    bool error_ = false;
    int selected_ = -1;
};

}  // namespace dux::gui
