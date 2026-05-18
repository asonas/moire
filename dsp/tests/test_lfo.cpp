#include <doctest/doctest.h>
#include "moire/lfo.hpp"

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

TEST_CASE("LFO placeholder tick returns 0") {
  moire::LFO lfo;
  lfo.setSampleRate(48000.0);
  CHECK(lfo.tick() == 0.0f);
}
