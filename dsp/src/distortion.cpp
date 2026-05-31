#include "moire/distortion.hpp"

#include <algorithm>
#include <cmath>

namespace moire {

namespace {
constexpr double kMaxDriveGain = 23.0;  // drive=1 で pre-gain 24x
}  // namespace

void Distortion::setDrive(double drive) noexcept {
  const double clamped = std::clamp(drive, 0.0, 1.0);
  pre_gain_ = static_cast<float>(1.0 + clamped * kMaxDriveGain);
}

void Distortion::setMix(double mix) noexcept {
  mix_ = static_cast<float>(std::clamp(mix, 0.0, 1.0));
}

float Distortion::process(float x) const noexcept {
  if (mode_ == Mode::None || mix_ <= 0.0f) {
    return x;
  }
  const float driven = x * pre_gain_;
  float shaped = x;
  switch (mode_) {
    case Mode::Hard:
      shaped = std::clamp(driven, -1.0f, 1.0f);
      break;
    case Mode::Soft:
      shaped = std::tanh(driven);
      break;
    case Mode::Asym:
      // 正負で gain を変え非対称にする。偶数次倍音が出てベースが太くなる。
      shaped = (driven >= 0.0f) ? std::tanh(driven) : std::tanh(driven * 0.7f);
      break;
    case Mode::None:
      break;
  }
  return x * (1.0f - mix_) + shaped * mix_;
}

}  // namespace moire
