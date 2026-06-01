#pragma once

#include <cmath>
#include <numbers>

namespace moire {

// 専用サブオシレータ。位相アキュムレータ式。0=Sine, 1=Square。
class SubOscillator {
 public:
  void setSampleRate(double sr) noexcept { sample_rate_ = sr > 0.0 ? sr : 48000.0; }
  void setFrequency(double hz) noexcept { freq_hz_ = hz; }
  void setWaveform(int wf) noexcept { waveform_ = wf; }  // 0=Sine, 1=Square
  void reset() noexcept { phase_ = 0.0; }

  float tick() noexcept {
    const float out = (waveform_ == 1)
        ? (phase_ < 0.5 ? 1.0f : -1.0f)
        : static_cast<float>(std::sin(2.0 * std::numbers::pi * phase_));
    phase_ += freq_hz_ / sample_rate_;
    if (phase_ >= 1.0) phase_ -= 1.0;
    return out;
  }

 private:
  double sample_rate_ = 48000.0;
  double freq_hz_ = 0.0;
  int waveform_ = 0;
  double phase_ = 0.0;
};

}  // namespace moire
