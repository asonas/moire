#include "moire/filter.hpp"

#include <algorithm>
#include <cmath>

namespace moire {

void Filter::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void Filter::setCutoffHz(double hz) noexcept {
  cutoff_hz_.store(std::clamp(hz, 20.0, 20000.0), std::memory_order_relaxed);
}

void Filter::setResonance(double q) noexcept {
  resonance_.store(std::clamp(q, 0.5, 20.0), std::memory_order_relaxed);
}

void Filter::setType(Type type) noexcept {
  type_.store(type, std::memory_order_relaxed);
}

double Filter::cutoffHz() const noexcept {
  return cutoff_hz_.load(std::memory_order_relaxed);
}

double Filter::resonance() const noexcept {
  return resonance_.load(std::memory_order_relaxed);
}

Filter::Type Filter::type() const noexcept {
  return type_.load(std::memory_order_relaxed);
}

void Filter::reset() noexcept {
  ic1eq_ = 0.0f;
  ic2eq_ = 0.0f;
}

static constexpr double kPi = 3.14159265358979323846;

float Filter::process(float input) noexcept {
  const double cutoff = cutoff_hz_.load(std::memory_order_relaxed);
  return process(input, cutoff);
}

float Filter::process(float input, double cutoff_hz) noexcept {
  const double q = resonance_.load(std::memory_order_relaxed);
  const Type type = type_.load(std::memory_order_relaxed);

  const double cutoff = std::clamp(cutoff_hz, 20.0, 20000.0);
  const double g = std::tan(kPi * cutoff / sample_rate_);
  const double k = 1.0 / q;
  const double a1 = 1.0 / (1.0 + g * (g + k));
  const double a2 = g * a1;
  const double a3 = g * a2;

  const double in_d = static_cast<double>(input);
  const double v3 = in_d - static_cast<double>(ic2eq_);
  const double v1 = a1 * static_cast<double>(ic1eq_) + a2 * v3;
  const double v2 = static_cast<double>(ic2eq_) + a2 * static_cast<double>(ic1eq_) + a3 * v3;
  ic1eq_ = static_cast<float>(2.0 * v1 - static_cast<double>(ic1eq_));
  ic2eq_ = static_cast<float>(2.0 * v2 - static_cast<double>(ic2eq_));

  switch (type) {
    case Type::LPF: return static_cast<float>(v2);
    case Type::BPF: return static_cast<float>(v1);
    case Type::HPF: return static_cast<float>(in_d - k * v1 - v2);
  }
  return input;
}

}  // namespace moire
