#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

#include "moire/frame_constants.hpp"
#include "moire/mipmap.hpp"

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = moire::kFrameSize;
  static constexpr std::size_t kMaxFrames = moire::kMaxFrames;

  WavetableOscillator();

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  void setFramePosition(double position) noexcept;  // [0.0, num_frames - 1]

  float processSample() noexcept;
  void resetPhase() noexcept;

  std::size_t numFrames() const noexcept;

private:
  struct TableSnapshot {
    std::vector<FrameMipmap> frames;  // size == num_frames
    std::size_t num_frames = 0;
  };

  // 二面バッファ: writer (main) は inactive 側を書き換え、active_index_ を release-store で公開。
  // reader (RT) は active_index_ を acquire-load して active 側を読む。
  std::array<TableSnapshot, 2> tables_;
  std::atomic<std::size_t> active_index_{0};

  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};

}  // namespace moire
