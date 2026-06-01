#include <doctest/doctest.h>
#include "moire/noise_source.hpp"

#include <cmath>

TEST_CASE("NoiseSource output is finite and in [-1, 1)") {
  moire::NoiseSource n;
  n.seed(12345u);
  for (int i = 0; i < 10000; ++i) {
    const float s = n.tick();
    CHECK(std::isfinite(s));
    CHECK(s >= -1.0f);
    CHECK(s < 1.0f);
  }
}

TEST_CASE("NoiseSource is deterministic for the same seed") {
  moire::NoiseSource a, b;
  a.seed(999u);
  b.seed(999u);
  for (int i = 0; i < 1000; ++i) CHECK(a.tick() == b.tick());
}

TEST_CASE("NoiseSource differs for different seeds") {
  moire::NoiseSource a, b;
  a.seed(1u);
  b.seed(2u);
  int diff = 0;
  for (int i = 0; i < 1000; ++i) if (a.tick() != b.tick()) ++diff;
  CHECK(diff > 900);
}

TEST_CASE("NoiseSource seed 0 is corrected to nonzero") {
  moire::NoiseSource n;
  n.seed(0u);
  CHECK(n.tick() != 0.0f);
}
