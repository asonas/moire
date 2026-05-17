#include <doctest/doctest.h>
#include "moire/soft_clip.hpp"

TEST_CASE("soft_clip passes small inputs nearly unchanged") {
  CHECK(moire::soft_clip(0.0f) == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(moire::soft_clip(0.1f) == doctest::Approx(0.1f).epsilon(0.01f));
  CHECK(moire::soft_clip(-0.1f) == doctest::Approx(-0.1f).epsilon(0.01f));
}

TEST_CASE("soft_clip saturates large inputs below 1.0") {
  CHECK(moire::soft_clip(5.0f) < 1.0f);
  CHECK(moire::soft_clip(5.0f) > 0.95f);
  CHECK(moire::soft_clip(-5.0f) > -1.0f);
  CHECK(moire::soft_clip(-5.0f) < -0.95f);
}

TEST_CASE("soft_clip is monotonic and odd") {
  CHECK(moire::soft_clip(0.5f) > moire::soft_clip(0.3f));
  CHECK(moire::soft_clip(-0.5f) < moire::soft_clip(-0.3f));
  CHECK(moire::soft_clip(0.4f) == doctest::Approx(-moire::soft_clip(-0.4f)).epsilon(1e-6));
}
