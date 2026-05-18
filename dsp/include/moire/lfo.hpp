#pragma once

#include <atomic>
#include <cstdint>

namespace moire {

class LFO {
 public:
  enum class Waveform : std::uint8_t { Sine = 0, Triangle = 1, Square = 2, Saw = 3 };

  LFO() = default;

  void setSampleRate(double sr) noexcept;
  void setRateHz(double hz) noexcept;
  void setWaveform(Waveform wf) noexcept;

  double rateHz() const noexcept;
  Waveform waveform() const noexcept;

  float tick() noexcept;
  void reset() noexcept;

 private:
  std::atomic<double> rate_hz_{1.0};
  std::atomic<Waveform> waveform_{Waveform::Sine};

  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
};

}  // namespace moire
