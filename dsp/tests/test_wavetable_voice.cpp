#include <doctest/doctest.h>
#include <moire/sine_table.hpp>
#include <moire/wavetable_store.hpp>
#include <moire/wavetable_voice.hpp>

#include <cmath>
#include <vector>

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

TEST_CASE("WavetableVoice processSample with neutral modulation matches base call") {
  std::vector<float> table(2048);
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = std::sin(2.0 * M_PI * i / table.size());
  }
  moire::WavetableStore store;
  store.loadWavetable(table, 1);

  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(440.0);

  moire::WavetableVoice v2;
  v2.setSampleRate(48000.0);
  v2.setFrequency(440.0);

  std::vector<float> a(256), b(256);
  for (auto& s : a) s = v.processSample(store);
  for (auto& s : b) s = v2.processSample(store, 1.0, 0.0);

  for (size_t i = 0; i < 256; ++i) {
    CHECK(a[i] == doctest::Approx(b[i]).epsilon(1e-6));
  }
}

TEST_CASE("WavetableVoice processSample with pitch_factor 2.0 doubles apparent frequency") {
  std::vector<float> table(2048);
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = std::sin(2.0 * M_PI * i / table.size());
  }
  moire::WavetableStore store;
  store.loadWavetable(table, 1);

  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(220.0);

  std::vector<float> out(48000);
  for (auto& s : out) s = v.processSample(store, 2.0, 0.0);

  int crossings = 0;
  for (size_t i = 1; i < out.size(); ++i) {
    if ((out[i-1] < 0.0f) != (out[i] < 0.0f)) ++crossings;
  }
  const double estimated_hz = crossings / 2.0;
  CHECK(estimated_hz == doctest::Approx(440.0).epsilon(0.05));
}
