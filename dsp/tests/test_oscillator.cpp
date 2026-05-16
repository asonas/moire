#include <doctest/doctest.h>
#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>

#include <cmath>
#include <utility>

// リアルタイム関数は noexcept でなければならない。
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().processSample()),
              "processSample must be noexcept");
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().setFrequency(0.0)),
              "setFrequency must be noexcept (callable from UI without throwing)");
static_assert(noexcept(std::declval<moire::WavetableOscillator&>().resetPhase()),
              "resetPhase must be noexcept");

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

namespace {

int count_zero_crossings(moire::WavetableOscillator& osc, int n) {
  int crossings = 0;
  float prev = osc.processSample();
  for (int i = 1; i < n; ++i) {
    float cur = osc.processSample();
    if ((prev <= 0.0f && cur > 0.0f) || (prev >= 0.0f && cur < 0.0f)) {
      ++crossings;
    }
    prev = cur;
  }
  return crossings;
}

}  // namespace

TEST_CASE("WavetableOscillator: zero crossings reflect requested frequency") {
  auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);

  SUBCASE("440 Hz -> ~880 crossings in 1s @ 48kHz") {
    moire::WavetableOscillator osc;
    osc.loadWavetable(table, 1);
    osc.setSampleRate(48000.0);
    osc.setFrequency(440.0);
    osc.resetPhase();
    const int xz = count_zero_crossings(osc, 48000);
    CHECK(xz >= 878);
    CHECK(xz <= 882);
  }

  SUBCASE("880 Hz -> ~1760 crossings in 1s @ 48kHz") {
    moire::WavetableOscillator osc;
    osc.loadWavetable(table, 1);
    osc.setSampleRate(48000.0);
    osc.setFrequency(880.0);
    osc.resetPhase();
    const int xz = count_zero_crossings(osc, 48000);
    CHECK(xz >= 1758);
    CHECK(xz <= 1762);
  }
}
