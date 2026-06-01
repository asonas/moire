#include <doctest/doctest.h>
#include <moire/fft.hpp>
#include <moire/sine_table.hpp>
#include <moire/wavetable_store.hpp>
#include <moire/wavetable_voice.hpp>

#include <cmath>
#include <vector>

TEST_CASE("phase_distort: amount 0 is identity") {
  for (double p = 0.0; p < 1.0; p += 0.05) {
    CHECK(moire::phase_distort(p, 0.0) == doctest::Approx(p));
  }
}

TEST_CASE("phase_distort: monotonic increasing and preserves [0,1] bounds") {
  for (double amount : {-1.0, -0.5, 0.5, 1.0}) {
    CHECK(moire::phase_distort(0.0, amount) == doctest::Approx(0.0));
    CHECK(moire::phase_distort(1.0, amount) == doctest::Approx(1.0));
    double prev = moire::phase_distort(0.0, amount);
    for (double p = 0.01; p <= 1.0; p += 0.01) {
      const double w = moire::phase_distort(p, amount);
      CHECK(w >= prev);              // 単調非減少
      CHECK(w >= 0.0);
      CHECK(w <= 1.0);
      prev = w;
    }
  }
}

TEST_CASE("WavetableVoice: phase warp defaults to 0 and clamps to [-1, 1]") {
  moire::WavetableVoice v;
  CHECK(v.phaseWarp() == doctest::Approx(0.0));
  v.setPhaseWarp(-5.0);
  CHECK(v.phaseWarp() == doctest::Approx(-1.0));
  v.setPhaseWarp(5.0);
  CHECK(v.phaseWarp() == doctest::Approx(1.0));
}

TEST_CASE("WavetableVoice: output stays finite across all warp values") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  for (double warp : {-1.0, -0.5, 0.0, 0.5, 1.0}) {
    moire::WavetableVoice v;
    v.setSampleRate(48000.0);
    v.setFrequency(440.0);
    v.setPhaseWarp(warp);
    for (int i = 0; i < 2048; ++i) {
      CHECK(std::isfinite(v.processSample(store)));
    }
  }
}

TEST_CASE("WavetableVoice: explicit warp arg matches the atomic warp version") {
  // mod matrix / LFO から warp を毎サンプル渡す版。同じ warp 量なら atomic 版と一致する。
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice atomicV;
  atomicV.setSampleRate(48000.0);
  atomicV.setFrequency(220.0);
  atomicV.setPhaseWarp(0.6);

  moire::WavetableVoice explicitV;
  explicitV.setSampleRate(48000.0);
  explicitV.setFrequency(220.0);

  for (int i = 0; i < 512; ++i) {
    const float a = atomicV.processSample(store, 1.0, 0.0);
    const float b = explicitV.processSample(store, 1.0, 0.0, 0.6);
    CHECK(a == doctest::Approx(b).epsilon(1e-9));
  }
}

TEST_CASE("WavetableVoice: phase warp 0 matches the unwarped output (bypass)") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice warped;
  warped.setSampleRate(48000.0);
  warped.setFrequency(440.0);
  warped.setPhaseWarp(0.0);

  moire::WavetableVoice base;
  base.setSampleRate(48000.0);
  base.setFrequency(440.0);

  for (int i = 0; i < 512; ++i) {
    CHECK(warped.processSample(store) == doctest::Approx(base.processSample(store)).epsilon(1e-9));
  }
}

TEST_CASE("WavetableVoice: phase warp adds harmonics to a sine table") {
  // mip level 0 になる低めの周波数 (整数サイクルが FFT bin に乗る) を選び、
  // mipmap の平滑化を避けて warp による倍音生成を測る。
  // freq = 4 * 48000 / 8192 = 23.4375Hz → kFrameSize(2048)*phi = 1.0 → level 0。
  constexpr std::size_t kN = 8192;
  constexpr std::size_t kCycles = 4;
  constexpr double kFreq = static_cast<double>(kCycles) * 48000.0 / static_cast<double>(kN);

  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  auto harmonic2_mag = [&](double warp) {
    moire::WavetableVoice v;
    v.setSampleRate(48000.0);
    v.setFrequency(kFreq);
    v.setPhaseWarp(warp);
    std::vector<float> re(kN), im(kN, 0.0f);
    for (std::size_t i = 0; i < kN; ++i) re[i] = v.processSample(store);
    moire::fft(re, im, false);
    const std::size_t bin = kCycles * 2;  // 2 倍音
    return std::sqrt(static_cast<double>(re[bin]) * re[bin] +
                     static_cast<double>(im[bin]) * im[bin]);
  };

  const double clean_h2 = harmonic2_mag(0.0);
  const double warped_h2 = harmonic2_mag(0.8);
  CHECK(warped_h2 > clean_h2 * 5.0);
}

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
