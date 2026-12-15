#pragma once

#include "wakaru/media/image_decoder.hpp"

#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace wakaru::media {

struct PageCacheKey {
    std::string source_id;
    std::size_t page_index = 0;

    bool operator==(const PageCacheKey&) const = default;
};

struct PageCacheKeyHash {
    std::size_t operator()(const PageCacheKey& key) const noexcept {
        const std::size_t h1 = std::hash<std::string>{}(key.source_id);
        const std::size_t h2 = std::hash<std::size_t>{}(key.page_index);
        return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
    }
};

struct PageCacheStats {
    std::size_t entry_count = 0;
    std::size_t bytes_used = 0;
    std::size_t max_bytes = 0;
    std::uint64_t hits = 0;
    std::uint64_t misses = 0;
    std::uint64_t evictions = 0;
};

class LruPageCache {
public:
    explicit LruPageCache(std::size_t max_bytes = 256u * 1024u * 1024u);

    [[nodiscard]] std::shared_ptr<const DecodedImage> get(const PageCacheKey& key);
    [[nodiscard]] std::shared_ptr<const DecodedImage> peek(const PageCacheKey& key) const;

    // Inserts or replaces an entry while strictly enforcing max_bytes.
    // Returns false if image exceeds max_bytes and cannot be cached.
    bool put(const PageCacheKey& key, std::shared_ptr<const DecodedImage> image);

    [[nodiscard]] bool contains(const PageCacheKey& key) const;
    bool erase(const PageCacheKey& key);
    void erase_source(std::string_view source_id);
    void clear();
    void set_max_bytes(std::size_t max_bytes);

    [[nodiscard]] PageCacheStats stats() const;

private:
    struct Node {
        PageCacheKey key;
        std::shared_ptr<const DecodedImage> image;
        std::size_t bytes = 0;
    };

    void evict_until_within_limit();

    mutable std::mutex mutex_;
    std::size_t max_bytes_ = 0;
    std::size_t bytes_used_ = 0;
    std::uint64_t hits_ = 0;
    std::uint64_t misses_ = 0;
    std::uint64_t evictions_ = 0;

    std::list<Node> lru_list_;  // Front = MRU, Back = LRU
    std::unordered_map<PageCacheKey, std::list<Node>::iterator, PageCacheKeyHash> index_;
};

}  // namespace wakaru::media
