#include "moire/oscillator.hpp"

#include <algorithm>
#include <cstring>

namespace moire {

WavetableOscillator::WavetableOscillator() {
  table_.assign(kMaxFrames * kFrameSize, 0.0f);
}

void WavetableOscillator::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableOscillator::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

void WavetableOscillator::loadWavetable(std::span<const float> data,
                                        std::size_t num_frames) noexcept {
  const std::size_t expected = num_frames * kFrameSize;
  if (num_frames == 0 || num_frames > kMaxFrames || data.size() < expected) {
    num_frames_ = 0;
    return;
  }
  std::memcpy(table_.data(), data.data(), expected * sizeof(float));
  num_frames_ = num_frames;
  frame_position_.store(0.0, std::memory_order_relaxed);
}

void WavetableOscillator::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableOscillator::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableOscillator::processSample() noexcept {
  if (num_frames_ == 0) return 0.0f;

  const double max_pos = static_cast<double>(num_frames_ - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, num_frames_ - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  const float* frame0 = table_.data() + f0 * kFrameSize;
  const float* frame1 = table_.data() + f1 * kFrameSize;
  const float s0 = frame0[i0] * (1.0f - frac) + frame0[i1] * frac;
  const float s1 = frame1[i0] * (1.0f - frac) + frame1[i1] * frac;
  const float out = s0 * (1.0f - fblend) + s1 * fblend;

  phase_ += phase_increment_.load(std::memory_order_relaxed);
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
