include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Newer Clang flags a char8_t->char32_t conversion inside GoogleTest itself.
# Silence it on the third-party targets only; our own targets keep full warnings.
include(CheckCXXCompilerFlag)
check_cxx_compiler_flag(-Wno-character-conversion HFT_HAS_WNO_CHARACTER_CONVERSION)
if(HFT_HAS_WNO_CHARACTER_CONVERSION)
    target_compile_options(gtest PRIVATE -Wno-character-conversion)
    target_compile_options(gtest_main PRIVATE -Wno-character-conversion)
endif()

include(GoogleTest)

add_executable(hft_unit_tests
    unit/types_test.cpp
    unit/order_validation_test.cpp
    unit/events_test.cpp
    unit/order_book_test.cpp
    unit/matching_engine_test.cpp
    unit/replay_test.cpp)
target_link_libraries(hft_unit_tests PRIVATE hft::core GTest::gtest_main)
hft_set_warnings(hft_unit_tests)
hft_enable_sanitizers(hft_unit_tests)

gtest_discover_tests(hft_unit_tests DISCOVERY_MODE PRE_TEST)
