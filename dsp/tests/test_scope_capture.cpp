#include <doctest/doctest.h>

#include <moire/scope_capture.hpp>

#include <cmath>
#include <vector>

TEST_CASE("ScopeCapture push publish copy roundtrip") {
  moire::ScopeCapture scope;
  scope.reset();

  for (int i = 0; i < 600; ++i) {
    scope.push(moire::ScopeTraceId::Osc1, std::sin(static_cast<float>(i) * 0.1f));
  }
  scope.publish();

  std::vector<float> out(moire::ScopeCapture::kBufferSize);
  CHECK(scope.copyTrace(moire::ScopeTraceId::Osc1, out));

  bool any_nonzero = false;
  for (float v : out) {
    if (std::fabs(v) > 1e-6f) any_nonzero = true;
  }
  CHECK(any_nonzero);
}

TEST_CASE("ScopeCapture returns last kBufferSize samples") {
  moire::ScopeCapture scope;
  scope.reset();

  for (int i = 0; i < 1000; ++i) {
    scope.push(moire::ScopeTraceId::OutL, static_cast<float>(i));
  }
  scope.publish();

  std::vector<float> out(moire::ScopeCapture::kBufferSize);
  CHECK(scope.copyTrace(moire::ScopeTraceId::OutL, out));

  CHECK(out.back() == doctest::Approx(999.0f));
  CHECK(out[moire::ScopeCapture::kBufferSize - 2] == doctest::Approx(998.0f));
}

TEST_CASE("ScopeCapture copy rejects invalid dest size") {
  moire::ScopeCapture scope;
  std::vector<float> empty;
  std::vector<float> too_big(moire::ScopeCapture::kBufferSize + 1);
  CHECK_FALSE(scope.copyTrace(moire::ScopeTraceId::OutR, empty));
  CHECK_FALSE(scope.copyTrace(moire::ScopeTraceId::OutR, too_big));
}

TEST_CASE("ScopeCapture silent trace is zero") {
  moire::ScopeCapture scope;
  scope.reset();
  scope.publish();

  std::vector<float> out(moire::ScopeCapture::kBufferSize);
  CHECK(scope.copyTrace(moire::ScopeTraceId::Osc2, out));
  for (float v : out) {
    CHECK(v == doctest::Approx(0.0f));
  }
}
