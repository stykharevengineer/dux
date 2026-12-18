// Minimal self-contained test runner (no external dependencies).
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "render.hpp"
#include "scanner.hpp"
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

int main() {
    test_util();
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
