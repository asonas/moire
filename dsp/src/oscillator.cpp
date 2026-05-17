#include "moire/oscillator.hpp"

#include <cstring>

namespace moire {

WavetableOscillator::WavetableOscillator() {
  table_.assign(kMaxFrames * kFrameSize, 0.0f);
}

void WavetableOscillator::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
  // 周波数を変えずにサンプルレートだけ変わったケースに備え、
  // phase_increment_ は setFrequency 呼び出しまで据え置く。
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
  current_frame_ = 0;
}

void WavetableOscillator::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableOscillator::processSample() noexcept {
  if (num_frames_ == 0) return 0.0f;

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  const float* frame = table_.data() + current_frame_ * kFrameSize;
  const float out = frame[i0] * (1.0f - frac) + frame[i1] * frac;

  phase_ += phase_increment_.load(std::memory_order_relaxed);
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
