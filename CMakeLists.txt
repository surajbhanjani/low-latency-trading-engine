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

# Core domain library. Headers stay under include/hft; the book and matcher
# are compiled once and linked into the simulator and the tests.
add_library(hft_core STATIC
    src/order_book.cpp
    src/matching_engine.cpp
    src/event_source.cpp
    src/event_log.cpp)
add_library(hft::core ALIAS hft_core)
target_include_directories(hft_core PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_features(hft_core PUBLIC cxx_std_20)
hft_set_warnings(hft_core)
hft_enable_sanitizers(hft_core)

add_executable(hft_sim src/main.cpp)
target_link_libraries(hft_sim PRIVATE hft::core)
hft_set_warnings(hft_sim)
hft_enable_sanitizers(hft_sim)

if(HFT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
