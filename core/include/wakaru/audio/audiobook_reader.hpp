#pragma once

#include "wakaru/core/result.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace wakaru::audio {

struct AudioChapter {
    std::size_t index = 0;
    std::string title;
    double start_seconds = 0.0;
    double end_seconds = 0.0;
};

struct AudiobookMetadata {
    std::string title;
    std::string author;
    std::string album;
    std::string narrator;
    std::string codec;
    double duration_seconds = 0.0;
    int sample_rate = 0;
    int channels = 0;
    std::int64_t bitrate = 0;
    std::vector<AudioChapter> chapters;

    [[nodiscard]] std::optional<std::size_t> chapter_index_at(double seconds) const noexcept;
};

[[nodiscard]] bool is_supported_audiobook_extension(std::string_view ext) noexcept;

class IAudiobookReader {
public:
    virtual ~IAudiobookReader() = default;

    [[nodiscard]] virtual bool supports(const std::filesystem::path& path) const = 0;
    [[nodiscard]] virtual Result<AudiobookMetadata> read_metadata(
        const std::filesystem::path& path) const = 0;
};

class FfmpegAudiobookReader final : public IAudiobookReader {
public:
    FfmpegAudiobookReader() = default;
    ~FfmpegAudiobookReader() override = default;

    [[nodiscard]] bool supports(const std::filesystem::path& path) const override;
    [[nodiscard]] Result<AudiobookMetadata> read_metadata(
        const std::filesystem::path& path) const override;
};

}  // namespace wakaru::audio
