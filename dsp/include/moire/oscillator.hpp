#pragma once

#include <cstddef>
#include <span>

#include "moire/frame_constants.hpp"
#include "moire/wavetable_store.hpp"
#include "moire/wavetable_voice.hpp"

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = moire::kFrameSize;
  static constexpr std::size_t kMaxFrames = moire::kMaxFrames;

  WavetableOscillator() = default;

  void setSampleRate(double sr) noexcept { voice_.setSampleRate(sr); }
  void setFrequency(double hz) noexcept { voice_.setFrequency(hz); }
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept {
    store_.loadWavetable(data, num_frames);
    voice_.setFramePosition(0.0);
  }
  void setFramePosition(double position) noexcept { voice_.setFramePosition(position); }
  void resetPhase() noexcept { voice_.resetPhase(); }

  float processSample() noexcept { return voice_.processSample(store_); }
  std::size_t numFrames() const noexcept { return store_.numFrames(); }

private:
  WavetableStore store_;
  WavetableVoice voice_;
};

}  // namespace moire
