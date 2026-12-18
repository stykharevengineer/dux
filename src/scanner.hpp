#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace dux {

// One entry of the scanned tree. Directory sizes are aggregated after the scan.
struct Node {
    std::string name;
    std::uint64_t size = 0;          // bytes (for dirs: whole subtree)
    std::uint64_t file_count = 0;    // number of files in the subtree
    std::uint64_t hidden_size = 0;   // files dropped from `children` to save memory
    std::uint64_t hidden_count = 0;
    bool is_dir = false;
    std::vector<std::unique_ptr<Node>> children;
};

struct ScanOptions {
    bool apparent_size = false;      // file length instead of allocated blocks
    bool one_file_system = false;    // do not cross mount points
    unsigned threads = 0;            // 0 = hardware concurrency
    std::size_t keep_files = 0;      // keep only N largest files per dir (0 = all)
    std::vector<std::string> excludes;  // glob patterns matched against entry names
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
};

// Scans `root` recursively. Never throws on unreadable entries: they are counted
// in stats.errors. Throws std::runtime_error if the root itself cannot be read.
ScanResult scan(const std::filesystem::path& root, const ScanOptions& opts);

// Adds children's sizes into directory nodes (post-order). scan() already calls
// it; call it yourself only on a tree you built by hand, and only once.
void aggregate(Node& node);

}  // namespace dux
