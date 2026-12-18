#include "platform.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <system_error>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#else
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace fs = std::filesystem;

namespace dux::gui {

namespace {

bool is_dir(const std::string& p) {
    std::error_code ec;
    return fs::is_directory(fs::u8path(p), ec);
}

#ifdef _WIN32
std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::string known_folder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::string out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) out = narrow(p);
    CoTaskMemFree(p);
    return out;
}
#else
// Starts a program without a shell (no quoting issues) and reaps it in the background.
void spawn(const std::vector<std::string>& argv) {
    std::vector<char*> args;
    for (const auto& a : argv) args.push_back(const_cast<char*>(a.c_str()));
    args.push_back(nullptr);
    pid_t pid = 0;
    if (posix_spawnp(&pid, args[0], nullptr, nullptr, args.data(), environ) == 0) {
        std::thread([pid] {
            int status = 0;
            waitpid(pid, &status, 0);
        }).detach();
    }
}

std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? v : "";
}

// Reads XDG user dirs (~/.config/user-dirs.dirs) so localized names like "Загрузки" work.
std::string xdg_user_dir(const char* key, const char* fallback) {
    std::string home = home_dir();
    std::string cfg = env("XDG_CONFIG_HOME");
    if (cfg.empty()) cfg = home + "/.config";
    if (FILE* f = std::fopen((cfg + "/user-dirs.dirs").c_str(), "r")) {
        char line[1024];
        std::string prefix = std::string(key) + "=\"";
        while (std::fgets(line, sizeof line, f)) {
            std::string l(line);
            if (l.rfind(prefix, 0) != 0) continue;
            std::string v = l.substr(prefix.size());
            auto q = v.find('"');
            if (q != std::string::npos) v = v.substr(0, q);
            if (v.rfind("$HOME", 0) == 0) v = home + v.substr(5);
            std::fclose(f);
            return v;
        }
        std::fclose(f);
    }
    return home + "/" + fallback;
}
#endif

}  // namespace

std::string home_dir() {
#ifdef _WIN32
    std::string h = known_folder(FOLDERID_Profile);
    if (!h.empty()) return h;
    if (const wchar_t* p = _wgetenv(L"USERPROFILE")) return narrow(p);
    return "C:\\";
#else
    std::string h = env("HOME");
    return h.empty() ? "/" : h;
#endif
}

std::string config_dir() {
    static std::string dir = [] {
        fs::path p;
#ifdef _WIN32
        std::string appdata = known_folder(FOLDERID_RoamingAppData);
        p = fs::u8path(appdata.empty() ? home_dir() : appdata) / "dux";
#elif defined(__APPLE__)
        p = fs::u8path(home_dir()) / "Library" / "Application Support" / "dux";
#else
        std::string xdg = env("XDG_CONFIG_HOME");
        p = xdg.empty() ? fs::u8path(home_dir()) / ".config" / "dux" : fs::u8path(xdg) / "dux";
#endif
        std::error_code ec;
        fs::create_directories(p, ec);
        return p.u8string();
    }();
    return dir;
}

Lang system_language() {
#ifdef _WIN32
    LANGID id = GetUserDefaultUILanguage();
    return PRIMARYLANGID(id) == LANG_RUSSIAN ? Lang::Ru : Lang::En;
#else
    for (const char* var : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        std::string v = env(var);
        if (v.empty()) continue;
        return v.rfind("ru", 0) == 0 ? Lang::Ru : Lang::En;
    }
    return Lang::En;
#endif
}

std::vector<Place> user_places() {
    std::vector<Place> out;
    auto add = [&](S label, const std::string& path) {
        if (!path.empty() && is_dir(path)) out.push_back({label, path});
    };
    add(S::Home, home_dir());
#ifdef _WIN32
    add(S::Desktop, known_folder(FOLDERID_Desktop));
    add(S::Documents, known_folder(FOLDERID_Documents));
    add(S::Downloads, known_folder(FOLDERID_Downloads));
    add(S::Pictures, known_folder(FOLDERID_Pictures));
    add(S::Videos, known_folder(FOLDERID_Videos));
#elif defined(__APPLE__)
    std::string h = home_dir();
    add(S::Desktop, h + "/Desktop");
    add(S::Documents, h + "/Documents");
    add(S::Downloads, h + "/Downloads");
    add(S::Pictures, h + "/Pictures");
    add(S::Videos, h + "/Movies");
#else
    add(S::Desktop, xdg_user_dir("XDG_DESKTOP_DIR", "Desktop"));
    add(S::Documents, xdg_user_dir("XDG_DOCUMENTS_DIR", "Documents"));
    add(S::Downloads, xdg_user_dir("XDG_DOWNLOAD_DIR", "Downloads"));
    add(S::Pictures, xdg_user_dir("XDG_PICTURES_DIR", "Pictures"));
    add(S::Videos, xdg_user_dir("XDG_VIDEOS_DIR", "Videos"));
#endif
    // Desktop == Home on some minimal setups; drop duplicates.
    for (std::size_t i = 1; i < out.size(); ++i)
        if (out[i].path == out[0].path) out.erase(out.begin() + static_cast<std::ptrdiff_t>(i--));
    return out;
}

