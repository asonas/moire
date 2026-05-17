#pragma once

#include <atomic>
#include <cstddef>
#include <span>

#include "moire/frame_constants.hpp"
#include "moire/wavetable_store.hpp"

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = moire::kFrameSize;
  static constexpr std::size_t kMaxFrames = moire::kMaxFrames;

  WavetableOscillator();

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  void setFramePosition(double position) noexcept;

  float processSample() noexcept;
  void resetPhase() noexcept;

  std::size_t numFrames() const noexcept { return store_.numFrames(); }

private:
  WavetableStore store_;
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};

}  // namespace moire
