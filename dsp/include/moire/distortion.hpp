#pragma once

#include <cstdint>

namespace moire {

// master 出力段の波形整形ディストーション。状態を持たない per-sample 整形器。
// デフォルト (mode=None) は完全バイパス (恒等写像)。
class Distortion {
 public:
  enum class Mode : std::uint8_t {
    None = 0,  // bypass
    Soft = 1,  // tanh
    Asym = 2,  // 非対称 (偶数次倍音)
    Hard = 3,  // ハードクリップ
  };

  void setMode(Mode mode) noexcept { mode_ = mode; }
  void setDrive(double drive) noexcept;  // [0, 1] → pre-gain
  void setMix(double mix) noexcept;      // [0, 1] dry/wet

  float process(float x) const noexcept;

 private:
  Mode mode_ = Mode::None;
  float pre_gain_ = 1.0f;
  float mix_ = 1.0f;
};

}  // namespace moire
