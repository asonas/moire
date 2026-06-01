#include <doctest/doctest.h>
#include <moire/fft.hpp>
#include <moire/sine_table.hpp>
#include <moire/wavetable_store.hpp>
#include <moire/wavetable_voice.hpp>

#include <cmath>
#include <vector>

TEST_CASE("sync_ratio: 1 at amount 0, monotonic increasing to kSyncMax at amount 1") {
  CHECK(moire::sync_ratio(0.0) == doctest::Approx(1.0));
  CHECK(moire::sync_ratio(-1.0) == doctest::Approx(1.0));  // amount<=0 は ratio 1
  double prev = moire::sync_ratio(0.0);
  for (double a = 0.05; a <= 1.0; a += 0.05) {
    const double r = moire::sync_ratio(a);
    CHECK(r >= prev);
    prev = r;
  }
  CHECK(moire::sync_ratio(1.0) > 1.0);
}

TEST_CASE("warp_rate: 1 at warp 0 (no correction)") {
  CHECK(moire::warp_rate(0.0) == doctest::Approx(1.0));
}

TEST_CASE("warp_rate: symmetric in sign") {
  for (double w : {0.2, 0.5, 0.8, 1.0}) {
    CHECK(moire::warp_rate(w) == doctest::Approx(moire::warp_rate(-w)));
  }
}

TEST_CASE("warp_rate: monotonic increasing in |warp| and > 1 at extremes") {
  double prev = moire::warp_rate(0.0);
  for (double w = 0.05; w <= 1.0; w += 0.05) {
    const double r = moire::warp_rate(w);
    CHECK(r >= prev);
    prev = r;
  }
  CHECK(moire::warp_rate(1.0) > 1.0);
  CHECK(moire::warp_rate(-1.0) > 1.0);
}

TEST_CASE("warp_rate: matches the steepest slope of phase_distort knee") {
  // phase_distort の膝の最大傾き = warp_rate。数値微分で最大傾きを測り一致を確認する。
  for (double w : {0.3, 0.6, 0.9}) {
    constexpr double h = 1e-6;
    double max_slope = 0.0;
    for (double p = h; p < 1.0 - h; p += 0.001) {
      const double slope =
          (moire::phase_distort(p + h, w) - moire::phase_distort(p - h, w)) / (2.0 * h);
      max_slope = std::max(max_slope, slope);
    }
    CHECK(moire::warp_rate(w) == doctest::Approx(max_slope).epsilon(0.01));
  }
}

TEST_CASE("mip_phase_rate: warp 0 and no FM equals |inc| * ratio") {
  const double inc = 0.01;
  const double ratio = moire::sync_ratio(0.5);
  CHECK(moire::mip_phase_rate(inc, ratio, 0.0, 0.0) ==
        doctest::Approx(std::abs(inc) * ratio));
}

TEST_CASE("mip_phase_rate: deeper warp raises the rate (harder band-limit)") {
  const double inc = 0.01;
  const double base = moire::mip_phase_rate(inc, 1.0, 0.0, 0.0);
  CHECK(moire::mip_phase_rate(inc, 1.0, 0.5, 0.0) > base);
  CHECK(moire::mip_phase_rate(inc, 1.0, 0.9, 0.0) >
        moire::mip_phase_rate(inc, 1.0, 0.5, 0.0));
}

TEST_CASE("mip_phase_rate: FM (dpm) adds to instantaneous rate via |inc + dpm|") {
  const double inc = 0.01;
  // 正方向の dpm はレートを上げる
  CHECK(moire::mip_phase_rate(inc, 1.0, 0.0, 0.005) >
        moire::mip_phase_rate(inc, 1.0, 0.0, 0.0));
  // inc + dpm が負になっても magnitude で評価する (対称)
  CHECK(moire::mip_phase_rate(inc, 1.0, 0.0, -0.03) ==
        doctest::Approx(std::abs(inc - 0.03)));
}

TEST_CASE("phase_sync: amount 0 is identity") {
  for (double p = 0.0; p < 1.0; p += 0.05) {
    CHECK(moire::phase_sync(p, 0.0) == doctest::Approx(p));
  }
}

