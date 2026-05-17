#include <doctest/doctest.h>
#include "moire/filter.hpp"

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

TEST_CASE("Filter passes input unchanged with placeholder process") {
  moire::Filter f;
  CHECK(f.process(0.5f) == doctest::Approx(0.5f));
  CHECK(f.process(-0.3f) == doctest::Approx(-0.3f));
}
