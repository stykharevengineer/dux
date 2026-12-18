#include "scanner.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#include "util.hpp"

#ifndef _WIN32
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace dux {

void ScanProgress::set_current(const std::string& dir) {
    std::unique_lock<std::mutex> lk(mu_, std::try_to_lock);
    if (lk.owns_lock()) current_ = dir;
}

std::string ScanProgress::current() const {
    std::lock_guard<std::mutex> lk(mu_);
    return current_;
}

std::string extension_of(const std::string& name) {
    auto dot = name.rfind('.');
    if (dot == std::string::npos || dot == 0 || dot + 1 == name.size()) return {};
    std::string ext = name.substr(dot + 1);
    if (ext.size() > 12) return {};
    bool digits = true;
    for (char& c : ext) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c == ' ') return {};
        if (c < '0' || c > '9') digits = false;
    }
    if (digits) {
        // Versioned shared libraries: libfoo.so.1.2.3 -> "so". Other numeric suffixes are not types.
        auto so = name.find(".so.");
        return so != std::string::npos && so > 0 ? "so" : std::string();
    }
    return ext;
}

std::vector<fs::path> firmlink_duplicates(std::istream& in) {
    std::vector<fs::path> out;
    std::string line;
    while (std::getline(in, line)) {
        auto tab = line.find('\t');
        if (tab == std::string::npos) continue;
        std::string rel = line.substr(tab + 1);
        while (!rel.empty() && (rel.back() == '\r' || rel.back() == ' ')) rel.pop_back();
        while (!rel.empty() && rel.front() == '/') rel.erase(0, 1);
        if (!rel.empty()) out.push_back(fs::path("/System/Volumes/Data") / rel);
    }
    return out;
}

std::vector<fs::path> system_skip_dirs() {
#if defined(__APPLE__)
    // On APFS the data volume is mounted at /System/Volumes/Data, and most of it is also reachable
    // from "/" through firmlinks (/Users, /Applications, /Library, /private, ...). Skip exactly
    // those duplicates so nothing is counted twice and the rest of the data volume is scanned.
    std::vector<fs::path> skip{"/Volumes", "/dev"};
    std::ifstream firmlinks("/usr/share/firmlinks");
    auto dups = firmlink_duplicates(firmlinks);
    if (dups.empty()) skip.push_back("/System/Volumes/Data");
    skip.insert(skip.end(), dups.begin(), dups.end());
    return skip;
#elif defined(_WIN32)
    return {};
#else
    return {"/proc", "/sys", "/dev", "/run"};
#endif
}

namespace {

struct Task {
    Node* node;
    fs::path path;
};

struct InodeKey {
    std::uint64_t dev, ino;
    bool operator==(const InodeKey& o) const { return dev == o.dev && ino == o.ino; }
};

struct InodeHash {
    std::size_t operator()(const InodeKey& k) const {
        return std::hash<std::uint64_t>()(k.ino) ^ (std::hash<std::uint64_t>()(k.dev) << 1);
    }
};

using TypeMap = std::unordered_map<std::string, TypeStat>;

class Scanner {
public:
    explicit Scanner(const ScanOptions& opts) : opts_(opts) {
        prog_ = opts.progress ? opts.progress : &own_progress_;
    }

    ScanResult run(const fs::path& root_path) {
        auto start = std::chrono::steady_clock::now();
        ScanResult result;
        result.root = std::make_unique<Node>();
        Node& root = *result.root;
        root.name = root_path.u8string();

        bool is_dir = init_root(root_path, root);
        if (is_dir) {
            unsigned n = opts_.threads ? opts_.threads : std::thread::hardware_concurrency();
            if (n == 0) n = 4;
            push({{&root, root_path}});
            std::vector<std::thread> workers;
            workers.reserve(n);
            for (unsigned i = 0; i < n; ++i) workers.emplace_back([this] { worker(); });
            for (auto& t : workers) t.join();
            aggregate(root);
        }

        result.stats.files = prog_->files.load();
        result.stats.dirs = prog_->dirs.load();
        result.stats.errors = prog_->errors.load();
        result.cancelled = cancelled();
        result.stats.seconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

        if (opts_.collect_types) {
            result.types.reserve(types_.size());
            for (auto& kv : types_) result.types.push_back(std::move(kv.second));
            std::sort(result.types.begin(), result.types.end(), [](const TypeStat& a, const TypeStat& b) {
                return a.size != b.size ? a.size > b.size : a.ext < b.ext;
            });
        }
        return result;
    }

private:
    const ScanOptions& opts_;
    ScanProgress own_progress_;
    ScanProgress* prog_;

    std::mutex qmu_;
    std::condition_variable qcv_;
    std::deque<Task> queue_;
    std::size_t pending_ = 0;  // queued + running tasks

