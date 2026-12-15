#include "wakaru/media/lru_page_cache.hpp"

namespace wakaru::media {

LruPageCache::LruPageCache(std::size_t max_bytes) : max_bytes_(max_bytes) {}

std::shared_ptr<const DecodedImage> LruPageCache::get(const PageCacheKey& key) {
    std::scoped_lock lock(mutex_);
    const auto it = index_.find(key);
    if (it == index_.end()) {
        ++misses_;
        return nullptr;
    }

    ++hits_;
    lru_list_.splice(lru_list_.begin(), lru_list_, it->second);
    return it->second->image;
}

std::shared_ptr<const DecodedImage> LruPageCache::peek(const PageCacheKey& key) const {
    std::scoped_lock lock(mutex_);
    const auto it = index_.find(key);
    if (it == index_.end()) {
        return nullptr;
    }
    return it->second->image;
}

bool LruPageCache::put(const PageCacheKey& key, std::shared_ptr<const DecodedImage> image) {
    if (!image) {
        return false;
    }

    const std::size_t item_bytes = image->memory_bytes();

    std::scoped_lock lock(mutex_);
    if (item_bytes > max_bytes_) {
        return false;
    }

    const auto existing = index_.find(key);
    if (existing != index_.end()) {
        bytes_used_ -= existing->second->bytes;
        existing->second->image = std::move(image);
        existing->second->bytes = item_bytes;
        bytes_used_ += item_bytes;
        lru_list_.splice(lru_list_.begin(), lru_list_, existing->second);
        evict_until_within_limit();
        return true;
    }

    lru_list_.push_front(Node{key, std::move(image), item_bytes});
    index_.emplace(key, lru_list_.begin());
    bytes_used_ += item_bytes;

    evict_until_within_limit();
    return true;
}

bool LruPageCache::contains(const PageCacheKey& key) const {
    std::scoped_lock lock(mutex_);
    return index_.find(key) != index_.end();
}

bool LruPageCache::erase(const PageCacheKey& key) {
    std::scoped_lock lock(mutex_);
    const auto it = index_.find(key);
    if (it == index_.end()) {
        return false;
    }
    bytes_used_ -= it->second->bytes;
    lru_list_.erase(it->second);
    index_.erase(it);
    return true;
}

void LruPageCache::erase_source(std::string_view source_id) {
    std::scoped_lock lock(mutex_);
    for (auto it = lru_list_.begin(); it != lru_list_.end();) {
        if (it->key.source_id == source_id) {
            bytes_used_ -= it->bytes;
            index_.erase(it->key);
            it = lru_list_.erase(it);
        } else {
            ++it;
        }
    }
}

void LruPageCache::clear() {
    std::scoped_lock lock(mutex_);
    lru_list_.clear();
    index_.clear();
    bytes_used_ = 0;
}

void LruPageCache::set_max_bytes(std::size_t max_bytes) {
    std::scoped_lock lock(mutex_);
    max_bytes_ = max_bytes;
    evict_until_within_limit();
}

PageCacheStats LruPageCache::stats() const {
    std::scoped_lock lock(mutex_);
    return PageCacheStats{
        .entry_count = lru_list_.size(),
        .bytes_used = bytes_used_,
        .max_bytes = max_bytes_,
        .hits = hits_,
        .misses = misses_,
        .evictions = evictions_,
    };
}

void LruPageCache::evict_until_within_limit() {
    while (bytes_used_ > max_bytes_ && !lru_list_.empty()) {
        const auto& victim = lru_list_.back();
        bytes_used_ -= victim.bytes;
        index_.erase(victim.key);
        lru_list_.pop_back();
        ++evictions_;
    }
}

}  // namespace wakaru::media
