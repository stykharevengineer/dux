#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <istream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace dux {

// One entry of the scanned tree. Directory sizes are aggregated after the scan.
struct Node {
    std::string name;                // UTF-8; for the root: the full path as given
    std::uint64_t size = 0;          // bytes (for dirs: whole subtree)
    std::uint64_t file_count = 0;    // number of files in the subtree
    std::uint64_t hidden_size = 0;   // files dropped from `children` to save memory
    std::uint64_t hidden_count = 0;
    bool is_dir = false;
    bool synthetic = false;          // not on disk: e.g. space the scan could not see
    Node* parent = nullptr;
    std::vector<std::unique_ptr<Node>> children;
};

// Live counters that another thread (e.g. a GUI) can read while a scan runs.
struct ScanProgress {
    std::atomic<std::uint64_t> files{0};
    std::atomic<std::uint64_t> dirs{0};
    std::atomic<std::uint64_t> bytes{0};
    std::atomic<std::uint64_t> errors{0};

    void set_current(const std::string& dir);  // cheap; may skip under contention
    std::string current() const;

private:
    mutable std::mutex mu_;
    std::string current_;
};

// Aggregated size per file extension ("" = no extension).
struct TypeStat {
    std::string ext;
    std::uint64_t size = 0;
    std::uint64_t count = 0;
};

struct ScanOptions {
    bool apparent_size = false;      // file length instead of allocated blocks
    bool one_file_system = false;    // do not cross mount points
    bool collect_types = false;      // fill ScanResult::types
    unsigned threads = 0;            // 0 = hardware concurrency
    std::size_t keep_files = 0;      // keep only N largest files per dir (0 = all)
    std::vector<std::string> excludes;  // glob patterns matched against entry names
    std::vector<std::filesystem::path> skip_dirs;  // absolute directories to skip (e.g. /proc)
    const std::atomic<bool>* cancel = nullptr;  // set to true to stop early
    ScanProgress* progress = nullptr;           // optional live counters
};

struct ScanStats {
    std::uint64_t files = 0;
    std::uint64_t dirs = 0;
    std::uint64_t errors = 0;
    double seconds = 0.0;
};

struct ScanResult {
    std::unique_ptr<Node> root;
    ScanStats stats;
    std::vector<TypeStat> types;     // sorted by size, descending
    bool cancelled = false;
};

// Scans `root` recursively. Never throws on unreadable entries: they are counted
// in stats.errors. Throws std::runtime_error if the root itself cannot be read.
ScanResult scan(const std::filesystem::path& root, const ScanOptions& opts);

// Adds children's sizes into directory nodes (post-order). scan() already calls
// it; call it yourself only on a tree you built by hand, and only once.
void aggregate(Node& node);

// Sorts every `children` vector by size (largest first, then by name).
void sort_by_size(Node& node);

// Full UTF-8 path of a node (root name + child names).
std::string full_path(const Node* node);

// Directories that hold no real data and should be skipped when scanning a whole
// disk from "/" (pseudo filesystems on Linux, firmlinked duplicates on macOS).
std::vector<std::filesystem::path> system_skip_dirs();

// Parses macOS /usr/share/firmlinks ("/Users<TAB>Users" per line) into the matching paths
// under /System/Volumes/Data, which duplicate what is reachable from "/".
std::vector<std::filesystem::path> firmlink_duplicates(std::istream& firmlinks);

// Lower-case extension without the dot ("photo.JPG" -> "jpg", ".bashrc" -> "",
// "libz.so.1.3" -> "so", "data.001" -> "").
std::string extension_of(const std::string& name);

}  // namespace dux
