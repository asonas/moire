include(FetchContent)

FetchContent_Declare(
  doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG        v2.4.11
)
FetchContent_MakeAvailable(doctest)

add_executable(moire_tests
  test_smoke.cpp
  test_wav_io.cpp
  test_sine_table.cpp
  test_oscillator.cpp
  test_fft.cpp
  test_mipmap.cpp
  test_oscillator_antialias.cpp
  test_wavetable_store.cpp
  test_wavetable_voice.cpp
  test_synth.cpp
  test_envelope.cpp
  test_soft_clip.cpp
  test_filter.cpp
  test_lfo.cpp
  test_scope_capture.cpp
  test_distortion.cpp
  test_lfo_curve.cpp
  test_noise_source.cpp
  test_sub_oscillator.cpp
)
target_link_libraries(moire_tests PRIVATE moire_dsp doctest::doctest)
target_compile_options(moire_tests PRIVATE -Wall -Wextra -Wpedantic)

add_test(NAME moire_tests COMMAND moire_tests)
