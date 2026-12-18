#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "render.hpp"
#include "scanner.hpp"
#include "util.hpp"

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#define isatty _isatty
#define fileno _fileno
#else
#include <unistd.h>
#endif

#ifndef DUX_VERSION
#define DUX_VERSION "dev"
#endif

namespace {

const char* const USAGE = R"(dux - fast disk usage analyzer

Usage: dux [OPTIONS] [PATH...]

Options:
  -d, --depth N          levels of the tree to show (default: 2)
  -n, --top N            entries shown per directory, 0 = all (default: 10)
  -m, --min-percent P    hide entries smaller than P% of the total
  -a, --apparent         use file length instead of disk usage
  -x, --one-file-system  do not cross filesystem boundaries
  -e, --exclude GLOB     skip entries whose name matches GLOB (repeatable)
  -j, --threads N        worker threads (default: number of CPUs)
  -b, --bytes            print exact byte counts
  -w, --bar-width N      width of the usage bar (default: 20)
      --json             print JSON instead of a tree
      --ascii            use ASCII characters only
      --no-color         disable colors (also honored: NO_COLOR env var)
  -h, --help             show this help
  -V, --version          show version
)";

[[noreturn]] void die(const std::string& msg) {
    std::cerr << "dux: " << msg << "\nTry 'dux --help'.\n";
    std::exit(2);
}

long parse_num(const std::string& opt, const char* value, long min) {
    if (!value) die("option " + opt + " requires a value");
    char* end = nullptr;
    long v = std::strtol(value, &end, 10);
    if (*value == 0 || *end != 0 || v < min) die("invalid value for " + opt + ": '" + value + "'");
    return v;
}

double parse_double(const std::string& opt, const char* value) {
    if (!value) die("option " + opt + " requires a value");
    char* end = nullptr;
    double v = std::strtod(value, &end);
    if (*value == 0 || *end != 0 || v < 0 || v > 100) die("invalid value for " + opt + ": '" + value + "'");
    return v;
}

void setup_console(bool& color) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (color && GetConsoleMode(h, &mode))
        color = SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
#else
    (void)color;
#endif
}

}  // namespace

int main(int argc, char** argv) {
    dux::ScanOptions scan_opts;
    dux::RenderOptions render_opts;
    bool json = false;
    bool no_color = std::getenv("NO_COLOR") != nullptr;
    std::vector<std::string> paths;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        const char* next = i + 1 < argc ? argv[i + 1] : nullptr;
        // Support --opt=value
        std::string inline_val;
        bool has_inline = false;
        if (a.rfind("--", 0) == 0) {
            auto eq = a.find('=');
            if (eq != std::string::npos) {
                inline_val = a.substr(eq + 1);
                a = a.substr(0, eq);
                has_inline = true;
            }
        } else if (a.size() > 2 && a[0] == '-' && std::strchr("dnmejw", a[1])) {
            // Support -j4, -d3 ...
            inline_val = a.substr(2);
            a = a.substr(0, 2);
            has_inline = true;
        }
        auto value = [&]() -> const char* {
            if (has_inline) return inline_val.c_str();
            ++i;
            return next;
        };

        if (a == "-h" || a == "--help") {
            std::cout << USAGE;
            return 0;
        } else if (a == "-V" || a == "--version") {
            std::cout << "dux " << DUX_VERSION << '\n';
            return 0;
        } else if (a == "-d" || a == "--depth") {
            render_opts.max_depth = static_cast<int>(parse_num(a, value(), 0));
        } else if (a == "-n" || a == "--top") {
            render_opts.top_n = static_cast<std::size_t>(parse_num(a, value(), 0));
        } else if (a == "-m" || a == "--min-percent") {
            render_opts.min_percent = parse_double(a, value());
        } else if (a == "-a" || a == "--apparent") {
            scan_opts.apparent_size = true;
        } else if (a == "-x" || a == "--one-file-system") {
            scan_opts.one_file_system = true;
        } else if (a == "-e" || a == "--exclude") {
            const char* v = value();
            if (!v) die("option " + a + " requires a value");
            scan_opts.excludes.emplace_back(v);
        } else if (a == "-j" || a == "--threads") {
            scan_opts.threads = static_cast<unsigned>(parse_num(a, value(), 1));
        } else if (a == "-b" || a == "--bytes") {
            render_opts.bytes = true;
        } else if (a == "-w" || a == "--bar-width") {
            render_opts.bar_width = static_cast<int>(parse_num(a, value(), 0));
        } else if (a == "--json") {
            json = true;
        } else if (a == "--ascii") {
            render_opts.ascii = true;
        } else if (a == "--no-color") {
            no_color = true;
        } else if (a == "--") {
            for (++i; i < argc; ++i) paths.emplace_back(argv[i]);
        } else if (a.size() > 1 && a[0] == '-') {
            die("unknown option '" + a + "'");
        } else {
            paths.push_back(a);
        }
    }
    if (paths.empty()) paths.emplace_back(".");

    render_opts.color = !json && !no_color && isatty(fileno(stdout));
    setup_console(render_opts.color);
    // Files beyond top_n can never be displayed, so don't keep them in memory.
    scan_opts.keep_files = render_opts.top_n;

    int exit_code = 0;
    if (json && paths.size() > 1) std::cout << '[';
    for (std::size_t i = 0; i < paths.size(); ++i) {
        try {
            dux::ScanResult r = dux::scan(paths[i], scan_opts);
            if (json) {
                if (i && paths.size() > 1) std::cout << ',';
                dux::render_json(std::cout, *r.root, render_opts);
            } else {
                if (i) std::cout << '\n';
                dux::render_tree(std::cout, *r.root, render_opts);
                char secs[32];
                std::snprintf(secs, sizeof secs, "%.2fs", r.stats.seconds);
                std::string footer = dux::with_commas(r.stats.files) + " files, " +
                                     dux::with_commas(r.stats.dirs) + " dirs in " + secs;
                std::cout << (render_opts.color ? "\033[2m" : "") << footer
                          << (render_opts.color ? "\033[0m" : "") << '\n';
            }
            if (r.stats.errors) {
                std::cerr << "dux: " << dux::with_commas(r.stats.errors) << " entries in '" << paths[i]
                          << "' could not be read (permission denied?)\n";
                exit_code = 1;
            }
        } catch (const std::exception& e) {
            std::cerr << "dux: " << e.what() << '\n';
            exit_code = 1;
        }
    }
    if (json) std::cout << (paths.size() > 1 ? "]\n" : "\n");
    return exit_code;
}
