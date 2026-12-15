#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "wakaru/audio/audiobook_reader.hpp"
#include "wakaru/audio/audiobook_tracker.hpp"
#include "wakaru/db/migration.hpp"
#include "wakaru/db/sqlite_database.hpp"
#include "wakaru/db/sqlite_repositories.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using namespace wakaru;
using namespace wakaru::audio;
using namespace wakaru::db;

namespace {

void generate_synthetic_audiobook(const std::filesystem::path& output_path,
                                  const std::filesystem::path& ffmeta_path,
                                  const std::string& extra_codec_args) {
    const std::string cmd =
        "ffmpeg -y -v error -f lavfi -i anullsrc=r=44100:cl=mono -i \"" + ffmeta_path.string() +
        "\" -map 0:a -map_metadata 1 -map_chapters 1 -t 6 " + extra_codec_args + " \"" +
        output_path.string() + "\"";
    const int rc = std::system(cmd.c_str());
    REQUIRE(rc == 0);
    REQUIRE(std::filesystem::exists(output_path));
}

}  // namespace

TEST_CASE("FfmpegAudiobookReader reads metadata, duration, and chapters for MP3/M4B/FLAC/OGG/OPUS",
          "[audio][reader]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_audio";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const auto ffmeta = temp_dir / "chapters.ffmeta";
    {
        std::ofstream out(ffmeta, std::ios::binary | std::ios::trunc);
        out << ";FFMETADATA1\n"
            << "title=Wakaru Audio Test\n"
            << "artist=Test Author\n"
            << "album=Wakaru Series\n"
            << "[CHAPTER]\n"
            << "TIMEBASE=1/1000\n"
            << "START=0\n"
            << "END=3000\n"
            << "title=Opening Chapter\n"
            << "[CHAPTER]\n"
            << "TIMEBASE=1/1000\n"
            << "START=3000\n"
            << "END=6000\n"
            << "title=Second Chapter\n";
    }

    FfmpegAudiobookReader reader;

    struct FormatCase {
        std::string filename;
        std::string ffmpeg_args;
        bool expect_chapters;
    };

    const std::string vorbis_chapter_tags =
        "-metadata CHAPTER001=00:00:00.000 -metadata \"CHAPTER001NAME=Opening Chapter\" "
        "-metadata CHAPTER002=00:00:03.000 -metadata \"CHAPTER002NAME=Second Chapter\"";

    const std::vector<FormatCase> cases = {
        {"book.mp3", "-c:a libmp3lame -b:a 64k", true},
        {"book.m4b", "-c:a aac -b:a 64k -f ipod", true},
        {"book.flac", "-c:a flac " + vorbis_chapter_tags, true},
        {"book.ogg", "-c:a libvorbis -q:a 1 " + vorbis_chapter_tags, true},
        {"book.opus", "-ar 48000 -c:a libopus -b:a 48k", true},
    };

    for (const auto& tc : cases) {
        const auto file_path = temp_dir / tc.filename;
        generate_synthetic_audiobook(file_path, ffmeta, tc.ffmpeg_args);
        REQUIRE(reader.supports(file_path));

        auto meta_res = reader.read_metadata(file_path);
        REQUIRE(meta_res.is_ok());
        const auto& meta = meta_res.value();

        INFO("Testing audio format: " << tc.filename);
        REQUIRE(meta.title == "Wakaru Audio Test");
        REQUIRE(meta.author == "Test Author");
        REQUIRE(meta.duration_seconds == Catch::Approx(6.0).margin(0.3));
        REQUIRE(meta.sample_rate > 0);
        REQUIRE(meta.channels == 1);
        REQUIRE_FALSE(meta.codec.empty());

        if (tc.expect_chapters) {
            REQUIRE(meta.chapters.size() == 2);
            REQUIRE(meta.chapters[0].title == "Opening Chapter");
            REQUIRE(meta.chapters[0].start_seconds == Catch::Approx(0.0).margin(0.1));
            REQUIRE(meta.chapters[1].title == "Second Chapter");
            REQUIRE(meta.chapters[1].start_seconds == Catch::Approx(3.0).margin(0.1));
        }
    }

    // Unsupported & corrupted error handling.
    REQUIRE_FALSE(reader.supports(temp_dir / "note.txt"));
    REQUIRE(reader.read_metadata(temp_dir / "missing.mp3").error().code == ErrorCode::NotFound);

    const auto bad_mp3 = temp_dir / "corrupt.mp3";
    {
        std::ofstream out(bad_mp3, std::ios::binary);
        out << "NOT AN AUDIO FILE";
    }
    REQUIRE(reader.read_metadata(bad_mp3).is_err());

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("AudiobookTracker tracks chapters, skip, speed, sleep timer, and persists position",
          "[audio][tracker]") {
    SqliteDatabase db;
    REQUIRE(db.open(":memory:").is_ok());
    MigrationRunner runner(db);
    CoreMigrationProvider provider;
    REQUIRE(runner.migrate(provider).is_ok());

    SqliteLibraryRepository lib_repo(db);
    SqliteProgressRepository prog_repo(db);

    LibraryItem item;
    item.title = "Dune Audiobook";
    item.source_path = "/audio/dune.m4b";
    item.media_type = MediaType::Audiobook;
    const std::int64_t item_id = lib_repo.upsert(item).value().id;

    AudiobookMetadata meta;
    meta.title = "Dune";
    meta.duration_seconds = 300.0;
    meta.chapters = {
        AudioChapter{0, "Part 1", 0.0, 100.0},
        AudioChapter{1, "Part 2", 100.0, 200.0},
        AudioChapter{2, "Part 3", 200.0, 300.0},
    };

    AudiobookTracker tracker(prog_repo);
    auto st0 = tracker.load_book(item_id, meta);
    REQUIRE(st0.is_ok());
    REQUIRE(st0.value().position_seconds == Catch::Approx(0.0));
    REQUIRE(st0.value().current_chapter_index == 0);

    // Jump to chapter 1 and skip forward/backward.
    REQUIRE(tracker.jump_to_chapter(1).value().position_seconds == Catch::Approx(100.0));
    REQUIRE(tracker.skip_forward(15.0).value().position_seconds == Catch::Approx(115.0));
    REQUIRE(tracker.skip_backward(10.0).value().position_seconds == Catch::Approx(105.0));

    // Playback speed validation (0.5x - 3.0x).
    REQUIRE(tracker.set_speed(0.25).is_err());
    REQUIRE(tracker.set_speed(3.5).is_err());
    REQUIRE(tracker.set_speed(1.5).value() == Catch::Approx(1.5));

    // Sleep timer triggers accurately while scaling position by playback_speed.
    tracker.set_sleep_timer(20.0);
    auto tick1 = tracker.advance_playback(10.0);  // +15s audio (105 -> 120), 10s sleep left
    REQUIRE(tick1.is_ok());
    REQUIRE_FALSE(tick1.value());
    REQUIRE(tracker.state().position_seconds == Catch::Approx(120.0));
    REQUIRE(tracker.state().sleep_timer_remaining_seconds.value() == Catch::Approx(10.0));

    auto tick2 = tracker.advance_playback(15.0);  // only 10s left -> +15s audio (120 -> 135), expired!
    REQUIRE(tick2.is_ok());
    REQUIRE(tick2.value() == true);
    REQUIRE(tracker.state().position_seconds == Catch::Approx(135.0));
    REQUIRE_FALSE(tracker.state().sleep_timer_remaining_seconds.has_value());

    // Save and reload in a fresh tracker to verify persistence.
    REQUIRE(tracker.save_progress().is_ok());

    AudiobookTracker reloaded(prog_repo);
    auto st_reloaded = reloaded.load_book(item_id, meta);
    REQUIRE(st_reloaded.is_ok());
    REQUIRE(st_reloaded.value().position_seconds == Catch::Approx(135.0));
    REQUIRE(st_reloaded.value().current_chapter_index == 1);
}