    std::mutex inode_mu_;
    std::unordered_set<InodeKey, InodeHash> inodes_;

    std::mutex types_mu_;
    TypeMap types_;

    std::uint64_t root_dev_ = 0;

    bool cancelled() const { return opts_.cancel && opts_.cancel->load(std::memory_order_relaxed); }

    bool skipped(const fs::path& dir) const {
        for (const auto& s : opts_.skip_dirs)
            if (dir == s) return true;
        return false;
    }

    bool excluded(const std::string& name) const {
        for (const auto& pat : opts_.excludes)
            if (glob_match(pat, name)) return true;
        return false;
    }

    void push(std::vector<Task> tasks) {
        if (tasks.empty()) return;
        {
            std::lock_guard<std::mutex> lk(qmu_);
            pending_ += tasks.size();
            for (auto& t : tasks) queue_.push_back(std::move(t));
        }
        if (tasks.size() == 1)
            qcv_.notify_one();
        else
            qcv_.notify_all();
    }

    void worker() {
        TypeMap local_types;
        for (;;) {
            Task task;
            {
                std::unique_lock<std::mutex> lk(qmu_);
                qcv_.wait(lk, [this] { return !queue_.empty() || pending_ == 0; });
                if (queue_.empty()) break;  // pending_ == 0: all work done
                task = std::move(queue_.back());  // LIFO = depth-first, less memory
                queue_.pop_back();
            }
            if (!cancelled()) scan_dir(task, local_types);
            {
                std::lock_guard<std::mutex> lk(qmu_);
                if (--pending_ == 0) qcv_.notify_all();
            }
        }
        if (opts_.collect_types && !local_types.empty()) {
            std::lock_guard<std::mutex> lk(types_mu_);
            for (auto& kv : local_types) {
                TypeStat& t = types_[kv.first];
                t.ext = kv.first;
                t.size += kv.second.size;
                t.count += kv.second.count;
            }
        }
    }

    void count_type(TypeMap& types, const std::string& name, std::uint64_t size) {
        if (!opts_.collect_types) return;
        TypeStat& t = types[extension_of(name)];
        t.size += size;
        ++t.count;
    }

    // Keeps the `keep_files` largest files, folds the rest into hidden_* counters.
    void finish_dir(Node& dir, std::vector<std::unique_ptr<Node>>& files, std::uint64_t bytes) {
        std::size_t k = opts_.keep_files;
        if (k && files.size() > k) {
            std::nth_element(files.begin(), files.begin() + static_cast<std::ptrdiff_t>(k), files.end(),
                             [](const auto& a, const auto& b) { return a->size > b->size; });
            for (std::size_t i = k; i < files.size(); ++i) {
                dir.hidden_size += files[i]->size;
                ++dir.hidden_count;
            }
            files.resize(k);
        }
        for (auto& f : files) dir.children.push_back(std::move(f));
        prog_->bytes.fetch_add(bytes, std::memory_order_relaxed);
    }

    std::unique_ptr<Node> make_node(std::string name, Node* parent, bool is_dir, std::uint64_t size) {
        auto n = std::make_unique<Node>();
        n->name = std::move(name);
        n->parent = parent;
        n->is_dir = is_dir;
        n->size = size;
        n->file_count = is_dir ? 0 : 1;
        return n;
    }

#ifndef _WIN32
    std::uint64_t entry_size(const struct stat& st) const {
        return opts_.apparent_size ? static_cast<std::uint64_t>(st.st_size)
                                   : static_cast<std::uint64_t>(st.st_blocks) * 512ULL;
    }

    // Returns true if this hard-linked inode was already counted.
    bool seen_inode(const struct stat& st) {
        if (st.st_nlink <= 1) return false;
        std::lock_guard<std::mutex> lk(inode_mu_);
        return !inodes_.insert({static_cast<std::uint64_t>(st.st_dev), static_cast<std::uint64_t>(st.st_ino)})
                    .second;
    }

    bool init_root(const fs::path& p, Node& root) {
        struct stat st;
        if (::lstat(p.c_str(), &st) != 0)
            throw std::runtime_error("cannot access '" + p.u8string() + "'");
        root_dev_ = static_cast<std::uint64_t>(st.st_dev);
        root.size = entry_size(st);
        if (S_ISDIR(st.st_mode)) {
            root.is_dir = true;
            prog_->dirs = 1;
            return true;
        }
        root.file_count = 1;
        prog_->files = 1;
        prog_->bytes = root.size;
        return false;
    }

