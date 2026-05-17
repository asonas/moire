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

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  void setFramePosition(double position) noexcept;  // [0.0, num_frames - 1]

  float processSample() noexcept;
  void resetPhase() noexcept;

  std::size_t numFrames() const noexcept { return num_frames_; }

private:
  std::vector<float> table_;
  std::size_t num_frames_ = 0;
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};

}  // namespace moire
