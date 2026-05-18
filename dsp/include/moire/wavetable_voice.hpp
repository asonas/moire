#pragma once

#include <atomic>
#include <cstddef>

#include "moire/frame_constants.hpp"
#include "moire/wavetable_store.hpp"

namespace moire {

class WavetableVoice {
public:
  WavetableVoice() = default;

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void setFramePosition(double position) noexcept;
  void resetPhase() noexcept;

  // RT thread から呼ぶ。store の active snapshot を tri-linear で参照する。
  float processSample(const WavetableStore& store) noexcept;

  // RT thread。pitch_factor は phase_increment への倍率 (1.0 = 変調なし)、
  // frame_position_offset は frame_position に加算するオフセット (0.0 = 変調なし)。
  float processSample(const WavetableStore& store,
                      double pitch_factor,
                      double frame_position_offset) noexcept;

private:
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};

}  // namespace moire
