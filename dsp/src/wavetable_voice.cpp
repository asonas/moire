#include "moire/wavetable_voice.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "moire/mipmap.hpp"

namespace moire {

void WavetableVoice::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableVoice::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

void WavetableVoice::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableVoice::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableVoice::processSample(const WavetableStore& store) noexcept {
  return processSample(store, 1.0, 0.0);
}

float WavetableVoice::processSample(const WavetableStore& store,
                                    double pitch_factor,
                                    double frame_position_offset) noexcept {
  const std::size_t i = store.activeIndex();
  const TableSnapshot& snap = store.snapshot(i);
  if (snap.num_frames == 0) return 0.0f;

  const double effective_phase_inc =
      phase_increment_.load(std::memory_order_relaxed) * pitch_factor;
  const double phi_abs = std::abs(effective_phase_inc);
  double level_f = 0.0;
  if (phi_abs > 0.0) {
    level_f = std::log2(static_cast<double>(kFrameSize) * phi_abs);
  }
  level_f = std::clamp(level_f, 0.0, static_cast<double>(kNumMipLevels - 1));
  const std::size_t l0 = static_cast<std::size_t>(level_f);
  const std::size_t l1 = std::min(l0 + 1, kNumMipLevels - 1);
  const float lblend = static_cast<float>(level_f - static_cast<double>(l0));

  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double effective_frame =
      frame_position_.load(std::memory_order_relaxed) + frame_position_offset;
  effective_frame = std::clamp(effective_frame, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(effective_frame);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(effective_frame - static_cast<double>(f0));

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  auto lerp_phase = [&](const std::array<float, kFrameSize>& lvl) noexcept {
    return lvl[i0] * (1.0f - frac) + lvl[i1] * frac;
  };

  const float f0l0 = lerp_phase(snap.frames[f0].levels[l0]);
  const float f1l0 = lerp_phase(snap.frames[f1].levels[l0]);
  const float f0l1 = lerp_phase(snap.frames[f0].levels[l1]);
  const float f1l1 = lerp_phase(snap.frames[f1].levels[l1]);
  const float frame_blend_l0 = f0l0 * (1.0f - fblend) + f1l0 * fblend;
  const float frame_blend_l1 = f0l1 * (1.0f - fblend) + f1l1 * fblend;
  const float out = frame_blend_l0 * (1.0f - lblend) + frame_blend_l1 * lblend;

  phase_ += effective_phase_inc;
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
