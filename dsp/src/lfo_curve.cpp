#include "moire/lfo_curve.hpp"

#include <algorithm>

namespace moire {

namespace {

// 点列を x で評価する (区分線形)。count>=2 前提。
float eval_curve(const float* xs, const float* ys, std::size_t count, float x) noexcept {
  const float lo = xs[0];
  const float hi = xs[count - 1];
  const float cx = std::clamp(x, lo, hi);
  for (std::size_t j = 0; j + 1 < count; ++j) {
    const float x0 = xs[j];
    const float x1 = xs[j + 1];
    if (cx <= x1) {
      const float span = x1 - x0;
      if (span <= 0.0f) return ys[j + 1];  // 退化 (同一/逆転 x) は段差扱い
      const float t = (cx - x0) / span;
      return ys[j] + (ys[j + 1] - ys[j]) * t;
    }
  }
  return ys[count - 1];
}

}  // namespace

void rasterize_lfo_curve(const float* xs, const float* ys, std::size_t count,
                         std::span<float> lut) noexcept {
  const std::size_t size = lut.size();
  if (size == 0) return;
  if (count == 0) {
    std::fill(lut.begin(), lut.end(), 0.0f);
    return;
  }
  if (count == 1) {
    std::fill(lut.begin(), lut.end(), ys[0]);
    return;
  }
  for (std::size_t i = 0; i < size; ++i) {
    const float x = static_cast<float>(i) / static_cast<float>(size);
    lut[i] = eval_curve(xs, ys, count, x);
  }
}

}  // namespace moire
