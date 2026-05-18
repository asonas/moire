#include "moire/lfo.hpp"

#include <algorithm>
#include <cmath>

namespace moire {

namespace {
[[maybe_unused]] constexpr double kTwoPi = 6.28318530717958647692;
}

void LFO::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void LFO::setRateHz(double hz) noexcept {
  rate_hz_.store(std::clamp(hz, 0.01, 30.0), std::memory_order_relaxed);
}

void LFO::setWaveform(Waveform wf) noexcept {
  waveform_.store(wf, std::memory_order_relaxed);
}

double LFO::rateHz() const noexcept {
  return rate_hz_.load(std::memory_order_relaxed);
}

LFO::Waveform LFO::waveform() const noexcept {
  return waveform_.load(std::memory_order_relaxed);
}

void LFO::reset() noexcept {
  phase_ = 0.0;
}

float LFO::tick() noexcept {
  return 0.0f;
}

}  // namespace moire
