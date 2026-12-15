#include "wakaru/audio/audiobook_reader.hpp"

#include "wakaru/core/natural_sort.hpp"

#if !defined(WAKARU_ENABLE_FFMPEG) || WAKARU_ENABLE_FFMPEG
extern "C" {
#include <libavcodec/codec_id.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/dict.h>
#include <libavutil/log.h>
}
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>

namespace wakaru::audio {

namespace {

#if !defined(WAKARU_ENABLE_FFMPEG) || WAKARU_ENABLE_FFMPEG
struct AvFormatDeleter {
    void operator()(AVFormatContext* ctx) const noexcept {
        if (ctx != nullptr) {
            avformat_close_input(&ctx);
        }
    }
};

using AvFormatPtr = std::unique_ptr<AVFormatContext, AvFormatDeleter>;

std::string get_tag(const AVDictionary* dict, const char* key) {
    if (dict == nullptr) {
        return {};
    }
    const AVDictionaryEntry* entry = av_dict_get(dict, key, nullptr, 0);
    if (entry == nullptr || entry->value == nullptr) {
        return {};
    }
    return std::string(entry->value);
}

std::string get_first_tag(const AVDictionary* primary,
                          const AVDictionary* secondary,
                          std::initializer_list<const char*> keys) {
    for (const char* k : keys) {
        if (auto v = get_tag(primary, k); !v.empty()) {
            return v;
        }
        if (auto v = get_tag(secondary, k); !v.empty()) {
            return v;
        }
    }
    return {};
}

std::optional<double> parse_hhmmss_timestamp(const std::string& text) {
    int h = 0;
    int m = 0;
    double s = 0.0;
    if (std::sscanf(text.c_str(), "%d:%d:%lf", &h, &m, &s) == 3) {
        return static_cast<double>(h) * 3600.0 + static_cast<double>(m) * 60.0 + s;
    }
    return std::nullopt;
}

void parse_vorbis_chapter_tags(const AVDictionary* dict,
                               double total_duration,
                               std::vector<AudioChapter>& out) {
    if (dict == nullptr) {
        return;
    }
    std::map<std::string, double> starts;
    std::map<std::string, std::string> names;

    const AVDictionaryEntry* tag = nullptr;
    while ((tag = av_dict_get(dict, "", tag, AV_DICT_IGNORE_SUFFIX)) != nullptr) {
        if (tag->key == nullptr || tag->value == nullptr) continue;
        const std::string key = to_lower_ascii(tag->key);
        if (key.rfind("chapter", 0) != 0 || key.size() < 10) continue;

        const std::string rest = key.substr(7);
        if (rest.size() == 3 && std::isdigit(static_cast<unsigned char>(rest[0])) &&
            std::isdigit(static_cast<unsigned char>(rest[1])) &&
            std::isdigit(static_cast<unsigned char>(rest[2]))) {
            if (auto ts = parse_hhmmss_timestamp(tag->value); ts.has_value()) {
                starts[rest] = *ts;
            }
        } else if (rest.size() == 7 && rest.substr(3) == "name") {
            names[rest.substr(0, 3)] = tag->value;
        }
    }

    if (starts.empty()) {
        return;
    }

    std::vector<std::pair<std::string, double>> ordered(starts.begin(), starts.end());
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        AudioChapter ch;
        ch.index = i;
        ch.start_seconds = ordered[i].second;
        ch.end_seconds = (i + 1 < ordered.size()) ? ordered[i + 1].second : total_duration;
        const auto name_it = names.find(ordered[i].first);
        ch.title = (name_it != names.end() && !name_it->second.empty())
                       ? name_it->second
                       : ("Chapter " + std::to_string(i + 1));
        out.push_back(std::move(ch));
    }
}
#endif

}  // namespace

std::optional<std::size_t> AudiobookMetadata::chapter_index_at(double seconds) const noexcept {
    if (chapters.empty()) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < chapters.size(); ++i) {
        const auto& ch = chapters[i];
        const bool after_start = seconds + 1e-6 >= ch.start_seconds;
        const bool before_end =
            (i + 1 == chapters.size()) ? true : (seconds < ch.end_seconds - 1e-6);
        if (after_start && before_end) {
            return i;
        }
    }
    return 0;
}

bool is_supported_audiobook_extension(std::string_view ext) noexcept {
    const std::string lower = to_lower_ascii(ext);
    return lower == ".mp3" || lower == ".m4b" || lower == ".flac" || lower == ".ogg" ||
           lower == ".opus";
}

bool FfmpegAudiobookReader::supports(const std::filesystem::path& path) const {
    return is_supported_audiobook_extension(extension_lower(path));
}

Result<AudiobookMetadata> FfmpegAudiobookReader::read_metadata(
    const std::filesystem::path& path) const {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return Result<AudiobookMetadata>::err(ErrorCode::NotFound,
                                              "Audiobook file not found: " + path.string());
    }
    if (!supports(path)) {
        return Result<AudiobookMetadata>::err(
            ErrorCode::UnsupportedFormat,
            "Unsupported audiobook format: " + extension_lower(path));
    }

