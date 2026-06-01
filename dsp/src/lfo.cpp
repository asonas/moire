#include "moire/lfo.hpp"

#include "moire/lfo_curve.hpp"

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

void LFO::setCustomCurve(const float* xs, const float* ys, std::size_t count) noexcept {
  const std::uint32_t active = curve_index_.load(std::memory_order_relaxed);
  const std::uint32_t inactive = active ^ 1u;
  rasterize_lfo_curve(xs, ys, count, curve_lut_[inactive]);
  curve_index_.store(inactive, std::memory_order_release);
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

void LFO::setLoopback(bool enabled, double start, double end) noexcept {
  loop_enabled_.store(enabled, std::memory_order_relaxed);
  loop_start_.store(std::clamp(start, 0.0, 1.0), std::memory_order_relaxed);
  loop_end_.store(std::clamp(end, 0.0, 1.0), std::memory_order_relaxed);
}

void LFO::retrigger() noexcept {
  retrigger_pending_.store(true, std::memory_order_relaxed);
}

float LFO::tick() noexcept {
  if (retrigger_pending_.exchange(false, std::memory_order_relaxed)) {
    phase_ = 0.0;
  }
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
    case Waveform::Custom: {
      const auto& lut = curve_lut_[curve_index_.load(std::memory_order_acquire)];
      const double pos = phase_ * static_cast<double>(kCurveSize);
      const std::size_t i0 = static_cast<std::size_t>(pos) % kCurveSize;
      const std::size_t i1 = (i0 + 1) % kCurveSize;
      const float frac = static_cast<float>(pos - std::floor(pos));
      const float y = lut[i0] + (lut[i1] - lut[i0]) * frac;
      out = 2.0f * y - 1.0f;  // [0,1] → [-1,1]
      break;
    }
  }

  phase_ += rate / sample_rate_;
  if (loop_enabled_.load(std::memory_order_relaxed)) {
    const double ls = loop_start_.load(std::memory_order_relaxed);
    const double le = loop_end_.load(std::memory_order_relaxed);
    const double span = le - ls;
    if (span > 0.0) {
      while (phase_ >= le) phase_ -= span;
    } else if (phase_ >= 1.0) {
      phase_ -= 1.0;
    }
  } else if (phase_ >= 1.0) {
    phase_ -= 1.0;
  }

  return out;
}

}  // namespace moire
