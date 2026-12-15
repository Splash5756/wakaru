find_package(Catch2 3 QUIET)

if(NOT Catch2_FOUND)
    include(FetchContent)
    set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "Avoid network checks when Catch2 is already fetched")
    FetchContent_Declare(
        Catch2
        URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.8.1.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()

include(Catch)

find_package(PNG REQUIRED)
find_package(JPEG REQUIRED)
find_package(PkgConfig QUIET)

find_package(WebP CONFIG QUIET)
if(TARGET WebP::webp)
    set(WAKARU_TEST_WEBP_TARGET WebP::webp)
else()
    pkg_check_modules(TEST_WEBP REQUIRED IMPORTED_TARGET libwebp)
    set(WAKARU_TEST_WEBP_TARGET PkgConfig::TEST_WEBP)
endif()

find_package(libavif CONFIG QUIET)
if(TARGET avif)
    set(WAKARU_TEST_AVIF_TARGET avif)
else()
    pkg_check_modules(TEST_AVIF REQUIRED IMPORTED_TARGET libavif)
    set(WAKARU_TEST_AVIF_TARGET PkgConfig::TEST_AVIF)
endif()

add_executable(wakaru_tests
    test_core_utils.cpp
    test_database.cpp
    test_archive.cpp
    test_library.cpp
    test_media.cpp
    test_document.cpp
    test_audio.cpp
    test_services.cpp
    test_translation.cpp
    test_source.cpp
)

target_link_libraries(wakaru_tests
    PRIVATE
        wakaru::core
        Catch2::Catch2WithMain
        PNG::PNG
        JPEG::JPEG
        ${WAKARU_TEST_WEBP_TARGET}
        ${WAKARU_TEST_AVIF_TARGET}
)

target_compile_features(wakaru_tests PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(wakaru_tests PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(wakaru_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(wakaru_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

catch_discover_tests(wakaru_tests)

if(WAKARU_BUILD_MOBILE_FFI)
    add_executable(wakaru_mobile_ffi_tests
        test_mobile_ffi.cpp
    )

    target_link_libraries(wakaru_mobile_ffi_tests
        PRIVATE
            wakaru::mobile_ffi
            Catch2::Catch2WithMain
            PNG::PNG
    )

    target_compile_features(wakaru_mobile_ffi_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(wakaru_mobile_ffi_tests PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(wakaru_mobile_ffi_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    catch_discover_tests(wakaru_mobile_ffi_tests)
endif()

if(WAKARU_BUILD_DESKTOP)
    add_executable(wakaru_desktop_tests
        test_desktop_bridges.cpp
    )

    target_link_libraries(wakaru_desktop_tests
        PRIVATE
            wakaru::desktop_lib
            wakaru_desktop_libplugin
            Catch2::Catch2
    )

    target_compile_features(wakaru_desktop_tests PRIVATE cxx_std_20)

    if(MSVC)
        target_compile_options(wakaru_desktop_tests PRIVATE /W4 /permissive- /utf-8)
        target_compile_definitions(wakaru_desktop_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    else()
        target_compile_options(wakaru_desktop_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()

    catch_discover_tests(wakaru_desktop_tests
        PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()
