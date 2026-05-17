#include <doctest/doctest.h>
#include <moire/sine_table.hpp>
#include <moire/wavetable_store.hpp>
#include <moire/wavetable_voice.hpp>

#include <cmath>

TEST_CASE("WavetableVoice: default outputs zero with empty store") {
  moire::WavetableStore store;
  moire::WavetableVoice v;
  for (int i = 0; i < 100; ++i) {
    CHECK(v.processSample(store) == 0.0f);
  }
}

TEST_CASE("WavetableVoice: 440Hz sine RMS ~= 0.707") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(440.0);

  constexpr int n = 48000;
  double sum_sq = 0.0;
  for (int i = 0; i < n; ++i) {
    const float s = v.processSample(store);
    sum_sq += static_cast<double>(s) * s;
  }
  const double rms = std::sqrt(sum_sq / n);
  CHECK(rms == doctest::Approx(0.7071).epsilon(1e-3));
}
