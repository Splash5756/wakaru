#include <catch2/catch_test_macros.hpp>

#include "wakaru/core/hash_utils.hpp"
#include "wakaru/core/natural_sort.hpp"
#include "wakaru/core/result.hpp"
#include "wakaru/core/types.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

TEST_CASE("Result<T> carries values and errors cleanly", "[core][result]") {
    const auto ok = wakaru::Result<int>::ok(42);
    REQUIRE(ok.is_ok());
    REQUIRE_FALSE(ok.is_err());
    REQUIRE(static_cast<bool>(ok));
    REQUIRE(ok.value() == 42);
    REQUIRE(ok.value_or(0) == 42);

    const auto err = wakaru::Result<int>::err(wakaru::ErrorCode::NotFound, "missing");
    REQUIRE(err.is_err());
    REQUIRE_FALSE(err.is_ok());
    REQUIRE_FALSE(static_cast<bool>(err));
    REQUIRE(err.error().code == wakaru::ErrorCode::NotFound);
    REQUIRE(err.error().message == "missing");
    REQUIRE(err.value_or(99) == 99);

    const auto void_ok = wakaru::Result<void>::ok();
    REQUIRE(void_ok.is_ok());
    const auto void_err = wakaru::Result<void>::err(wakaru::ErrorCode::IoError, "disk");
    REQUIRE(void_err.is_err());
    REQUIRE(void_err.error().code == wakaru::ErrorCode::IoError);
}

TEST_CASE("Natural sort orders manga chapters and pages naturally", "[core][natural_sort]") {
    std::vector<std::string> items = {
        "ch10_page2.jpg",
        "ch2_page10.jpg",
        "ch2_page2.jpg",
        "ch2_page1.jpg",
        "Ch1_page100.jpg",
        "ch1_page20.jpg",
        "ch1_page3.jpg",
    };

    std::sort(items.begin(), items.end(), wakaru::natural_less);

    REQUIRE(items == std::vector<std::string>{
        "ch1_page3.jpg",
        "ch1_page20.jpg",
        "Ch1_page100.jpg",
        "ch2_page1.jpg",
        "ch2_page2.jpg",
        "ch2_page10.jpg",
        "ch10_page2.jpg",
    });
}

TEST_CASE("Natural sort satisfies strict weak ordering with leading zeros and case", "[core][natural_sort]") {
    std::vector<std::string> items = {"page01.png", "page1.png", "Page1.png", "page001.png", "page2.png"};
    std::sort(items.begin(), items.end(), wakaru::natural_less);

    for (std::size_t i = 0; i < items.size(); ++i) {
        REQUIRE_FALSE(wakaru::natural_less(items[i], items[i]));
        for (std::size_t j = i + 1; j < items.size(); ++j) {
            REQUIRE(wakaru::natural_less(items[i], items[j]));
            REQUIRE_FALSE(wakaru::natural_less(items[j], items[i]));
        }
    }
}

TEST_CASE("SHA-256 matches standard NIST test vectors", "[core][hash]") {
    REQUIRE(wakaru::sha256_hex("") ==
            "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    REQUIRE(wakaru::sha256_hex("abc") ==
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST_CASE("File fingerprint detects file changes reliably", "[core][hash]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_hash";
    std::filesystem::create_directories(temp_dir);
    const auto file_path = temp_dir / "sample.bin";

    {
        std::ofstream out(file_path, std::ios::binary);
        out << "wakaru sample payload";
    }
    const auto fp1 = wakaru::compute_file_fingerprint(file_path);
    REQUIRE(fp1.is_ok());
    REQUIRE(fp1.value().size() == 64);

    {
        std::ofstream out(file_path, std::ios::binary);
        out << "wakaru sample payload modified";
    }
    const auto fp2 = wakaru::compute_file_fingerprint(file_path);
    REQUIRE(fp2.is_ok());
    REQUIRE(fp1.value() != fp2.value());

    std::filesystem::remove_all(temp_dir);
}
