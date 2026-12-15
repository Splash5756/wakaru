#pragma once

#include "wakaru/core/result.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace wakaru::library {

enum class WatchEventKind {
    Added,
    Modified,
    Removed,
};

struct WatchEvent {
    WatchEventKind kind = WatchEventKind::Added;
    std::filesystem::path path;
    std::filesystem::path root_folder;
};

using WatchCallback = std::function<void(const std::vector<WatchEvent>&)>;

class IFolderWatcher {
public:
    virtual ~IFolderWatcher() = default;

    [[nodiscard]] virtual Result<void> add_folder(const std::filesystem::path& folder,
                                                  bool recursive = true) = 0;
    [[nodiscard]] virtual Result<void> remove_folder(const std::filesystem::path& folder) = 0;
    [[nodiscard]] virtual Result<std::vector<WatchEvent>> poll_once() = 0;

    [[nodiscard]] virtual Result<void> start(std::chrono::milliseconds interval,
                                             WatchCallback callback) = 0;
    virtual void stop() = 0;
    [[nodiscard]] virtual bool is_running() const noexcept = 0;
};

class PollingFolderWatcher final : public IFolderWatcher {
public:
    PollingFolderWatcher() = default;
    ~PollingFolderWatcher() override;

    PollingFolderWatcher(const PollingFolderWatcher&) = delete;
    PollingFolderWatcher& operator=(const PollingFolderWatcher&) = delete;

    [[nodiscard]] Result<void> add_folder(const std::filesystem::path& folder,
                                          bool recursive = true) override;
    [[nodiscard]] Result<void> remove_folder(const std::filesystem::path& folder) override;
    [[nodiscard]] Result<std::vector<WatchEvent>> poll_once() override;

    [[nodiscard]] Result<void> start(std::chrono::milliseconds interval,
                                     WatchCallback callback) override;
    void stop() override;
    [[nodiscard]] bool is_running() const noexcept override;

private:
    struct FileState {
        std::int64_t mtime_ns = 0;
        std::uint64_t size = 0;
        bool is_directory = false;
    };

    struct WatchedEntry {
        std::filesystem::path root;
        bool recursive = true;
        std::unordered_map<std::string, FileState> snapshot;
    };

    static std::unordered_map<std::string, FileState> capture_snapshot(
        const std::filesystem::path& root,
        bool recursive);

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::unordered_map<std::string, WatchedEntry> watched_;
    std::thread worker_;
    std::atomic<bool> running_{false};
    bool stop_requested_ = false;
};

}  // namespace wakaru::library
