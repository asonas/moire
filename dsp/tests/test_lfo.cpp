#include <doctest/doctest.h>
#include "moire/lfo.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

TEST_CASE("LFO defaults") {
  moire::LFO lfo;
  CHECK(lfo.rateHz() == doctest::Approx(1.0));
  CHECK(lfo.waveform() == moire::LFO::Waveform::Sine);
}

TEST_CASE("LFO clamps rate") {
  moire::LFO lfo;
  lfo.setRateHz(0.0);
  CHECK(lfo.rateHz() == doctest::Approx(0.01));
  lfo.setRateHz(100.0);
  CHECK(lfo.rateHz() == doctest::Approx(30.0));
}

namespace {
constexpr double kSampleRate = 48000.0;

std::vector<float> render(moire::LFO& lfo, std::size_t n) {
  std::vector<float> out(n);
  for (std::size_t i = 0; i < n; ++i) out[i] = lfo.tick();
  return out;
}
}  // namespace

TEST_CASE("LFO Sine produces bipolar smooth wave") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(10.0);
  lfo.setWaveform(moire::LFO::Waveform::Sine);

  auto out = render(lfo, 4800);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
  CHECK(min_v > -1.01f);
  CHECK(max_v < 1.01f);
}

TEST_CASE("LFO Triangle has linear ramps") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Triangle);

  auto out = render(lfo, 48000);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
}

TEST_CASE("LFO Square alternates between -1 and +1") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Square);

  auto out = render(lfo, 48000);
  int pos = 0, neg = 0;
  for (float s : out) {
    if (s > 0.9f) ++pos;
    else if (s < -0.9f) ++neg;
  }
  CHECK(pos > 20000);
  CHECK(neg > 20000);
}

TEST_CASE("LFO Saw ramps from -1 to +1 then drops") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);

  auto out = render(lfo, 48000);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
}

TEST_CASE("LFO reset returns phase to zero") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Sine);
  lfo.tick(); lfo.tick();
  lfo.reset();
  const float first = lfo.tick();
  CHECK(std::abs(first) < 0.001f);
}
