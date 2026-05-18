#include <doctest/doctest.h>
#include "moire/filter.hpp"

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
