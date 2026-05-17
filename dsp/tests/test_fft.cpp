#include <doctest/doctest.h>
#include <moire/fft.hpp>

#include <cmath>
#include <numbers>
#include <vector>

TEST_CASE("fft: forward then inverse recovers original signal") {
  constexpr std::size_t N = 1024;
  std::vector<float> re(N), im(N), re_copy(N);
  for (std::size_t n = 0; n < N; ++n) {
    re[n] = std::sin(2.0 * std::numbers::pi * 5.0 * static_cast<double>(n) / N)
          + 0.3f * std::cos(2.0 * std::numbers::pi * 17.0 * static_cast<double>(n) / N);
    im[n] = 0.0f;
    re_copy[n] = re[n];
  }
  moire::fft(re, im, false);
  moire::fft(re, im, true);
  for (std::size_t n = 0; n < N; ++n) {
    CHECK(re[n] == doctest::Approx(re_copy[n]).epsilon(1e-4));
    CHECK(std::abs(im[n]) < 1e-4);
  }
}

TEST_CASE("fft: 5-cycle sine peaks at bin 5 (and mirror bin N-5)") {
  constexpr std::size_t N = 256;
  std::vector<float> re(N), im(N, 0.0f);
  for (std::size_t n = 0; n < N; ++n) {
    re[n] = std::sin(2.0 * std::numbers::pi * 5.0 * static_cast<double>(n) / N);
  }
  moire::fft(re, im, false);
  std::vector<float> mag(N);
  for (std::size_t k = 0; k < N; ++k) mag[k] = std::hypot(re[k], im[k]);
  // 上位ピークは bin 5 と bin N-5 = 251 のはず
  std::size_t peak = 0;
  for (std::size_t k = 1; k < N / 2; ++k) {
    if (mag[k] > mag[peak]) peak = k;
  }
  CHECK(peak == 5);
  CHECK(mag[5] > mag[4] * 10.0f);
  CHECK(mag[5] > mag[6] * 10.0f);
  // Real input: |X[N-k]| == |X[k]|. 5 cycle → bin 5 と bin N-5 = 251 が対称。
  CHECK(mag[N - 5] == doctest::Approx(mag[5]).epsilon(1e-4));
}

TEST_CASE("fft: size must be a power of two") {
  std::vector<float> re = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f};
  std::vector<float> im = {0.5f, -0.5f, 0.5f, -0.5f, 0.5f, -0.5f, 0.5f};
  const std::vector<float> re_orig = re;
  const std::vector<float> im_orig = im;
  // power-of-two でない場合は何もせずに早期 return する (=入力不変)
  moire::fft(re, im, false);
  for (std::size_t i = 0; i < re.size(); ++i) {
    CHECK(re[i] == re_orig[i]);
    CHECK(im[i] == im_orig[i]);
  }
}