#if defined(WAKARU_ENABLE_FFMPEG) && !WAKARU_ENABLE_FFMPEG
    AudiobookMetadata meta;
    meta.title = path.stem().string();
    std::string ext = extension_lower(path);
    if (!ext.empty() && ext.front() == '.') ext.erase(ext.begin());
    meta.codec = ext;
    return Result<AudiobookMetadata>::ok(std::move(meta));
#else
    av_log_set_level(AV_LOG_QUIET);

    AVFormatContext* raw_ctx = nullptr;
    if (avformat_open_input(&raw_ctx, path.string().c_str(), nullptr, nullptr) < 0 ||
        raw_ctx == nullptr) {
        return Result<AudiobookMetadata>::err(ErrorCode::CorruptedData,
                                              "Failed to open audio container: " + path.string());
    }
    AvFormatPtr ctx(raw_ctx);

    if (avformat_find_stream_info(ctx.get(), nullptr) < 0) {
        return Result<AudiobookMetadata>::err(ErrorCode::CorruptedData,
                                              "Failed to inspect audio stream info: " +
                                                  path.string());
    }

    int audio_stream_idx = -1;
    for (unsigned int i = 0; i < ctx->nb_streams; ++i) {
        if (ctx->streams[i] != nullptr && ctx->streams[i]->codecpar != nullptr &&
            ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            audio_stream_idx = static_cast<int>(i);
            break;
        }
    }
    if (audio_stream_idx < 0) {
        return Result<AudiobookMetadata>::err(ErrorCode::CorruptedData,
                                              "No audio stream found in: " + path.string());
    }

    const AVStream* stream = ctx->streams[audio_stream_idx];
    const AVCodecParameters* codecpar = stream->codecpar;

    AudiobookMetadata meta;
    meta.sample_rate = codecpar->sample_rate;
    meta.channels = codecpar->ch_layout.nb_channels;
    meta.bitrate = (ctx->bit_rate > 0) ? ctx->bit_rate : codecpar->bit_rate;

    if (ctx->duration != AV_NOPTS_VALUE && ctx->duration > 0) {
        meta.duration_seconds = static_cast<double>(ctx->duration) / static_cast<double>(AV_TIME_BASE);
    } else if (stream->duration != AV_NOPTS_VALUE && stream->duration > 0) {
        meta.duration_seconds = static_cast<double>(stream->duration) * av_q2d(stream->time_base);
    }

    const char* cname = avcodec_get_name(codecpar->codec_id);
    if (cname != nullptr) {
        meta.codec = cname;
    }

    const AVDictionary* cmeta = ctx->metadata;
    const AVDictionary* smeta = stream->metadata;
    meta.title = get_first_tag(cmeta, smeta, {"title", "TITLE"});
    if (meta.title.empty()) {
        meta.title = path.stem().string();
    }
    meta.author = get_first_tag(cmeta, smeta, {"artist", "album_artist", "author"});
    meta.album = get_first_tag(cmeta, smeta, {"album"});
    meta.narrator = get_first_tag(cmeta, smeta, {"composer", "narrator", "performer"});

    // Extract container chapters (M4B, MP3 ID3v2 CHAP, OGG/OPUS/FLAC when parsed by FFmpeg).
    for (unsigned int i = 0; i < ctx->nb_chapters; ++i) {
        const AVChapter* av_ch = ctx->chapters[i];
        if (av_ch == nullptr) continue;

        AudioChapter ch;
        ch.index = meta.chapters.size();
        ch.start_seconds = std::max(0.0, static_cast<double>(av_ch->start) * av_q2d(av_ch->time_base));
        ch.end_seconds = std::max(ch.start_seconds,
                                  static_cast<double>(av_ch->end) * av_q2d(av_ch->time_base));
        ch.title = get_tag(av_ch->metadata, "title");
        if (ch.title.empty()) {
            ch.title = "Chapter " + std::to_string(ch.index + 1);
        }
        meta.chapters.push_back(std::move(ch));
    }

    // Fallback for Vorbis/Opus/FLAC CHAPTERxxx metadata tags if container didn't expose AVChapters.
    if (meta.chapters.empty()) {
        parse_vorbis_chapter_tags(cmeta, meta.duration_seconds, meta.chapters);
        if (meta.chapters.empty()) {
            parse_vorbis_chapter_tags(smeta, meta.duration_seconds, meta.chapters);
        }
    }

    std::sort(meta.chapters.begin(), meta.chapters.end(),
              [](const AudioChapter& a, const AudioChapter& b) {
                  return a.start_seconds < b.start_seconds;
              });
    for (std::size_t i = 0; i < meta.chapters.size(); ++i) {
        meta.chapters[i].index = i;
    }

    return Result<AudiobookMetadata>::ok(std::move(meta));
#endif
}

}  // namespace wakaru::audio
