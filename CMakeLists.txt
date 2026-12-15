cmake_minimum_required(VERSION 3.21)

project(wakaru
    VERSION 0.1.0
    DESCRIPTION "Local-first high-performance manga, book, document, and audiobook reader & translator"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(WAKARU_BUILD_TESTS "Build Catch2 unit tests" ON)
option(WAKARU_BUILD_DESKTOP "Build Qt 6 / QML desktop & Android application" ON)
option(WAKARU_BUILD_MOBILE_FFI "Build Mobile C FFI shared library (Android NDK / Flutter / JNI)" ON)

add_subdirectory(core)

if(WAKARU_BUILD_DESKTOP)
    add_subdirectory(desktop)
endif()

if(WAKARU_BUILD_MOBILE_FFI)
    add_subdirectory(mobile)
endif()

if(WAKARU_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