std::vector<Volume> volumes() {
    std::vector<Volume> out;
#ifdef _WIN32
    DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (!(mask & (1u << i))) continue;
        std::string root = std::string(1, static_cast<char>('A' + i)) + ":\\";
        UINT type = GetDriveTypeA(root.c_str());
        if (type == DRIVE_FIXED || type == DRIVE_REMOVABLE || type == DRIVE_REMOTE)
            out.push_back({root.substr(0, 2), root});
    }
#else
    out.push_back({"/", "/"});
    auto add_children = [&](const std::string& parent) {
        std::error_code ec;
        for (fs::directory_iterator it(fs::u8path(parent), ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            if (!it->is_directory(e2) || it->is_symlink(e2)) continue;
            out.push_back({it->path().filename().u8string(), it->path().u8string()});
        }
    };
#ifdef __APPLE__
    add_children("/Volumes");
#else
    std::string user = env("USER");
    if (!user.empty()) {
        add_children("/media/" + user);
        add_children("/run/media/" + user);
    }
    add_children("/mnt");
#endif
    // Keep only real mount points: different capacity than "/" or explicitly mounted.
    if (out.size() > 1) {
        auto root = disk_space("/");
        std::vector<Volume> filtered{out[0]};
        for (std::size_t i = 1; i < out.size(); ++i) {
            auto s = disk_space(out[i].path);
            if (s.ok && s.capacity > 0 && (s.capacity != root.capacity || s.free != root.free))
                filtered.push_back(out[i]);
        }
        out.swap(filtered);
    }
#endif
    return out;
}

SpaceInfo disk_space(const std::string& path) {
    SpaceInfo info;
    std::error_code ec;
    auto s = fs::space(fs::u8path(path), ec);
    // Mounted disk images (e.g. an app installer .dmg on macOS) can report garbage such as
    // more free space than capacity. Treat anything inconsistent as unknown.
    const auto unknown = static_cast<std::uintmax_t>(-1);
    if (ec || s.capacity == 0 || s.capacity == unknown || s.available == unknown || s.available > s.capacity ||
        s.free > s.capacity)
        return info;
    info.ok = true;
    info.capacity = s.capacity;
    info.free = s.available;
    info.used = s.capacity - s.free;
    return info;
}

bool is_volume_root(const std::string& path) {
    fs::path p = fs::u8path(path);
    if (p == p.root_path()) return true;
#ifdef _WIN32
    return false;
#else
    struct stat self, parent;
    if (::stat(p.c_str(), &self) != 0 || ::stat((p / "..").c_str(), &parent) != 0) return false;
    return self.st_dev != parent.st_dev;
#endif
}

bool has_privacy_settings() {
#ifdef __APPLE__
    return true;
#else
    return false;
#endif
}

void open_privacy_settings() {
#ifdef __APPLE__
    spawn({"open", "x-apple.systempreferences:com.apple.preference.security?Privacy_AllFiles"});
#endif
}

void reveal_in_file_manager(const std::string& path, bool dir) {
#ifdef _WIN32
    if (dir) {
        ShellExecuteW(nullptr, L"open", widen(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } else {
        std::wstring args = L"/select,\"" + widen(path) + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    }
#elif defined(__APPLE__)
    if (dir)
        spawn({"open", path});
    else
        spawn({"open", "-R", path});
#else
    spawn({"xdg-open", dir ? path : fs::u8path(path).parent_path().u8string()});
#endif
}

void open_with_default_app(const std::string& path) {
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", widen(path).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
    spawn({"open", path});
#else
    spawn({"xdg-open", path});
#endif
}

std::vector<std::string> utf8_args(int argc, char** argv) {
    std::vector<std::string> out;
#ifdef _WIN32
    (void)argc;
    (void)argv;
    int n = 0;
    LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n);
    for (int i = 0; i < n; ++i) out.push_back(narrow(w[i]));
    LocalFree(w);
#else
    for (int i = 0; i < argc; ++i) out.emplace_back(argv[i]);
#endif
    return out;
}

}  // namespace dux::gui
