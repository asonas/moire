#include "moire/distortion.hpp"
#include <doctest/doctest.h>

TEST_CASE("None mode is identity") {
  moire::Distortion dist; // default mode = None
  CHECK(dist.process(0.0f) == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(dist.process(0.5f) == doctest::Approx(0.5f).epsilon(1e-6));
  CHECK(dist.process(-0.3f) == doctest::Approx(-0.3f).epsilon(1e-6));
  CHECK(dist.process(2.0f) == doctest::Approx(2.0f).epsilon(1e-6));
}

TEST_CASE("Hard mode clamps to +/-1") {
  moire::Distortion dist;
  dist.setMode(moire::Distortion::Mode::Hard);
  CHECK(dist.process(5.0f) == doctest::Approx(1.0f).epsilon(1e-6));
  CHECK(dist.process(-5.0f) == doctest::Approx(-1.0f).epsilon(1e-6));
}

TEST_CASE("Soft mode is bounded and near-passthrough for small signals") {
  moire::Distortion dist;
  dist.setMode(moire::Distortion::Mode::Soft);
  CHECK(dist.process(5.0f) < 1.0f);
  CHECK(dist.process(-5.0f) > -1.0f);
  CHECK(dist.process(0.01f) == doctest::Approx(0.01f).epsilon(0.01f));
}

TEST_CASE("Higher drive saturates more for the same input") {
  moire::Distortion low;
  low.setMode(moire::Distortion::Mode::Soft);
  low.setDrive(0.0);
  moire::Distortion high;
  high.setMode(moire::Distortion::Mode::Soft);
  high.setDrive(1.0);
  CHECK(high.process(0.3f) > low.process(0.3f));
}

TEST_CASE("mix=0 is dry regardless of mode") {
  moire::Distortion dist;
  dist.setMode(moire::Distortion::Mode::Hard);
  dist.setDrive(1.0);
  dist.setMix(0.0);
  CHECK(dist.process(5.0f) == doctest::Approx(5.0f).epsilon(1e-6));
  CHECK(dist.process(-0.3f) == doctest::Approx(-0.3f).epsilon(1e-6));
}

TEST_CASE("Asym mode is asymmetric (even harmonics)") {
  moire::Distortion dist;
  dist.setMode(moire::Distortion::Mode::Asym);
  // 奇関数 (Soft/Hard) なら process(x) == -process(-x) になる。
  // 非対称なら一致しない x が存在する。
  const float pos = dist.process(0.5f);
  const float neg = dist.process(-0.5f);
  CHECK(pos != doctest::Approx(-neg).epsilon(1e-4));
  // 有界であること
  CHECK(dist.process(5.0f) < 1.0f);
  CHECK(dist.process(-5.0f) > -1.0f);
}
