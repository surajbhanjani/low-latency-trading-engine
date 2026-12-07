cmake_minimum_required(VERSION 3.25)

project(hft_engine
    VERSION 0.1.0
    DESCRIPTION "Educational low-latency trading engine simulator"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(HFT_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(HFT_ENABLE_SANITIZERS "Build with AddressSanitizer and UBSan" OFF)
option(HFT_BUILD_TESTS "Build unit tests (fetches GoogleTest)" ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)

# Core domain library (header-only for now; becomes a static library once
# order book / matching sources are added).
add_library(hft_core INTERFACE)
add_library(hft::core ALIAS hft_core)
target_include_directories(hft_core INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(hft_core INTERFACE cxx_std_20)

add_executable(hft_sim src/main.cpp)
target_link_libraries(hft_sim PRIVATE hft::core)
hft_set_warnings(hft_sim)
hft_enable_sanitizers(hft_sim)

if(HFT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