TEST_CASE("phase_sync: wraps as frac(phase * ratio)") {
  // ratio R に対し phase_sync(p, amount) == frac(p * R)。
  const double r2 = moire::sync_ratio(0.4);
  const double p = 0.6;
  const double expected = p * r2 - std::floor(p * r2);
  CHECK(moire::phase_sync(p, 0.4) == doctest::Approx(expected));
}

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

TEST_CASE("WavetableVoice: sync defaults to 0 and clamps to [0, 1]") {
  moire::WavetableVoice v;
  CHECK(v.syncAmount() == doctest::Approx(0.0));
  v.setSyncAmount(-5.0);
  CHECK(v.syncAmount() == doctest::Approx(0.0));
  v.setSyncAmount(5.0);
  CHECK(v.syncAmount() == doctest::Approx(1.0));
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

TEST_CASE("WavetableVoice: read phase wrapping to exactly 1.0 stays in range") {
  // phase_mod が微小負値だと pm_phase = frac(phase_ + phase_mod) が fp 丸めで 1.0 になり、
  // idx_f == kFrameSize となる。i0 は剰余で 0 に wrap するが、frac の算出が破綻しないこと。
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(0.0);  // phase_ は 0 のまま

  const float out = v.processSample(store, 1.0, 0.0, 0.0, 0.0, -1e-18);
  CHECK(std::isfinite(out));
  CHECK(std::abs(out) <= 1.001f);
}

TEST_CASE("WavetableVoice: fast deep FM stays finite and bounded (mip rate uses dpm)") {
  // 高い搬送波に速く深い phase_mod を与えても、dpm を勘案した mip 選択が
  // 破綻せず出力は有限かつ table 振幅の範囲に収まる。
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(6000.0);  // 高い搬送波

  double mod_phase = 0.0;
  const double mod_inc = 3000.0 / 48000.0;  // 速いモジュレータ
  for (int i = 0; i < 4096; ++i) {
    const double pm = 0.4 * std::sin(2.0 * M_PI * mod_phase);  // 深い FM
    mod_phase += mod_inc;
    const float out = v.processSample(store, 1.0, 0.0, 0.0, 0.0, pm);
    CHECK(std::isfinite(out));
    CHECK(std::abs(out) <= 1.001f);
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

TEST_CASE("WavetableVoice: hard sync adds harmonics to a sine table") {
  // warp と同様に低めの周波数 (整数サイクルが FFT bin に乗る) で sync の倍音生成を測る。
  constexpr std::size_t kN = 8192;
  constexpr std::size_t kCycles = 4;
  constexpr double kFreq = static_cast<double>(kCycles) * 48000.0 / static_cast<double>(kN);

  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  auto harmonic2_mag = [&](double sync) {
    moire::WavetableVoice v;
    v.setSampleRate(48000.0);
    v.setFrequency(kFreq);
    v.setSyncAmount(sync);
    std::vector<float> re(kN), im(kN, 0.0f);
    for (std::size_t i = 0; i < kN; ++i) re[i] = v.processSample(store);
    moire::fft(re, im, false);
    const std::size_t bin = kCycles * 2;  // 2 倍音
    return std::sqrt(static_cast<double>(re[bin]) * re[bin] +
                     static_cast<double>(im[bin]) * im[bin]);
  };

  const double clean_h2 = harmonic2_mag(0.0);
  const double synced_h2 = harmonic2_mag(0.3);
  CHECK(synced_h2 > clean_h2 * 5.0);
}

TEST_CASE("WavetableVoice: hard sync preserves the fundamental period") {
  // sync は基本周期を変えず、倍音は基本周波数の整数倍にのみ現れる。
  // 整数サイクルなら非整数倍 bin (基音 bin の隣) にはエネルギーが乗らないはず。
  constexpr std::size_t kN = 8192;
  constexpr std::size_t kCycles = 8;
  constexpr double kFreq = static_cast<double>(kCycles) * 48000.0 / static_cast<double>(kN);

  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(kFreq);
  v.setSyncAmount(0.5);
  std::vector<float> re(kN), im(kN, 0.0f);
  for (std::size_t i = 0; i < kN; ++i) re[i] = v.processSample(store);
  moire::fft(re, im, false);

  auto mag = [&](std::size_t bin) {
    return std::sqrt(static_cast<double>(re[bin]) * re[bin] +
                     static_cast<double>(im[bin]) * im[bin]);
  };
  const double fundamental = mag(kCycles);
  const double nonHarmonic = mag(kCycles + 1);  // 基音と 2 倍音の間 (非整数倍)
  CHECK(nonHarmonic < fundamental * 0.01);
}

TEST_CASE("WavetableVoice: sync 0 matches the unsynced output (bypass)") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice synced;
  synced.setSampleRate(48000.0);
  synced.setFrequency(440.0);
  synced.setSyncAmount(0.0);

  moire::WavetableVoice base;
  base.setSampleRate(48000.0);
  base.setFrequency(440.0);

  for (int i = 0; i < 512; ++i) {
    CHECK(synced.processSample(store) == doctest::Approx(base.processSample(store)).epsilon(1e-9));
  }
}

TEST_CASE("WavetableVoice: explicit warp+sync args match the atomic versions") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice atomicV;
  atomicV.setSampleRate(48000.0);
  atomicV.setFrequency(220.0);
  atomicV.setPhaseWarp(0.5);
  atomicV.setSyncAmount(0.4);

  moire::WavetableVoice explicitV;
  explicitV.setSampleRate(48000.0);
  explicitV.setFrequency(220.0);

  for (int i = 0; i < 512; ++i) {
    const float a = atomicV.processSample(store, 1.0, 0.0);
    const float b = explicitV.processSample(store, 1.0, 0.0, 0.5, 0.4);
    CHECK(a == doctest::Approx(b).epsilon(1e-9));
  }
}

TEST_CASE("WavetableVoice: phase_mod 0 matches the 5-arg version") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice a;
  a.setSampleRate(48000.0);
  a.setFrequency(220.0);

  moire::WavetableVoice b;
  b.setSampleRate(48000.0);
  b.setFrequency(220.0);

  for (int i = 0; i < 512; ++i) {
    const float x = a.processSample(store, 1.0, 0.0, 0.0, 0.0);
    const float y = b.processSample(store, 1.0, 0.0, 0.0, 0.0, 0.0);  // phase_mod=0
    CHECK(x == doctest::Approx(y).epsilon(1e-9));
  }
}

