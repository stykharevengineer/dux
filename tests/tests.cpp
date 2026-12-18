// Minimal self-contained test runner (no external dependencies).
#include <atomic>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "filetypes.hpp"
#include "render.hpp"
#include "scanner.hpp"
#include "treemap.hpp"
#include "util.hpp"

namespace fs = std::filesystem;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                                  \
    do {                                                                             \
        ++checks;                                                                    \
        if (!(cond)) {                                                               \
            ++failures;                                                              \
            std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond "\n"; \
        }                                                                            \
    } while (0)

static void write_file(const fs::path& p, std::size_t bytes) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary);
    std::string data(bytes, 'x');
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
}

static const dux::Node* child(const dux::Node& n, const std::string& name) {
    for (const auto& c : n.children)
        if (c->name == name) return c.get();
    return nullptr;
}

struct TempDir {
    fs::path path;
    TempDir() {
        auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::temp_directory_path() / ("dux_test_" + std::to_string(stamp));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

static void test_util() {
    CHECK(dux::glob_match("*.log", "app.log"));
    CHECK(!dux::glob_match("*.log", "app.txt"));
    CHECK(dux::glob_match("node_modules", "node_modules"));
    CHECK(dux::glob_match("a?c*", "abcdef"));
    CHECK(!dux::glob_match("a?c", "ac"));
    CHECK(dux::glob_match("*", ""));

    CHECK(dux::human_size(0) == "0B");
    CHECK(dux::human_size(1023) == "1023B");
    CHECK(dux::human_size(1536) == "1.5K");
    CHECK(dux::human_size(50ULL << 20) == "50M");
    CHECK(dux::human_size(3ULL << 30) == "3.0G");

    CHECK(dux::with_commas(0) == "0");
    CHECK(dux::with_commas(1234567) == "1,234,567");
    CHECK(dux::json_escape("a\"b\\c\n") == "a\\\"b\\\\c\\n");
}

static void test_scan() {
    TempDir t;
    write_file(t.path / "a.bin", 1000);
    write_file(t.path / "sub" / "b.bin", 3000);
    write_file(t.path / "sub" / "deep" / "c.bin", 5000);
    write_file(t.path / "skip.log", 7000);

    dux::ScanOptions o;
    o.apparent_size = true;
    o.threads = 3;
    o.excludes = {"*.log"};
    auto r = dux::scan(t.path, o);
    const dux::Node& root = *r.root;

    CHECK(root.is_dir);
    CHECK(r.stats.files == 3);
    CHECK(r.stats.dirs == 3);  // root, sub, deep
    CHECK(r.stats.errors == 0);
    CHECK(root.file_count == 3);
    CHECK(child(root, "skip.log") == nullptr);

    const dux::Node* sub = child(root, "sub");
    CHECK(sub && sub->is_dir);
    if (sub) {
        CHECK(sub->file_count == 2);
        CHECK(sub->size >= 8000);
        const dux::Node* deep = child(*sub, "deep");
        CHECK(deep && deep->size >= 5000);
    }
    CHECK(root.size >= 9000);
    CHECK(root.size < 9000 + 3 * 65536);  // only directory entries on top
}

static void test_keep_files() {
    TempDir t;
    for (int i = 1; i <= 20; ++i) write_file(t.path / ("f" + std::to_string(i)), static_cast<std::size_t>(i) * 100);

    dux::ScanOptions o;
    o.apparent_size = true;
    o.keep_files = 5;
    auto r = dux::scan(t.path, o);
    const dux::Node& root = *r.root;

    CHECK(root.children.size() == 5);
    CHECK(root.hidden_count == 15);
    CHECK(root.file_count == 20);
    CHECK(child(root, "f20") != nullptr);  // largest kept
    CHECK(child(root, "f1") == nullptr);   // smallest dropped
    std::uint64_t expected = 0;
    for (int i = 1; i <= 15; ++i) expected += static_cast<std::uint64_t>(i) * 100;
    CHECK(root.hidden_size == expected);
}

static void test_single_file_and_missing() {
    TempDir t;
    write_file(t.path / "only.txt", 42);
    dux::ScanOptions o;
    o.apparent_size = true;
    auto r = dux::scan(t.path / "only.txt", o);
    CHECK(!r.root->is_dir);
    CHECK(r.root->size == 42);

    bool threw = false;
    try {
        dux::scan(t.path / "does-not-exist", o);
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
}

#ifndef _WIN32
static void test_hardlinks() {
    TempDir t;
    write_file(t.path / "orig", 4096);
    std::error_code ec;
    fs::create_hard_link(t.path / "orig", t.path / "link", ec);
    if (ec) return;  // filesystem without hard links
    dux::ScanOptions o;
    o.apparent_size = true;
    auto r = dux::scan(t.path, o);
    CHECK(r.stats.files == 1);  // second link not counted twice
}
#endif

static void test_render() {
    TempDir t;
    write_file(t.path / "big" / "x", 9000);
    write_file(t.path / "small", 1000);
    for (int i = 0; i < 5; ++i) write_file(t.path / ("tiny" + std::to_string(i)), 10);

    dux::ScanOptions so;
    so.apparent_size = true;
    auto r = dux::scan(t.path, so);

    dux::RenderOptions ro;
    ro.color = false;
    ro.ascii = true;
    ro.top_n = 2;
    std::ostringstream out;
    dux::render_tree(out, *r.root, ro);
    std::string s = out.str();
    CHECK(s.find("big/") != std::string::npos);
    CHECK(s.find("small") != std::string::npos);
    CHECK(s.find("5 more") != std::string::npos);
    CHECK(s.find("\033[") == std::string::npos);  // no colors

    std::ostringstream js;
    dux::render_json(js, *r.root, ro);
    std::string j = js.str();
    CHECK(j.front() == '{' && j.back() == '}');
    CHECK(j.find("\"name\":\"big\"") != std::string::npos);
    CHECK(j.find("\"other\":{\"entries\":5") != std::string::npos);
}

static void test_treemap() {
    using dux::Rect;
    std::vector<double> v = {6, 6, 4, 3, 2, 2, 1, 0};
    Rect b{10, 20, 600, 400};
    auto rects = dux::squarify(v, b);
    CHECK(rects.size() == v.size());
    double area = 0;
    for (std::size_t i = 0; i < v.size(); ++i) {
        const Rect& r = rects[i];
        area += static_cast<double>(r.w) * r.h;
        CHECK(r.x >= b.x - 0.01f && r.y >= b.y - 0.01f);
        CHECK(r.x + r.w <= b.x + b.w + 0.01f && r.y + r.h <= b.y + b.h + 0.01f);
        double expected = v[i] / 24.0 * b.w * b.h;
        CHECK(std::abs(static_cast<double>(r.w) * r.h - expected) < 1.0);
    }
    CHECK(std::abs(area - static_cast<double>(b.w) * b.h) < 1.0);
    CHECK(rects.back().w * rects.back().h == 0);  // zero value -> empty
    // no overlaps
    bool overlap = false;
    for (std::size_t i = 0; i < v.size(); ++i)
        for (std::size_t j = i + 1; j < v.size(); ++j) {
            const Rect &a = rects[i], &c = rects[j];
            float ox = std::min(a.x + a.w, c.x + c.w) - std::max(a.x, c.x);
            float oy = std::min(a.y + a.h, c.y + c.h) - std::max(a.y, c.y);
            if (ox > 0.01f && oy > 0.01f) overlap = true;
        }
    CHECK(!overlap);
    // unsorted input keeps order
    auto r2 = dux::squarify({1, 9}, Rect{0, 0, 100, 100});
    CHECK(r2[1].w * r2[1].h > r2[0].w * r2[0].h);
    CHECK(dux::squarify({}, b).empty());
    CHECK(dux::squarify({0, 0}, b)[0].w == 0);
}

static void test_types_and_paths() {
    CHECK(dux::extension_of("photo.JPG") == "jpg");
    CHECK(dux::extension_of(".bashrc").empty());
    CHECK(dux::extension_of("archive.tar.gz") == "gz");
    CHECK(dux::extension_of("noext").empty());
    CHECK(dux::extension_of("libz.so.1.3") == "so");
    CHECK(dux::extension_of("backup.001").empty());
    CHECK(dux::category_of("mp4") == dux::Category::Video);
    CHECK(dux::category_of("png") == dux::Category::Image);
    CHECK(dux::category_of("weird") == dux::Category::Other);

    TempDir t;
    write_file(t.path / "a.png", 100);
    write_file(t.path / "b.PNG", 300);
    write_file(t.path / "d" / "c.txt", 50);
    dux::ScanOptions o;
    o.apparent_size = true;
    o.collect_types = true;
    dux::ScanProgress prog;
    o.progress = &prog;
    auto r = dux::scan(t.path, o);
    CHECK(prog.files.load() == 3);
    CHECK(prog.bytes.load() >= 450);
    CHECK(r.types.size() == 2);
    if (r.types.size() == 2) {
        CHECK(r.types[0].ext == "png" && r.types[0].count == 2 && r.types[0].size == 400);
        CHECK(r.types[1].ext == "txt" && r.types[1].size == 50);
    }
    dux::sort_by_size(*r.root);
    const dux::Node* d = child(*r.root, "d");
    CHECK(d && d->parent == r.root.get());
    if (d) {
        const dux::Node* c = child(*d, "c.txt");
        CHECK(c && c->parent == d);
        if (c) CHECK(fs::u8path(dux::full_path(c)) == t.path / "d" / "c.txt");
    }
    CHECK(r.root->children.front()->size >= r.root->children.back()->size);
}

static void test_skip_dirs() {
    TempDir t;
    write_file(t.path / "keep" / "a", 100);
    write_file(t.path / "virtual" / "b", 100);
    dux::ScanOptions o;
    o.apparent_size = true;
    o.skip_dirs = {t.path / "virtual"};
    auto r = dux::scan(t.path, o);
    CHECK(child(*r.root, "keep") != nullptr);
    CHECK(child(*r.root, "virtual") == nullptr);
    CHECK(r.stats.files == 1);
}

static void test_firmlinks() {
    // Excerpt of /usr/share/firmlinks on macOS 14/15.
    std::istringstream in("/AppleInternal\tAppleInternal\n/Applications\tApplications\n/Library\tLibrary\n"
                          "/System/Library/Caches\tSystem/Library/Caches\n/Users\tUsers\n/private\tprivate\n"
                          "/usr/local\tusr/local\n\nbroken line without tab\n");
    auto d = dux::firmlink_duplicates(in);
    CHECK(d.size() == 7);
    if (d.size() == 7) {
        CHECK(d[0] == fs::path("/System/Volumes/Data/AppleInternal"));
        CHECK(d[3] == fs::path("/System/Volumes/Data/System/Library/Caches"));
        CHECK(d[4] == fs::path("/System/Volumes/Data/Users"));
        CHECK(d[6] == fs::path("/System/Volumes/Data/usr/local"));
    }
}

static void test_cancel() {
    TempDir t;
    for (int i = 0; i < 50; ++i) write_file(t.path / ("d" + std::to_string(i)) / "f", 10);
    std::atomic<bool> cancel{true};
    dux::ScanOptions o;
    o.cancel = &cancel;
    auto r = dux::scan(t.path, o);
    CHECK(r.cancelled);
    CHECK(r.stats.files == 0);  // root task is skipped right away
}

int main() {
    test_util();
    test_treemap();
    test_types_and_paths();
    test_skip_dirs();
    test_firmlinks();
    test_cancel();
    test_scan();
    test_keep_files();
    test_single_file_and_missing();
#ifndef _WIN32
    test_hardlinks();
#endif
    test_render();
    std::cout << checks - failures << "/" << checks << " checks passed\n";
    return failures ? 1 : 0;
}
