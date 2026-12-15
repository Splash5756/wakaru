#include "wakaru/media/page_prefetcher.hpp"

#include <algorithm>

namespace wakaru::media {

namespace {

constexpr int kPriorityForeground = 10;
constexpr int kPriorityPrefetchAhead = 5;
constexpr int kPriorityPrefetchBehind = 2;

}  // namespace

AsyncPagePrefetcher::AsyncPagePrefetcher(std::shared_ptr<const IImageDecoder> decoder,
                                         PrefetchConfig config)
    : decoder_(std::move(decoder)), config_(config), cache_(config.max_cache_bytes) {
    const std::size_t thread_count = std::max<std::size_t>(1, config_.worker_threads);
    workers_.reserve(thread_count);
    for (std::size_t i = 0; i < thread_count; ++i) {
        workers_.emplace_back([this]() { worker_loop(); });
    }
}

AsyncPagePrefetcher::~AsyncPagePrefetcher() {
    shutdown();
}

Result<void> AsyncPagePrefetcher::set_archive(std::shared_ptr<const archive::IArchive> archive) {
    if (!archive || !archive->is_open()) {
        return Result<void>::err(ErrorCode::InvalidArgument,
                                 "Archive must be non-null and open");
    }

    auto imgs = archive->list_image_entries();
    if (!imgs) {
        return Result<void>::err(imgs.error());
    }

    {
        std::scoped_lock lock(mutex_);
        ++generation_;

        // Drain pending queued jobs from previous archive so callers don't hang.
        while (!queue_.empty()) {
            auto job = std::move(const_cast<Job&>(queue_.top()));
            queue_.pop();
            if (job.promise) {
                job.promise->set_value(
                    DecodeResult::err(ErrorCode::ArchiveError, "Archive changed before decode"));
            }
        }
        in_flight_.clear();

        archive_ = std::move(archive);
        source_id_ = archive_->source_path().string();
        image_entries_ = std::move(imgs.value());
    }

    return Result<void>::ok();
}

std::size_t AsyncPagePrefetcher::page_count() const noexcept {
    std::scoped_lock lock(mutex_);
    return image_entries_.size();
}

Result<std::shared_ptr<const DecodedImage>> AsyncPagePrefetcher::request_page(
    std::size_t page_index) {
    auto fut = request_page_async(page_index);
    return fut.get();
}

std::future<Result<std::shared_ptr<const DecodedImage>>> AsyncPagePrefetcher::request_page_async(
    std::size_t page_index) {
    std::shared_future<DecodeResult> shared_fut;
    bool cached_hit = false;
    std::shared_ptr<const DecodedImage> hit_image;

    {
        std::scoped_lock lock(mutex_);
        if (stopping_) {
            std::promise<DecodeResult> p;
            p.set_value(DecodeResult::err(ErrorCode::InternalError, "Prefetcher is shut down"));
            return p.get_future();
        }
        if (!archive_ || page_index >= image_entries_.size()) {
            std::promise<DecodeResult> p;
            p.set_value(DecodeResult::err(ErrorCode::NotFound, "Page index out of range"));
            return p.get_future();
        }

        const PageCacheKey key{source_id_, page_index};
        hit_image = cache_.get(key);
        if (hit_image) {
            cached_hit = true;
        } else {
            shared_fut = schedule_page_locked(page_index, kPriorityForeground);
        }

        // Automatically prepare upcoming 3-5 pages in the background.
        schedule_prefetch_locked(page_index);
    }

    if (cached_hit) {
        std::promise<DecodeResult> p;
        p.set_value(DecodeResult::ok(std::move(hit_image)));
        return p.get_future();
    }

    return std::async(std::launch::deferred, [shared_fut]() mutable { return shared_fut.get(); });
}

void AsyncPagePrefetcher::prefetch_around(std::size_t current_page) {
    std::scoped_lock lock(mutex_);
    if (stopping_ || !archive_ || image_entries_.empty()) {
        return;
    }
    schedule_prefetch_locked(current_page);
}

std::shared_ptr<const DecodedImage> AsyncPagePrefetcher::try_get_cached(
    std::size_t page_index) const {
    std::string sid;
    {
        std::scoped_lock lock(mutex_);
        if (!archive_ || page_index >= image_entries_.size()) {
            return nullptr;
        }
        sid = source_id_;
    }
    return cache_.peek(PageCacheKey{sid, page_index});
}

PageCacheStats AsyncPagePrefetcher::cache_stats() const {
    return cache_.stats();
}

void AsyncPagePrefetcher::wait_idle() {
    std::unique_lock lock(mutex_);
    idle_cv_.wait(lock, [this]() { return queue_.empty() && active_workers_ == 0; });
}

void AsyncPagePrefetcher::shutdown() {
    {
        std::scoped_lock lock(mutex_);
        if (stopping_) {
            return;
        }
        stopping_ = true;
        while (!queue_.empty()) {
            auto job = std::move(const_cast<Job&>(queue_.top()));
            queue_.pop();
            if (job.promise) {
                job.promise->set_value(
                    DecodeResult::err(ErrorCode::InternalError, "Prefetcher shutting down"));
            }
        }
        in_flight_.clear();
    }
    cv_.notify_all();

    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    workers_.clear();
}

std::shared_future<AsyncPagePrefetcher::DecodeResult> AsyncPagePrefetcher::schedule_page_locked(
    std::size_t page_index,
    int priority) {
    const auto existing = in_flight_.find(page_index);
    if (existing != in_flight_.end()) {
        return existing->second;
    }

    auto promise = std::make_shared<std::promise<DecodeResult>>();
    std::shared_future<DecodeResult> shared_fut = promise->get_future().share();

    Job job;
    job.priority = priority;
    job.sequence = ++next_sequence_;
    job.generation = generation_;
    job.page_index = page_index;
    job.archive_entry_index = image_entries_[page_index].index;
    job.source_id = source_id_;
    job.archive = archive_;
    job.promise = std::move(promise);

    in_flight_.emplace(page_index, shared_fut);
    queue_.push(std::move(job));
    cv_.notify_one();
    return shared_fut;
}

void AsyncPagePrefetcher::schedule_prefetch_locked(std::size_t current_page) {
    const std::size_t total = image_entries_.size();

    for (std::size_t offset = 1; offset <= config_.prefetch_ahead; ++offset) {
        const std::size_t target = current_page + offset;
        if (target >= total) {
            break;
        }
        const PageCacheKey key{source_id_, target};
        if (!cache_.contains(key) && in_flight_.find(target) == in_flight_.end()) {
            // Closer pages get slightly higher priority.
            (void)schedule_page_locked(target, kPriorityPrefetchAhead - static_cast<int>(offset - 1));
        }
    }

    for (std::size_t offset = 1; offset <= config_.prefetch_behind; ++offset) {
        if (current_page < offset) {
            break;
        }
        const std::size_t target = current_page - offset;
        const PageCacheKey key{source_id_, target};
        if (!cache_.contains(key) && in_flight_.find(target) == in_flight_.end()) {
            (void)schedule_page_locked(target, kPriorityPrefetchBehind);
        }
    }
}

void AsyncPagePrefetcher::worker_loop() {
    while (true) {
        Job job;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this]() { return stopping_ || !queue_.empty(); });
            if (stopping_ && queue_.empty()) {
                return;
            }
            job = std::move(const_cast<Job&>(queue_.top()));
            queue_.pop();
            ++active_workers_;
        }

        DecodeResult result = DecodeResult::err(ErrorCode::InternalError, "Decode not run");
        if (!decoder_) {
            result = DecodeResult::err(ErrorCode::InternalError, "No image decoder configured");
        } else {
            auto raw_bytes = job.archive->read_entry_by_index(job.archive_entry_index);
            if (!raw_bytes) {
                result = DecodeResult::err(raw_bytes.error());
            } else {
                auto decoded = decoder_->decode(raw_bytes.value());
                if (!decoded) {
                    result = DecodeResult::err(decoded.error());
                } else {
                    auto img_ptr = std::make_shared<DecodedImage>(std::move(decoded.value()));
                    cache_.put(PageCacheKey{job.source_id, job.page_index}, img_ptr);
                    result = DecodeResult::ok(std::move(img_ptr));
                }
            }
        }

        {
            std::scoped_lock lock(mutex_);
            if (job.generation == generation_) {
                in_flight_.erase(job.page_index);
            }
            if (job.promise) {
                job.promise->set_value(std::move(result));
            }
            --active_workers_;
            if (queue_.empty() && active_workers_ == 0) {
                idle_cv_.notify_all();
            }
        }
    }
}

}  // namespace wakaru::media
