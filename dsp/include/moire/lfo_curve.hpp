#pragma once

#include <cstddef>
#include <span>

namespace moire {

// 点列 (xs, ys) を区分線形で LUT にラスタライズする。
// xs は [0, 1] 昇順を想定。範囲外/退化はクランプで安全側に倒す。
// count < 2 のときは LUT を 0 で埋める (count==1 は ys[0] で埋める)。
// y は [0, 1] 想定だが値域の制約は課さない。
void rasterize_lfo_curve(const float* xs, const float* ys, std::size_t count,
                         std::span<float> lut) noexcept;

}  // namespace moire
