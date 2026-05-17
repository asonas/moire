#pragma once

#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = 2048;
  static constexpr std::size_t kMaxFrames = 256;

  WavetableOscillator();

  // メインスレッド: アロケOK
  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;

  // リアルタイムスレッド: アロケ・例外なし
  float processSample() noexcept;
  void resetPhase() noexcept;

  std::size_t numFrames() const noexcept { return num_frames_; }

private:
  std::vector<float> table_;  // size = kMaxFrames * kFrameSize (constructor で確保)
  std::size_t num_frames_ = 0;
  std::size_t current_frame_ = 0;
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;                       // [0.0, 1.0)、RT スレッド専有
  std::atomic<double> phase_increment_{0.0}; // freq / sr、main/RT 間共有
};

}  // namespace moire
