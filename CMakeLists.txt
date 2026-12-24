cmake_minimum_required(VERSION 3.20)
project(xxdpp LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_ASAN "Build xxdpp with AddressSanitizer" OFF)

add_executable(xxdpp
  src/dump.cpp
  src/file.cpp
  src/main.cpp
  src/options.cpp
  src/revert.cpp)
if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  target_compile_options(xxdpp PRIVATE /W4 /EHsc)
else()
  target_compile_options(xxdpp PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
endif()
if(ENABLE_ASAN)
  target_compile_options(xxdpp PRIVATE -fsanitize=address)
  target_link_options(xxdpp PRIVATE -fsanitize=address)
endif()

# The unmodified original, used only as a reference by the tests.
add_executable(xxd_original third_party/xxd/xxd.c)

if(WIN32)
  target_compile_definitions(xxdpp PRIVATE
    _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
  target_compile_definitions(xxd_original PRIVATE WIN32
    _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
else()
  target_compile_definitions(xxd_original PRIVATE UNIX)
endif()

enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
foreach(suite styles layout mixed options revert)
  add_test(NAME ${suite} COMMAND Python3::Interpreter
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare.py ${suite}
    $<TARGET_FILE:xxd_original> $<TARGET_FILE:xxdpp>)
endforeach()
