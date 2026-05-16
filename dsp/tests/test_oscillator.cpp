#include <doctest/doctest.h>
#include <moire/oscillator.hpp>

TEST_CASE("WavetableOscillator: default-constructed oscillator outputs zero") {
  moire::WavetableOscillator osc;
  for (int i = 0; i < 100; ++i) {
    CHECK(osc.processSample() == 0.0f);
  }
}
