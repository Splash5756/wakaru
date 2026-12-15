#pragma once

#include "wakaru/archive/archive_interface.hpp"
#include "wakaru/core/result.hpp"
#include "wakaru/media/image_decoder.hpp"
#include "wakaru/media/lru_page_cache.hpp"

#include <cstddef>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace wakaru::media {

struct PrefetchConfig {
    std::size_t max_cache_bytes = 256u * 1024u * 1024u;
    std::size_t prefetch_ahead = 4;   // 3-5 pages ahead per SPEC.md
    std::size_t prefetch_behind = 1;
    std::size_t worker_threads = 2;
};

class IPagePrefetcher {
public:
    virtual ~IPagePrefetcher() = default;

    [[nodiscard]] virtual Result<void> set_archive(
        std::shared_ptr<const archive::IArchive> archive) = 0;
    [[nodiscard]] virtual std::size_t page_count() const noexcept = 0;

    // Decodes/retrieves the requested page and automatically schedules
    // asynchronous background prefetching of the next 3-5 pages.
    [[nodiscard]] virtual Result<std::shared_ptr<const DecodedImage>> request_page(
        std::size_t page_index) = 0;

    [[nodiscard]] virtual std::future<Result<std::shared_ptr<const DecodedImage>>>
    request_page_async(std::size_t page_index) = 0;

    virtual void prefetch_around(std::size_t current_page) = 0;

    [[nodiscard]] virtual std::shared_ptr<const DecodedImage> try_get_cached(
        std::size_t page_index) const = 0;

    [[nodiscard]] virtual PageCacheStats cache_stats() const = 0;
    virtual void wait_idle() = 0;
    virtual void shutdown() = 0;
};

class AsyncPagePrefetcher final : public IPagePrefetcher {
public:
    AsyncPagePrefetcher(std::shared_ptr<const IImageDecoder> decoder,
                        PrefetchConfig config = {});
    ~AsyncPagePrefetcher() override;

    AsyncPagePrefetcher(const AsyncPagePrefetcher&) = delete;
    AsyncPagePrefetcher& operator=(const AsyncPagePrefetcher&) = delete;

    [[nodiscard]] Result<void> set_archive(
        std::shared_ptr<const archive::IArchive> archive) override;
    [[nodiscard]] std::size_t page_count() const noexcept override;

    [[nodiscard]] Result<std::shared_ptr<const DecodedImage>> request_page(
        std::size_t page_index) override;

    [[nodiscard]] std::future<Result<std::shared_ptr<const DecodedImage>>> request_page_async(
        std::size_t page_index) override;

    void prefetch_around(std::size_t current_page) override;

    [[nodiscard]] std::shared_ptr<const DecodedImage> try_get_cached(
        std::size_t page_index) const override;

    [[nodiscard]] PageCacheStats cache_stats() const override;
    void wait_idle() override;
    void shutdown() override;

private:
    using DecodeResult = Result<std::shared_ptr<const DecodedImage>>;

    struct Job {
        int priority = 0;  // Higher runs first (foreground > prefetch)
        std::uint64_t sequence = 0;
        std::uint64_t generation = 0;
        std::size_t page_index = 0;
        std::size_t archive_entry_index = 0;
        std::string source_id;
        std::shared_ptr<const archive::IArchive> archive;
        std::shared_ptr<std::promise<DecodeResult>> promise;

        bool operator<(const Job& other) const noexcept {
            if (priority != other.priority) {
                return priority < other.priority;
            }
            return sequence > other.sequence;  // FIFO within same priority
        }
    };

    std::shared_future<DecodeResult> schedule_page_locked(std::size_t page_index, int priority);
    void schedule_prefetch_locked(std::size_t current_page);
    void worker_loop();

    std::shared_ptr<const IImageDecoder> decoder_;
    PrefetchConfig config_;
    LruPageCache cache_;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::condition_variable idle_cv_;

    std::shared_ptr<const archive::IArchive> archive_;
    std::string source_id_;
    std::vector<archive::ArchiveEntry> image_entries_;
    std::uint64_t generation_ = 0;
    std::uint64_t next_sequence_ = 0;

    std::priority_queue<Job> queue_;
    std::unordered_map<std::size_t, std::shared_future<DecodeResult>> in_flight_;
    std::size_t active_workers_ = 0;
    bool stopping_ = false;
    std::vector<std::thread> workers_;
};

}  // namespace wakaru::media
