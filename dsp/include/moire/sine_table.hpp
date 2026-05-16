#pragma once

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace moire {

// N サンプルでサイン波1周期を表すテーブルを生成する。
// 戻り値は [-1.0, 1.0] の float、要素 i は sin(2*pi*i/N)。
inline std::vector<float> generate_sine_table(std::size_t n) {
  std::vector<float> out(n);
  const double two_pi = 2.0 * std::numbers::pi;
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = static_cast<float>(std::sin(two_pi * static_cast<double>(i) / static_cast<double>(n)));
  }
  return out;
}

}  // namespace moire
