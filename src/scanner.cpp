#include "scanner.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <thread>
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

class Scanner {
public:
    explicit Scanner(const ScanOptions& opts) : opts_(opts) {}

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

        result.stats.files = files_.load();
        result.stats.dirs = dirs_.load();
        result.stats.errors = errors_.load();
        result.stats.seconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        return result;
    }

private:
    const ScanOptions& opts_;

    std::mutex qmu_;
    std::condition_variable qcv_;
    std::deque<Task> queue_;
    std::size_t pending_ = 0;  // queued + running tasks

    std::mutex inode_mu_;
    std::unordered_set<InodeKey, InodeHash> inodes_;

    std::atomic<std::uint64_t> files_{0}, dirs_{0}, errors_{0};
    std::uint64_t root_dev_ = 0;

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
        for (;;) {
            Task task;
            {
                std::unique_lock<std::mutex> lk(qmu_);
                qcv_.wait(lk, [this] { return !queue_.empty() || pending_ == 0; });
                if (queue_.empty()) return;  // pending_ == 0: all work done
                task = std::move(queue_.back());  // LIFO = depth-first, less memory
                queue_.pop_back();
            }
            scan_dir(task);
            {
                std::lock_guard<std::mutex> lk(qmu_);
                if (--pending_ == 0) qcv_.notify_all();
            }
        }
    }

    // Keeps the `keep_files` largest files, folds the rest into hidden_* counters.
    void keep_largest(Node& dir, std::vector<std::unique_ptr<Node>>& files) {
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
            dirs_ = 1;
            return true;
        }
        root.file_count = 1;
        files_ = 1;
        return false;
    }

    void scan_dir(const Task& task) {
        int fd = ::open(task.path.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) {
            ++errors_;
            return;
        }
        DIR* d = ::fdopendir(fd);
        if (!d) {
            ::close(fd);
            ++errors_;
            return;
        }
        std::vector<std::unique_ptr<Node>> files;
        std::vector<Task> subdirs;
        Node& dir = *task.node;

        while (dirent* ent = ::readdir(d)) {
            const char* name = ent->d_name;
            if (name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0))) continue;
            std::string sname(name);
            if (excluded(sname)) continue;

            struct stat st;
            if (::fstatat(::dirfd(d), name, &st, AT_SYMLINK_NOFOLLOW) != 0) {
                ++errors_;
                continue;
            }
            if (S_ISDIR(st.st_mode)) {
                if (opts_.one_file_system && static_cast<std::uint64_t>(st.st_dev) != root_dev_) continue;
                auto child = std::make_unique<Node>();
                child->name = std::move(sname);
                child->is_dir = true;
                child->size = entry_size(st);
                ++dirs_;
                subdirs.push_back({child.get(), task.path / child->name});
                dir.children.push_back(std::move(child));
            } else {
                if (seen_inode(st)) continue;
                ++files_;
                auto child = std::make_unique<Node>();
                child->name = std::move(sname);
                child->size = entry_size(st);
                child->file_count = 1;
                files.push_back(std::move(child));
            }
        }
        ::closedir(d);
        keep_largest(dir, files);
        push(std::move(subdirs));
    }
#else
    bool init_root(const fs::path& p, Node& root) {
        std::error_code ec;
        auto st = fs::symlink_status(p, ec);
        if (ec || !fs::exists(st)) throw std::runtime_error("cannot access '" + p.u8string() + "'");
        if (fs::is_directory(st)) {
            root.is_dir = true;
            dirs_ = 1;
            return true;
        }
        root.size = fs::is_regular_file(st) ? fs::file_size(p, ec) : 0;
        if (ec) root.size = 0;
        root.file_count = 1;
        files_ = 1;
        return false;
    }

    void scan_dir(const Task& task) {
        std::error_code ec;
        fs::directory_iterator it(task.path, fs::directory_options::skip_permission_denied, ec);
        if (ec) {
            ++errors_;
            return;
        }
        std::vector<std::unique_ptr<Node>> files;
        std::vector<Task> subdirs;
        Node& dir = *task.node;

        for (; it != fs::directory_iterator(); it.increment(ec)) {
            if (ec) {
                ++errors_;
                break;
            }
            const auto& e = *it;
            std::string sname = e.path().filename().u8string();
            if (excluded(sname)) continue;
            std::error_code sec;
            auto st = e.symlink_status(sec);
            if (sec) {
                ++errors_;
                continue;
            }
            if (fs::is_directory(st)) {
                auto child = std::make_unique<Node>();
                child->name = std::move(sname);
                child->is_dir = true;
                ++dirs_;
                subdirs.push_back({child.get(), e.path()});
                dir.children.push_back(std::move(child));
            } else {
                ++files_;
                auto child = std::make_unique<Node>();
                child->name = std::move(sname);
                std::uint64_t sz = fs::is_regular_file(st) ? e.file_size(sec) : 0;
                child->size = sec ? 0 : sz;
                child->file_count = 1;
                files.push_back(std::move(child));
            }
        }
        keep_largest(dir, files);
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

ScanResult scan(const fs::path& root, const ScanOptions& opts) {
    Scanner s(opts);
    return s.run(root);
}

}  // namespace dux
