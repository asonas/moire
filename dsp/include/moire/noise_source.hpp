#pragma once

#include <cstdint>

namespace moire {

// voice ごとのホワイトノイズ。決定的 xorshift32 で [-1, 1) を返す。
class NoiseSource {
 public:
  void seed(std::uint32_t s) noexcept { state_ = (s == 0u) ? 1u : s; }
  void reset() noexcept { state_ = 1u; }

  float tick() noexcept {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    // [0, 2^32) → [-1, 1)
    return static_cast<float>(state_) * (2.0f / 4294967296.0f) - 1.0f;
  }

 private:
  std::uint32_t state_ = 1u;
};

}  // namespace moire
