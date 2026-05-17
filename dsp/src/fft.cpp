#include "moire/fft.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace moire {

namespace {

bool is_power_of_two(std::size_t n) noexcept {
  return n >= 2 && (n & (n - 1)) == 0;
}

std::size_t reverse_bits(std::size_t x, std::size_t log2n) noexcept {
  std::size_t r = 0;
  for (std::size_t i = 0; i < log2n; ++i) {
    r = (r << 1) | (x & 1u);
    x >>= 1;
  }
  return r;
}

}  // namespace

void fft(std::span<float> re, std::span<float> im, bool inverse) noexcept {
  if (re.size() != im.size()) return;
  const std::size_t N = re.size();
  if (!is_power_of_two(N)) return;

  std::size_t log2n = 0;
  for (std::size_t t = N; t > 1; t >>= 1) ++log2n;

  // Bit-reverse permutation (in-place swap)
  for (std::size_t i = 0; i < N; ++i) {
    const std::size_t j = reverse_bits(i, log2n);
    if (j > i) {
      std::swap(re[i], re[j]);
      std::swap(im[i], im[j]);
    }
  }

  // Cooley-Tukey butterflies
  const double sign = inverse ? 1.0 : -1.0;
  for (std::size_t size = 2; size <= N; size <<= 1) {
    const std::size_t half = size >> 1;
    const double theta = sign * 2.0 * std::numbers::pi / static_cast<double>(size);
    const double wRe_step = std::cos(theta);
    const double wIm_step = std::sin(theta);
    for (std::size_t base = 0; base < N; base += size) {
      double wRe = 1.0, wIm = 0.0;
      for (std::size_t k = 0; k < half; ++k) {
        const std::size_t a = base + k;
        const std::size_t b = a + half;
        const double xRe = re[b];
        const double xIm = im[b];
        const double tRe = wRe * xRe - wIm * xIm;
        const double tIm = wRe * xIm + wIm * xRe;
        re[b] = static_cast<float>(re[a] - tRe);
        im[b] = static_cast<float>(im[a] - tIm);
        re[a] = static_cast<float>(re[a] + tRe);
        im[a] = static_cast<float>(im[a] + tIm);
        const double new_wRe = wRe * wRe_step - wIm * wIm_step;
        const double new_wIm = wRe * wIm_step + wIm * wRe_step;
        wRe = new_wRe;
        wIm = new_wIm;
      }
    }
  }

  if (inverse) {
    const float inv_n = 1.0f / static_cast<float>(N);
    for (std::size_t i = 0; i < N; ++i) {
      re[i] *= inv_n;
      im[i] *= inv_n;
    }
  }
}

}  // namespace moire
