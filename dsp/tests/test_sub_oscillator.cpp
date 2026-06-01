#include <doctest/doctest.h>
#include "moire/sub_oscillator.hpp"

#include <cmath>
#include <vector>

TEST_CASE("SubOscillator sine is bounded and finite") {
  moire::SubOscillator s;
  s.setSampleRate(48000.0);
  s.setFrequency(100.0);
  s.setWaveform(0);  // Sine
  for (int i = 0; i < 4800; ++i) {
    const float v = s.tick();
    CHECK(std::isfinite(v));
    CHECK(v >= -1.001f);
    CHECK(v <= 1.001f);
  }
}

TEST_CASE("SubOscillator square outputs only +/-1") {
  moire::SubOscillator s;
  s.setSampleRate(48000.0);
  s.setFrequency(100.0);
  s.setWaveform(1);  // Square
  for (int i = 0; i < 4800; ++i) {
    const float v = s.tick();
    CHECK((v == 1.0f || v == -1.0f));
  }
}

TEST_CASE("SubOscillator sine period matches frequency") {
  moire::SubOscillator s;
  s.setSampleRate(48000.0);
  s.setFrequency(100.0);  // 周期 = 480 サンプル
  s.setWaveform(0);
  std::vector<int> crossings;
  float prev = s.tick();
  for (int i = 1; i < 4800; ++i) {
    const float v = s.tick();
    if (prev < 0.0f && v >= 0.0f) crossings.push_back(i);
    prev = v;
  }
  REQUIRE(crossings.size() >= 2);
  const int period = crossings[1] - crossings[0];
  CHECK(period >= 470);
  CHECK(period <= 490);
}
