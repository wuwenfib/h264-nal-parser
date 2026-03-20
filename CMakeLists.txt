cmake_minimum_required(VERSION 3.16)
project(h264_nal_parser LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# 编译选项：开启严格警告 + 调试符号
if(MSVC)
    add_compile_options(/W4 /wd4100 /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Wno-unused-parameter)
endif()

include_directories(include)

# ── 主可执行文件 ──────────────────────────────────────────────────────────────
add_executable(h264_parser src/main.cpp)
target_include_directories(h264_parser PRIVATE include)

# ── 单元测试（需要 Google Test）──────────────────────────────────────────────
find_package(GTest QUIET)
if(GTest_FOUND)
    enable_testing()
    add_executable(test_parser test/test_parser.cpp)
    target_include_directories(test_parser PRIVATE include)
    target_link_libraries(test_parser GTest::gtest GTest::gtest_main)
    add_test(NAME ParserTests COMMAND test_parser)
    message(STATUS "Google Test found – unit tests enabled")
else()
    message(WARNING "Google Test not found – skipping unit tests")
endif()

# ── 安装目标 ──────────────────────────────────────────────────────────────────
install(TARGETS h264_parser DESTINATION bin)
install(DIRECTORY include/ DESTINATION include/h264_parser)
