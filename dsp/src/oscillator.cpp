#include "moire/oscillator.hpp"

#include <algorithm>
#include <array>
#include <cmath>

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

  // Mip level: log2(kFrameSize * |phi_inc|)
  const double phi_inc = phase_increment_.load(std::memory_order_relaxed);
  const double phi_abs = std::abs(phi_inc);
  double level_f = 0.0;
  if (phi_abs > 0.0) {
    level_f = std::log2(static_cast<double>(kFrameSize) * phi_abs);
  }
  level_f = std::clamp(level_f, 0.0, static_cast<double>(kNumMipLevels - 1));
  const std::size_t l0 = static_cast<std::size_t>(level_f);
  const std::size_t l1 = std::min(l0 + 1, kNumMipLevels - 1);
  const float lblend = static_cast<float>(level_f - static_cast<double>(l0));

  // Frame position
  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  // Phase
  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  auto lerp_phase = [&](const std::array<float, kFrameSize>& lvl) noexcept {
    return lvl[i0] * (1.0f - frac) + lvl[i1] * frac;
  };

  // Tri-linear: level × frame × phase
  const float f0l0 = lerp_phase(snap.frames[f0].levels[l0]);
  const float f1l0 = lerp_phase(snap.frames[f1].levels[l0]);
  const float f0l1 = lerp_phase(snap.frames[f0].levels[l1]);
  const float f1l1 = lerp_phase(snap.frames[f1].levels[l1]);
  const float frame_blend_l0 = f0l0 * (1.0f - fblend) + f1l0 * fblend;
  const float frame_blend_l1 = f0l1 * (1.0f - fblend) + f1l1 * fblend;
  const float out = frame_blend_l0 * (1.0f - lblend) + frame_blend_l1 * lblend;

  phase_ += phase_increment_.load(std::memory_order_relaxed);
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