TEST_CASE("WavetableVoice: constant phase_mod shifts the read position") {
  // 低めの周波数 (mip level 0) で 1 サンプル目の読み出し位置を確認する。
  // phase=0 のとき phase_mod=0.25 を加えると sin(2*pi*0.25)=1 付近を読む。
  constexpr double kFreq = 4.0 * 48000.0 / 8192.0;  // ≈ 23.4Hz → level 0
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice noMod;
  noMod.setSampleRate(48000.0);
  noMod.setFrequency(kFreq);

  moire::WavetableVoice modded;
  modded.setSampleRate(48000.0);
  modded.setFrequency(kFreq);

  const float first_no = noMod.processSample(store, 1.0, 0.0, 0.0, 0.0, 0.0);
  const float first_mod = modded.processSample(store, 1.0, 0.0, 0.0, 0.0, 0.25);
  CHECK(first_no == doctest::Approx(0.0).epsilon(0.02));  // sin(0)
  CHECK(first_mod > 0.9);                                 // sin(pi/2) ≈ 1
}

TEST_CASE("WavetableVoice: output stays finite across all phase_mod values") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(440.0);
  for (int i = 0; i < 2048; ++i) {
    const double pm = (i % 7) * 0.5 - 1.5;  // -1.5..1.5 の範囲を巡回
    CHECK(std::isfinite(v.processSample(store, 1.0, 0.0, 0.0, 0.0, pm)));
  }
}

TEST_CASE("WavetableVoice: output stays finite across all sync values") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  for (double sync : {0.0, 0.25, 0.5, 0.75, 1.0}) {
    moire::WavetableVoice v;
    v.setSampleRate(48000.0);
    v.setFrequency(440.0);
    v.setSyncAmount(sync);
    for (int i = 0; i < 2048; ++i) {
      CHECK(std::isfinite(v.processSample(store)));
    }
  }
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
