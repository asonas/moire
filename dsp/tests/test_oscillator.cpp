#include <doctest/doctest.h>
#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>

#include <cmath>

TEST_CASE("WavetableOscillator: default-constructed oscillator outputs zero") {
  moire::WavetableOscillator osc;
  for (int i = 0; i < 100; ++i) {
    CHECK(osc.processSample() == 0.0f);
  }
}

TEST_CASE("WavetableOscillator: 440Hz sine at 48kHz has RMS ~0.707 and ~0 DC over 1s") {
  moire::WavetableOscillator osc;
  auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
  osc.loadWavetable(table, 1);
  osc.setSampleRate(48000.0);
  osc.setFrequency(440.0);

  constexpr int n = 48000;
  double sum = 0.0;
  double sum_sq = 0.0;
  for (int i = 0; i < n; ++i) {
    const float s = osc.processSample();
    sum += s;
    sum_sq += static_cast<double>(s) * s;
  }
  const double mean = sum / n;
  const double rms = std::sqrt(sum_sq / n);

  CHECK(std::abs(mean) < 1e-3);
  CHECK(rms == doctest::Approx(0.7071).epsilon(1e-3));
}