    void scan_dir(const Task& task, TypeMap& types) {
        prog_->set_current(task.path.u8string());
        int fd = ::open(task.path.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) {
            ++prog_->errors;
            return;
        }
        DIR* d = ::fdopendir(fd);
        if (!d) {
            ::close(fd);
            ++prog_->errors;
            return;
        }
        std::vector<std::unique_ptr<Node>> files;
        std::vector<Task> subdirs;
        Node& dir = *task.node;
        std::uint64_t bytes = 0;

        while (dirent* ent = ::readdir(d)) {
            const char* name = ent->d_name;
            if (name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0))) continue;
            std::string sname(name);
            if (excluded(sname)) continue;

            struct stat st;
            if (::fstatat(::dirfd(d), name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
                ++prog_->errors;
                continue;
            }
            std::uint64_t sz = entry_size(st);
            if (S_ISDIR(st.st_mode)) {
                if (opts_.one_file_system && static_cast<std::uint64_t>(st.st_dev) != root_dev_) continue;
                if (skipped(task.path / sname)) continue;
                auto child = make_node(std::move(sname), &dir, true, sz);
                ++prog_->dirs;
                bytes += sz;
                subdirs.push_back({child.get(), task.path / child->name});
                dir.children.push_back(std::move(child));
            } else {
                if (seen_inode(st)) continue;
                ++prog_->files;
                bytes += sz;
                count_type(types, sname, sz);
                files.push_back(make_node(std::move(sname), &dir, false, sz));
            }
        }
        ::closedir(d);
        finish_dir(dir, files, bytes);
        push(std::move(subdirs));
    }
#else
    bool init_root(const fs::path& p, Node& root) {
        std::error_code ec;
        auto st = fs::symlink_status(p, ec);
        if (ec || !fs::exists(st)) throw std::runtime_error("cannot access '" + p.u8string() + "'");
        if (fs::is_directory(st)) {
            root.is_dir = true;
            prog_->dirs = 1;
            return true;
        }
        root.size = fs::is_regular_file(st) ? fs::file_size(p, ec) : 0;
        if (ec) root.size = 0;
        root.file_count = 1;
        prog_->files = 1;
        prog_->bytes = root.size;
        return false;
    }

    void scan_dir(const Task& task, TypeMap& types) {
        prog_->set_current(task.path.u8string());
        std::error_code ec;
        fs::directory_iterator it(task.path, fs::directory_options::skip_permission_denied, ec);
        if (ec) {
            ++prog_->errors;
            return;
        }
        std::vector<std::unique_ptr<Node>> files;
        std::vector<Task> subdirs;
        Node& dir = *task.node;
        std::uint64_t bytes = 0;

        for (; it != fs::directory_iterator(); it.increment(ec)) {
            if (ec) {
                ++prog_->errors;
                break;
            }
            const auto& e = *it;
            std::string sname = e.path().filename().u8string();
            if (excluded(sname)) continue;
            std::error_code sec;
            auto st = e.symlink_status(sec);
            if (sec) {
                ++prog_->errors;
                continue;
            }
            if (fs::is_directory(st)) {
                if (skipped(e.path())) continue;
                auto child = make_node(std::move(sname), &dir, true, 0);
                ++prog_->dirs;
                subdirs.push_back({child.get(), e.path()});
                dir.children.push_back(std::move(child));
            } else {
                std::uint64_t sz = fs::is_regular_file(st) ? e.file_size(sec) : 0;
                if (sec) sz = 0;
                ++prog_->files;
                bytes += sz;
                count_type(types, sname, sz);
                files.push_back(make_node(std::move(sname), &dir, false, sz));
            }
        }
        finish_dir(dir, files, bytes);
        push(std::move(subdirs));
    }
#endif
};

}  // namespace

void aggregate(Node& node) {
    if (!node.is_dir) return;
    std::uint64_t size = node.size + node.hidden_size;
    std::uint64_t count = node.hidden_count;
    for (auto& c : node.children) {
        aggregate(*c);
        size += c->size;
        count += c->file_count;
    }
    node.size = size;
    node.file_count = count;
}

void sort_by_size(Node& node) {
    std::sort(node.children.begin(), node.children.end(), [](const auto& a, const auto& b) {
        return a->size != b->size ? a->size > b->size : a->name < b->name;
    });
    for (auto& c : node.children)
        if (c->is_dir) sort_by_size(*c);
}

std::string full_path(const Node* node) {
    std::vector<const Node*> chain;
    for (const Node* n = node; n; n = n->parent) chain.push_back(n);
    if (chain.empty()) return {};
    fs::path p = fs::u8path(chain.back()->name);
    for (auto it = chain.rbegin() + 1; it != chain.rend(); ++it) p /= fs::u8path((*it)->name);
    return p.u8string();
}

ScanResult scan(const fs::path& root, const ScanOptions& opts) {
    Scanner s(opts);
    return s.run(root);
}

}  // namespace dux
