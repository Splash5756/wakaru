#pragma once

#include "wakaru/core/result.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace wakaru::media {

enum class ImageFormat {
    Unknown = 0,
    Png,
    Jpeg,
    WebP,
    Avif,
};

struct DecodedImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t stride = 0;  // Always width * 4 (RGBA8888)
    std::vector<std::uint8_t> rgba_pixels;

    [[nodiscard]] std::size_t memory_bytes() const noexcept {
        return rgba_pixels.size();
    }

    [[nodiscard]] bool empty() const noexcept {
        return width == 0 || height == 0 || rgba_pixels.empty();
    }
};

[[nodiscard]] ImageFormat detect_image_format(std::span<const std::uint8_t> bytes) noexcept;

class IImageDecoder {
public:
    virtual ~IImageDecoder() = default;

    [[nodiscard]] virtual bool can_decode(std::span<const std::uint8_t> bytes) const noexcept = 0;
    [[nodiscard]] virtual Result<DecodedImage> decode(
        std::span<const std::uint8_t> encoded_bytes) const = 0;
};

class NativeImageDecoder final : public IImageDecoder {
public:
    explicit NativeImageDecoder(std::uint32_t max_dimension = 16384u) noexcept
        : max_dimension_(max_dimension) {}

    [[nodiscard]] bool can_decode(std::span<const std::uint8_t> bytes) const noexcept override;
    [[nodiscard]] Result<DecodedImage> decode(
        std::span<const std::uint8_t> encoded_bytes) const override;

private:
    [[nodiscard]] Result<DecodedImage> decode_png(std::span<const std::uint8_t> data) const;
    [[nodiscard]] Result<DecodedImage> decode_jpeg(std::span<const std::uint8_t> data) const;
    [[nodiscard]] Result<DecodedImage> decode_webp(std::span<const std::uint8_t> data) const;
    [[nodiscard]] Result<DecodedImage> decode_avif(std::span<const std::uint8_t> data) const;

    std::uint32_t max_dimension_;
};

}  // namespace wakaru::media
