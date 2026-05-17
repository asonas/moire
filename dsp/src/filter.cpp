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

float Filter::process(float input) noexcept {
  return input;  // placeholder
}

}  // namespace moire
