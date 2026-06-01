#include <doctest/doctest.h>
#include "moire/filter.hpp"
#include "moire/fft.hpp"

#include <cmath>
#include <vector>

namespace {
constexpr double kSampleRate = 48000.0;

double rms(const std::vector<float>& v) {
  double sum = 0.0;
  for (float x : v) sum += static_cast<double>(x) * x;
  return std::sqrt(sum / v.size());
}

std::vector<float> generate_sine(double freq, std::size_t n, double sr = kSampleRate) {
  std::vector<float> out(n);
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = static_cast<float>(std::sin(2.0 * M_PI * freq * i / sr));
  }
  return out;
}

std::vector<float> filter_signal(moire::Filter& f, const std::vector<float>& in) {
  std::vector<float> out(in.size());
  for (std::size_t i = 0; i < in.size(); ++i) out[i] = f.process(in[i]);
  return out;
}
}  // namespace

TEST_CASE("Filter default params") {
  moire::Filter f;
  CHECK(f.cutoffHz() == doctest::Approx(20000.0));
  CHECK(f.resonance() == doctest::Approx(0.707).epsilon(0.01));
  CHECK(f.type() == moire::Filter::Type::LPF);
}

TEST_CASE("Filter default drive is zero (clean)") {
  moire::Filter f;
  CHECK(f.drive() == doctest::Approx(0.0));
}

TEST_CASE("Filter clamps setter inputs") {
  moire::Filter f;
  f.setCutoffHz(0.0);
  CHECK(f.cutoffHz() == doctest::Approx(20.0));
  f.setCutoffHz(100000.0);
  CHECK(f.cutoffHz() == doctest::Approx(20000.0));
  f.setResonance(0.0);
  CHECK(f.resonance() == doctest::Approx(0.5));
  f.setResonance(100.0);
  CHECK(f.resonance() == doctest::Approx(20.0));
  f.setDrive(-1.0);
  CHECK(f.drive() == doctest::Approx(0.0));
  f.setDrive(5.0);
  CHECK(f.drive() == doctest::Approx(1.0));
}

TEST_CASE("Filter LPF passes low frequencies and blocks high frequencies") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setCutoffHz(1000.0);
  f.setResonance(0.707);

  auto low = generate_sine(200.0, 4800);
  auto high = generate_sine(8000.0, 4800);

  filter_signal(f, low);
  f.reset();
  auto low_out = filter_signal(f, low);

  f.reset();
  filter_signal(f, high);
  f.reset();
  auto high_out = filter_signal(f, high);

  CHECK(rms(low_out) > 0.5);
  CHECK(rms(high_out) < 0.1);
}

TEST_CASE("Filter HPF blocks low and passes high") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::HPF);
  f.setCutoffHz(1000.0);
  f.setResonance(0.707);

  auto low = generate_sine(200.0, 4800);
  auto high = generate_sine(8000.0, 4800);

  filter_signal(f, low); f.reset();
  auto low_out = filter_signal(f, low);
  f.reset();
  filter_signal(f, high); f.reset();
  auto high_out = filter_signal(f, high);

  CHECK(rms(low_out) < 0.1);
  CHECK(rms(high_out) > 0.5);
}

TEST_CASE("Filter BPF peaks near cutoff") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::BPF);
  f.setCutoffHz(1000.0);
  f.setResonance(2.0);

  auto on  = generate_sine(1000.0, 4800);
  auto off_low  = generate_sine(100.0, 4800);
  auto off_high = generate_sine(10000.0, 4800);

  filter_signal(f, on); f.reset();
  auto on_out = filter_signal(f, on);
  f.reset();
  filter_signal(f, off_low); f.reset();
  auto low_out = filter_signal(f, off_low);
  f.reset();
  filter_signal(f, off_high); f.reset();
  auto high_out = filter_signal(f, off_high);

  CHECK(rms(on_out) > rms(low_out) * 3.0);
  CHECK(rms(on_out) > rms(high_out) * 3.0);
}

namespace {
double peak(const std::vector<float>& v) {
  double m = 0.0;
  for (float x : v) m = std::max(m, std::abs(static_cast<double>(x)));
  return m;
}
}  // namespace

TEST_CASE("Filter drive=0 is bypass (no compression on full-scale in-band signal)") {
  // drive=0 では入力段サチュレーションが効かず、カットオフ以下のフルスケール正弦は
  // ほぼそのまま通る。入力段で潰されていない (ピークが入力に近い) ことを確認する。
  auto sig = generate_sine(200.0, 4800);

  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setCutoffHz(15000.0);
  f.setResonance(0.707);
  f.setDrive(0.0);

  auto out = filter_signal(f, sig);
  CHECK(peak(out) > 0.95);
}

TEST_CASE("Filter drive saturates large in-band signal (peak compressed vs clean)") {
  // カットオフより十分低い 200Hz のフルスケール正弦。LPF はそのまま通すので
  // クリーン時の出力ピークは入力ピーク (≈1.0) に近い。ドライブを掛けると
  // 入力段の tanh サチュレーションでピークが圧縮される。
  auto sig = generate_sine(200.0, 4800);

  moire::Filter clean;
  clean.setSampleRate(kSampleRate);
  clean.setType(moire::Filter::Type::LPF);
  clean.setCutoffHz(15000.0);
  clean.setResonance(0.707);
  clean.setDrive(0.0);
  auto clean_out = filter_signal(clean, sig);

  moire::Filter driven;
  driven.setSampleRate(kSampleRate);
  driven.setType(moire::Filter::Type::LPF);
  driven.setCutoffHz(15000.0);
  driven.setResonance(0.707);
  driven.setDrive(1.0);
  auto driven_out = filter_signal(driven, sig);

  CHECK(peak(driven_out) < peak(clean_out) * 0.9);
}

