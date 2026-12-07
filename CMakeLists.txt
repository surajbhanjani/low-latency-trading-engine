cmake_minimum_required(VERSION 3.20)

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

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(CompilerWarnings)

add_executable(hft_sim src/main.cpp)
hft_set_warnings(hft_sim)
hft_enable_sanitizers(hft_sim)
