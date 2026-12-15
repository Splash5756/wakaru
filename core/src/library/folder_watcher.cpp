#include "wakaru/library/folder_watcher.hpp"

#include <algorithm>

namespace wakaru::library {

namespace {

bool is_hidden_name(const std::filesystem::path& p) {
    const std::string name = p.filename().string();
    return !name.empty() && name.front() == '.';
}

}  // namespace

PollingFolderWatcher::~PollingFolderWatcher() {
    stop();
}

std::unordered_map<std::string, PollingFolderWatcher::FileState>
PollingFolderWatcher::capture_snapshot(const std::filesystem::path& root, bool recursive) {
    std::unordered_map<std::string, FileState> snap;
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) {
        return snap;
    }

    auto record_entry = [&](const std::filesystem::directory_entry& entry) {
        if (is_hidden_name(entry.path())) {
            return;
        }
        std::error_code stat_ec;
        const bool is_dir = entry.is_directory(stat_ec);
        if (stat_ec) return;
        const bool is_reg = !is_dir && entry.is_regular_file(stat_ec);
        if (!is_dir && (!is_reg || stat_ec)) return;

        FileState state;
        state.is_directory = is_dir;
        const auto mtime = entry.last_write_time(stat_ec);
        if (!stat_ec) {
            state.mtime_ns = mtime.time_since_epoch().count();
        }
        if (is_reg) {
            state.size = entry.file_size(stat_ec);
        }
        snap.emplace(entry.path().string(), state);
    };

    const auto opts = std::filesystem::directory_options::skip_permission_denied;
    if (recursive) {
        for (std::filesystem::recursive_directory_iterator it(root, opts, ec), end;
             !ec && it != end; it.increment(ec)) {
            if (is_hidden_name(it->path())) {
                if (it->is_directory(ec)) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            record_entry(*it);
        }
    } else {
        for (std::filesystem::directory_iterator it(root, opts, ec), end; !ec && it != end;
             it.increment(ec)) {
            record_entry(*it);
        }
    }
    return snap;
}

Result<void> PollingFolderWatcher::add_folder(const std::filesystem::path& folder, bool recursive) {
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec)) {
        return Result<void>::err(ErrorCode::NotFound,
                                 "Watched folder does not exist: " + folder.string());
    }

    const auto canonical = std::filesystem::weakly_canonical(folder, ec);
    const auto& root = ec ? folder : canonical;

    std::scoped_lock lock(mutex_);
    WatchedEntry entry;
    entry.root = root;
    entry.recursive = recursive;
    entry.snapshot = capture_snapshot(root, recursive);
    watched_[root.string()] = std::move(entry);
    return Result<void>::ok();
}

Result<void> PollingFolderWatcher::remove_folder(const std::filesystem::path& folder) {
    std::error_code ec;
    const auto canonical = std::filesystem::weakly_canonical(folder, ec);
    const std::string key = (ec ? folder : canonical).string();

    std::scoped_lock lock(mutex_);
    watched_.erase(key);
    return Result<void>::ok();
}

Result<std::vector<WatchEvent>> PollingFolderWatcher::poll_once() {
    std::scoped_lock lock(mutex_);
    std::vector<WatchEvent> events;

    for (auto& [key, entry] : watched_) {
        auto current = capture_snapshot(entry.root, entry.recursive);

        for (const auto& [path_str, state] : current) {
            const auto prev_it = entry.snapshot.find(path_str);
            if (prev_it == entry.snapshot.end()) {
                events.push_back(WatchEvent{WatchEventKind::Added, path_str, entry.root});
            } else if (!state.is_directory &&
                       (prev_it->second.mtime_ns != state.mtime_ns ||
                        prev_it->second.size != state.size)) {
                events.push_back(WatchEvent{WatchEventKind::Modified, path_str, entry.root});
            }
        }

        for (const auto& [path_str, prev_state] : entry.snapshot) {
            if (current.find(path_str) == current.end()) {
                events.push_back(WatchEvent{WatchEventKind::Removed, path_str, entry.root});
            }
        }

        entry.snapshot = std::move(current);
    }

    std::sort(events.begin(), events.end(), [](const WatchEvent& a, const WatchEvent& b) {
        return a.path.string() < b.path.string();
    });

    return Result<std::vector<WatchEvent>>::ok(std::move(events));
}

Result<void> PollingFolderWatcher::start(std::chrono::milliseconds interval,
                                         WatchCallback callback) {
    if (interval.count() <= 0) {
        return Result<void>::err(ErrorCode::InvalidArgument,
                                 "Watch polling interval must be positive");
    }
    if (!callback) {
        return Result<void>::err(ErrorCode::InvalidArgument, "Watch callback must not be empty");
    }

    std::unique_lock lock(mutex_);
    if (running_.load()) {
        return Result<void>::err(ErrorCode::AlreadyExists, "Folder watcher is already running");
    }

    stop_requested_ = false;
    running_.store(true);
    worker_ = std::thread([this, interval, cb = std::move(callback)]() {
        while (true) {
            {
                std::unique_lock lk(mutex_);
                cv_.wait_for(lk, interval, [this]() { return stop_requested_; });
                if (stop_requested_) {
                    break;
                }
            }

            auto polled = poll_once();
            if (polled.is_ok() && !polled.value().empty()) {
                cb(polled.value());
            }
        }
        running_.store(false);
    });

    return Result<void>::ok();
}

void PollingFolderWatcher::stop() {
    {
        std::scoped_lock lock(mutex_);
        if (!worker_.joinable()) {
            running_.store(false);
            return;
        }
        stop_requested_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    running_.store(false);
}

bool PollingFolderWatcher::is_running() const noexcept {
    return running_.load();
}

}  // namespace wakaru::library
