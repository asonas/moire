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

target_sources(moire_dsp
  PRIVATE
    src/wav_io.cpp
    src/oscillator.cpp
    src/fft.cpp
    src/mipmap.cpp
    src/wavetable_store.cpp
    src/wavetable_voice.cpp
    src/synth.cpp
    src/envelope.cpp
    src/filter.cpp
    src/lfo.cpp
    src/scope_capture.cpp
    src/distortion.cpp
    src/lfo_curve.cpp
)
target_sources(moire_dsp PRIVATE
  include/moire/version.hpp
  include/moire/wav_io.hpp
  include/moire/sine_table.hpp
  include/moire/frame_constants.hpp
  include/moire/oscillator.hpp
  include/moire/fft.hpp
  include/moire/mipmap.hpp
  include/moire/wavetable_store.hpp
  include/moire/wavetable_voice.hpp
  include/moire/synth.hpp
  include/moire/envelope.hpp
  include/moire/filter.hpp
  include/moire/lfo.hpp
  include/moire/scope_capture.hpp
  include/moire/distortion.hpp
  include/moire/lfo_curve.hpp
)
set_source_files_properties(
  include/moire/version.hpp
  include/moire/wav_io.hpp
  include/moire/sine_table.hpp
  include/moire/frame_constants.hpp
  include/moire/oscillator.hpp
  include/moire/fft.hpp
  include/moire/mipmap.hpp
  include/moire/wavetable_store.hpp
  include/moire/wavetable_voice.hpp
  include/moire/synth.hpp
  include/moire/envelope.hpp
  include/moire/filter.hpp
  include/moire/lfo.hpp
  include/moire/scope_capture.hpp
  include/moire/distortion.hpp
  include/moire/lfo_curve.hpp
  PROPERTIES HEADER_FILE_ONLY TRUE
)

add_executable(moire_render tools/render_wav.cpp)
target_link_libraries(moire_render PRIVATE moire_dsp)
target_compile_options(moire_render PRIVATE -Wall -Wextra -Wpedantic)

enable_testing()
add_subdirectory(tests)
