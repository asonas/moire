#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace moire {

class LFO {
 public:
  enum class Waveform : std::uint8_t { Sine = 0, Triangle = 1, Square = 2, Saw = 3, Custom = 4 };

  static constexpr std::size_t kCurveSize = 256;

  LFO() = default;

  void setSampleRate(double sr) noexcept;
  void setRateHz(double hz) noexcept;
  void setWaveform(Waveform wf) noexcept;

  // カスタムカーブを設定する (main thread)。点列 (xs,ys) を LUT にラスタライズし、
  // ダブルバッファで RT セーフに公開する。y は [0,1] 想定、tick は 2y-1 で [-1,1] を返す。
  void setCustomCurve(const float* xs, const float* ys, std::size_t count) noexcept;

  double rateHz() const noexcept;
  Waveform waveform() const noexcept;

  float tick() noexcept;
  void reset() noexcept;

 private:
  std::atomic<double> rate_hz_{1.0};
  std::atomic<Waveform> waveform_{Waveform::Sine};

  double sample_rate_ = 48000.0;
  double phase_ = 0.0;

  std::array<float, kCurveSize> curve_lut_[2]{};
  std::atomic<std::uint32_t> curve_index_{0};
};

}  // namespace moire
