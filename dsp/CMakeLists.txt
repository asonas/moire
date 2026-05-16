cmake_minimum_required(VERSION 3.24)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
project(moire_dsp CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(moire_dsp STATIC)
target_include_directories(moire_dsp PUBLIC include)
target_compile_options(moire_dsp PRIVATE
  -Wall -Wextra -Wpedantic -Werror
)

# ソースが追加されるまで INTERFACE 扱いを避けるためダミーソースを当てる
target_sources(moire_dsp PRIVATE include/moire/version.hpp)
set_source_files_properties(include/moire/version.hpp PROPERTIES HEADER_FILE_ONLY TRUE)
# 空 lib を作るためのプレースホルダ
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/dummy.cpp "namespace moire { void _dummy() {} }\n")
target_sources(moire_dsp PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/dummy.cpp)

enable_testing()
add_subdirectory(tests)
