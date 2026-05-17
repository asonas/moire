#include <doctest/doctest.h>
#include <moire/mipmap.hpp>
#include <moire/oscillator.hpp>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace {

constexpr std::size_t kFrameSize = moire::WavetableOscillator::kFrameSize;

// テスト用に多数の倍音を含む波形を生成する (高次倍音に十分なエネルギーを持たせる)。
// 全 1..1023 倍音を等振幅で含めることで、上位 mip level (harmonic 1..4 のみ残す)
// で総エネルギーがほぼゼロまで落ちることを検証する。
std::vector<float> make_rich_frame() {
  std::vector<float> input(kFrameSize);
  constexpr int kMaxHarmonic = 1023;  // < N/2
  for (std::size_t n = 0; n < kFrameSize; ++n) {
    const double t = static_cast<double>(n) / static_cast<double>(kFrameSize);
    double v = 0.0;
    for (int h = 1; h <= kMaxHarmonic; ++h) {
      v += std::sin(2.0 * std::numbers::pi * static_cast<double>(h) * t);
    }
    input[n] = static_cast<float>(v);
  }
  return input;
}

double frame_energy(const std::array<float, kFrameSize>& frame) {
  double e = 0.0;
  for (float v : frame) {
    e += static_cast<double>(v) * static_cast<double>(v);
  }
  return e;
}

}  // namespace

TEST_CASE("mipmap: level 0 reproduces input within FFT round-trip tolerance") {
  const std::vector<float> input = make_rich_frame();
  moire::FrameMipmap mm;
  moire::build_band_limited_frame(input, mm);
  for (std::size_t n = 0; n < kFrameSize; ++n) {
    CHECK(mm.levels[0][n] == doctest::Approx(input[n]).epsilon(1e-3));
  }
}

TEST_CASE("mipmap: higher levels attenuate harmonics monotonically (energy non-increasing)") {
  const std::vector<float> input = make_rich_frame();
  moire::FrameMipmap mm;
  moire::build_band_limited_frame(input, mm);
  double prev = frame_energy(mm.levels[0]);
  for (std::size_t L = 1; L < moire::kNumMipLevels; ++L) {
    const double cur = frame_energy(mm.levels[L]);
    CHECK(cur <= prev + 1e-3);
    prev = cur;
  }
}

TEST_CASE("mipmap: top level retains only a tiny number of harmonics") {
  const std::vector<float> input = make_rich_frame();
  moire::FrameMipmap mm;
  moire::build_band_limited_frame(input, mm);
  const double e0 = frame_energy(mm.levels[0]);
  const double e_top = frame_energy(mm.levels[moire::kNumMipLevels - 1]);
  CHECK(e_top < e0 * 0.01);
}
