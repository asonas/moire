#pragma once

#include <atomic>
#include <cstdint>

namespace moire {

// Zavalishin TPT/ZDF State-variable filter。LPF / HPF / BPF を 1 つの構造から取り出す。
// Main thread は atomic param のみ書き換え、RT thread の process() が毎サンプル load する。
class Filter {
 public:
  enum class Type : std::uint8_t { LPF = 0, HPF = 1, BPF = 2 };

  Filter() = default;

  // Main thread
  void setSampleRate(double sr) noexcept;
  void setCutoffHz(double hz) noexcept;     // clamp [20, 20000]
  void setResonance(double q) noexcept;      // clamp [0.5, 20]
  void setType(Type type) noexcept;
  void setDrive(double drive) noexcept;      // clamp [0, 1]。0 = clean (bypass)

  // Observation (test 用)
  double cutoffHz() const noexcept;
  double resonance() const noexcept;
  Type type() const noexcept;
  double drive() const noexcept;

  // RT thread。1 サンプル処理。
  float process(float input) noexcept;
  // RT thread。cutoff を明示的に渡す版。env モジュレーション用。Q / Type / drive は内部 atomic を使う。
  float process(float input, double cutoff_hz) noexcept;
  // RT thread。cutoff と drive を明示的に渡す版。LFO / mod matrix 変調用。Q と Type は内部 atomic を使う。
  float process(float input, double cutoff_hz, double drive) noexcept;

  // RT thread。状態を 0 にリセット。
  void reset() noexcept;

 private:
  std::atomic<double> cutoff_hz_{20000.0};
  std::atomic<double> resonance_{0.707};
  std::atomic<Type> type_{Type::LPF};
  std::atomic<double> drive_{0.0};

  // RT thread exclusive
  double sample_rate_ = 48000.0;
  float ic1eq_ = 0.0f;
  float ic2eq_ = 0.0f;
};

}  // namespace moire