TEST_CASE("Filter drive adds harmonics to an in-band sine (THD increase vs clean)") {
  // 整数サイクルの正弦を定常状態で FFT し、2 倍音ビンのエネルギーを比較する。
  constexpr std::size_t kN = 4096;
  constexpr std::size_t kCycles = 20;  // 基音 ≈ 234Hz (20 * 48000 / 4096)
  // 連続位相で 3N サンプル生成し、最後の N ブロック (定常状態) を解析する。
  std::vector<float> sig(kN * 3);
  for (std::size_t i = 0; i < sig.size(); ++i) {
    sig[i] = static_cast<float>(std::sin(2.0 * M_PI * kCycles * i / kN));
  }

  // tanh は奇関数なので 3 倍音 (奇数次) でドライブの倍音生成を測る。
  auto harmonic3_mag = [&](double drive) {
    moire::Filter f;
    f.setSampleRate(kSampleRate);
    f.setType(moire::Filter::Type::LPF);
    f.setCutoffHz(15000.0);  // 3 倍音も通す
    f.setResonance(0.707);
    f.setDrive(drive);
    auto out = filter_signal(f, sig);

    std::vector<float> re(kN), im(kN, 0.0f);
    for (std::size_t i = 0; i < kN; ++i) re[i] = out[kN * 2 + i];
    moire::fft(re, im, false);
    const std::size_t bin = kCycles * 3;  // 3 倍音
    return std::sqrt(static_cast<double>(re[bin]) * re[bin] +
                     static_cast<double>(im[bin]) * im[bin]);
  };

  const double clean_h3 = harmonic3_mag(0.0);
  const double driven_h3 = harmonic3_mag(1.0);
  CHECK(driven_h3 > clean_h3 * 5.0);
}

TEST_CASE("Filter process with explicit cutoff matches internal atomic version") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setResonance(0.707);
  f.setCutoffHz(1000.0);

  auto sig = generate_sine(500.0, 1024);

  moire::Filter g_filter;
  g_filter.setSampleRate(kSampleRate);
  g_filter.setType(moire::Filter::Type::LPF);
  g_filter.setResonance(0.707);

  for (std::size_t i = 0; i < sig.size(); ++i) {
    const float a = f.process(sig[i]);
    const float b = g_filter.process(sig[i], 1000.0);
    CHECK(a == doctest::Approx(b).epsilon(1e-6));
  }
}

TEST_CASE("Filter process with explicit drive matches internal atomic version") {
  // mod matrix / LFO からドライブを毎サンプル変調するための 3 引数版。
  // 同じドライブ量なら atomic 版 (2 引数) と一致する。
  auto sig = generate_sine(200.0, 1024);

  moire::Filter atomic_f;
  atomic_f.setSampleRate(kSampleRate);
  atomic_f.setType(moire::Filter::Type::LPF);
  atomic_f.setResonance(0.707);
  atomic_f.setCutoffHz(2000.0);
  atomic_f.setDrive(0.7);

  moire::Filter explicit_f;
  explicit_f.setSampleRate(kSampleRate);
  explicit_f.setType(moire::Filter::Type::LPF);
  explicit_f.setResonance(0.707);

  for (std::size_t i = 0; i < sig.size(); ++i) {
    const float a = atomic_f.process(sig[i]);
    const float b = explicit_f.process(sig[i], 2000.0, 0.7);
    CHECK(a == doctest::Approx(b).epsilon(1e-6));
  }
}

TEST_CASE("Filter process with cutoff override clamps out-of-range values") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setResonance(0.707);

  auto sig = generate_sine(1000.0, 4800);
  std::vector<float> low_clamp(sig.size());
  std::vector<float> high_clamp(sig.size());
  for (std::size_t i = 0; i < sig.size(); ++i) low_clamp[i] = f.process(sig[i], 0.0);
  f.reset();
  for (std::size_t i = 0; i < sig.size(); ++i) high_clamp[i] = f.process(sig[i], 100000.0);

  CHECK(rms(low_clamp) < rms(high_clamp));
}

TEST_CASE("Filter stays finite at max drive with extreme cutoff and resonance") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setCutoffHz(20.0);
  f.setResonance(20.0);
  f.setDrive(1.0);

  auto sweep = generate_sine(440.0, 4800);
  auto out = filter_signal(f, sweep);
  for (float s : out) CHECK(std::isfinite(s));

  f.setCutoffHz(19999.0);
  f.reset();
  auto out2 = filter_signal(f, sweep);
  for (float s : out2) CHECK(std::isfinite(s));
}

TEST_CASE("Filter stays finite at extreme cutoff and resonance") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setCutoffHz(20.0);
  f.setResonance(20.0);

  auto sweep = generate_sine(440.0, 4800);
  auto out = filter_signal(f, sweep);
  for (float s : out) CHECK(std::isfinite(s));

  f.setCutoffHz(19999.0);
  f.setResonance(20.0);
  f.reset();
  auto out2 = filter_signal(f, sweep);
  for (float s : out2) CHECK(std::isfinite(s));
}
