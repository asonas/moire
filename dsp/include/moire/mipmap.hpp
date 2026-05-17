#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "moire/oscillator.hpp"

namespace moire {

inline constexpr std::size_t kNumMipLevels = 9;

struct FrameMipmap {
  std::array<std::array<float, WavetableOscillator::kFrameSize>, kNumMipLevels> levels{};
};

// 1 フレーム (kFrameSize サンプル) から 9 段のバンド制限 mipmap を構築する。
// level 0 は元波形 (FFT 往復後の数値誤差のみ)。level L は harmonic 1..(kFrameSize/2 >> L)
// のみを残し、それ以上の bin をゼロにした逆 FFT 結果。
// input.size() < kFrameSize の場合は全レベルを 0 で埋める。
// main thread から呼ばれる前提 (内部で std::vector を確保する)。
void build_band_limited_frame(std::span<const float> input, FrameMipmap& out) noexcept;

}  // namespace moire
