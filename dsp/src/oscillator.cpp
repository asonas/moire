#include "moire/oscillator.hpp"

#include <algorithm>

#include "moire/mipmap.hpp"

namespace moire {

WavetableOscillator::WavetableOscillator() = default;

void WavetableOscillator::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableOscillator::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

std::size_t WavetableOscillator::numFrames() const noexcept {
  const std::size_t i = active_index_.load(std::memory_order_acquire);
  return tables_[i].num_frames;
}

void WavetableOscillator::loadWavetable(std::span<const float> data,
                                        std::size_t num_frames) noexcept {
  const std::size_t expected = num_frames * kFrameSize;
  const std::size_t active = active_index_.load(std::memory_order_relaxed);
  const std::size_t inactive = 1 - active;
  TableSnapshot& dst = tables_[inactive];

  if (num_frames == 0 || num_frames > kMaxFrames || data.size() < expected) {
    dst.frames.clear();
    dst.num_frames = 0;
  } else {
    dst.frames.resize(num_frames);
    for (std::size_t f = 0; f < num_frames; ++f) {
      const std::span<const float> frame_input{data.data() + f * kFrameSize, kFrameSize};
      build_band_limited_frame(frame_input, dst.frames[f]);
    }
    dst.num_frames = num_frames;
  }

  frame_position_.store(0.0, std::memory_order_relaxed);
  active_index_.store(inactive, std::memory_order_release);
}

void WavetableOscillator::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableOscillator::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableOscillator::processSample() noexcept {
  const std::size_t i = active_index_.load(std::memory_order_acquire);
  const TableSnapshot& snap = tables_[i];
  if (snap.num_frames == 0) return 0.0f;

  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  // Task 4: まだ level 0 のみを読む。tri-linear は Task 5 で導入する。
  const auto& frame0_level0 = snap.frames[f0].levels[0];
  const auto& frame1_level0 = snap.frames[f1].levels[0];
  const float s0 = frame0_level0[i0] * (1.0f - frac) + frame0_level0[i1] * frac;
  const float s1 = frame1_level0[i0] * (1.0f - frac) + frame1_level0[i1] * frac;
  const float out = s0 * (1.0f - fblend) + s1 * fblend;

  phase_ += phase_increment_.load(std::memory_order_relaxed);
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
