#include <doctest/doctest.h>
#include "moire/lfo_curve.hpp"

#include <array>

TEST_CASE("rasterize: 2-point rising line is a linear ramp") {
  const float xs[] = {0.0f, 1.0f};
  const float ys[] = {0.0f, 1.0f};
  std::array<float, 256> lut{};
  moire::rasterize_lfo_curve(xs, ys, 2, lut);
  CHECK(lut.front() == doctest::Approx(0.0f).epsilon(0.01f));
  CHECK(lut[128] == doctest::Approx(0.5f).epsilon(0.01f));
  CHECK(lut.back() == doctest::Approx(1.0f).epsilon(0.02f));
}

TEST_CASE("rasterize: 2-point falling line is a descending ramp") {
  const float xs[] = {0.0f, 1.0f};
  const float ys[] = {1.0f, 0.0f};
  std::array<float, 256> lut{};
  moire::rasterize_lfo_curve(xs, ys, 2, lut);
  CHECK(lut.front() == doctest::Approx(1.0f).epsilon(0.01f));
  CHECK(lut[128] == doctest::Approx(0.5f).epsilon(0.01f));
}

TEST_CASE("rasterize: 3-point triangle peaks at the middle") {
  const float xs[] = {0.0f, 0.5f, 1.0f};
  const float ys[] = {0.0f, 1.0f, 0.0f};
  std::array<float, 256> lut{};
  moire::rasterize_lfo_curve(xs, ys, 3, lut);
  CHECK(lut.front() == doctest::Approx(0.0f).epsilon(0.01f));
  CHECK(lut[128] == doctest::Approx(1.0f).epsilon(0.02f));
  CHECK(lut[64] == doctest::Approx(0.5f).epsilon(0.02f));
}

TEST_CASE("rasterize: fewer than 2 points fills with ys[0] or zero") {
  std::array<float, 16> lut{};
  const float xs1[] = {0.3f};
  const float ys1[] = {0.7f};
  moire::rasterize_lfo_curve(xs1, ys1, 1, lut);
  for (float v : lut) CHECK(v == doctest::Approx(0.7f));
  moire::rasterize_lfo_curve(nullptr, nullptr, 0, lut);
  for (float v : lut) CHECK(v == doctest::Approx(0.0f));
}

TEST_CASE("rasterize: out-of-range x is clamped without crashing") {
  // 最初の点が x>0、最後が x<1 でも端はクランプされる。
  const float xs[] = {0.25f, 0.75f};
  const float ys[] = {0.2f, 0.8f};
  std::array<float, 256> lut{};
  moire::rasterize_lfo_curve(xs, ys, 2, lut);
  CHECK(lut.front() == doctest::Approx(0.2f).epsilon(0.01f));  // x<0.25 → ys[0]
  CHECK(lut.back() == doctest::Approx(0.8f).epsilon(0.01f));   // x>0.75 → ys[1]
}
