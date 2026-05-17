#pragma once

#include <cmath>

namespace moire {

// tanh-based soft clipper. 小信号はほぼ素通し、|x| が大きいと ±1 に漸近する。
inline float soft_clip(float x) noexcept {
  return std::tanh(x);
}

}  // namespace moire
