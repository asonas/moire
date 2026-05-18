#include "moire/lfo.hpp"

#include <algorithm>
#include <cmath>

namespace moire {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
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
  const double rate = rate_hz_.load(std::memory_order_relaxed);
  const Waveform wf = waveform_.load(std::memory_order_relaxed);

  float out = 0.0f;
  switch (wf) {
    case Waveform::Sine:
      out = static_cast<float>(std::sin(kTwoPi * phase_));
      break;
    case Waveform::Triangle:
      out = phase_ < 0.5
        ? static_cast<float>(-1.0 + 4.0 * phase_)
        : static_cast<float>(3.0 - 4.0 * phase_);
      break;
    case Waveform::Square:
      out = phase_ < 0.5 ? 1.0f : -1.0f;
      break;
    case Waveform::Saw:
      out = static_cast<float>(2.0 * phase_ - 1.0);
      break;
  }

  phase_ += rate / sample_rate_;
  if (phase_ >= 1.0) phase_ -= 1.0;

  return out;
}

}  // namespace moire
