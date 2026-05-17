#include <doctest/doctest.h>
#include <moire/fft.hpp>
#include <moire/oscillator.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

TEST_CASE("WavetableOscillator: 4kHz sawtooth has no significant aliasing energy above Nyquist threshold") {
  constexpr std::size_t N = moire::WavetableOscillator::kFrameSize;
  // 50 harmonic sawtooth 波形を 1 フレームとして用意
  std::vector<float> wt(N, 0.0f);
  for (std::size_t k = 1; k <= 50; ++k) {
    const double amp = 1.0 / static_cast<double>(k);
    for (std::size_t n = 0; n < N; ++n) {
      wt[n] += static_cast<float>(amp * std::sin(2.0 * std::numbers::pi * static_cast<double>(k) * static_cast<double>(n) / N));
    }
  }

  moire::WavetableOscillator osc;
  osc.loadWavetable(wt, 1);
  osc.setSampleRate(48000.0);
  osc.setFrequency(4000.0);  // 4 kHz: harmonic 1..6 が Nyquist (24kHz) 内、それ以上は折返し対象

  constexpr std::size_t M = 8192;
  std::vector<float> re(M), im(M, 0.0f);
  for (std::size_t i = 0; i < M; ++i) re[i] = osc.processSample();

  moire::fft(re, im, false);

  std::vector<float> mag(M / 2);
  for (std::size_t k = 0; k < M / 2; ++k) mag[k] = std::hypot(re[k], im[k]);

  // 期待ピーク (harmonic 1..6 in bin index)
  std::vector<bool> expected(M / 2, false);
  for (std::size_t m = 1; m <= 6; ++m) {
    const std::size_t center = m * 4000 * M / 48000;
    for (std::size_t k = (center >= 10 ? center - 10 : 0); k <= std::min(center + 10, M / 2 - 1); ++k) {
      expected[k] = true;
    }
  }

  float expected_peak = 0.0f;
  float spurious_peak = 0.0f;
  for (std::size_t k = 1; k < M / 2; ++k) {  // DC 除外
    if (expected[k]) {
      expected_peak = std::max(expected_peak, mag[k]);
    } else {
      spurious_peak = std::max(spurious_peak, mag[k]);
    }
  }
  CHECK(expected_peak > 0.0f);
  CHECK(spurious_peak < expected_peak * 0.1f);  // 10% 未満
}
