#pragma once

#include <atomic>
#include <cstdint>

namespace moire {

// 線形 ADSR エンベロープ。main thread は atomic param + pending flag のみを書き換え、
// 内部 stage / level は RT thread の tick() が専有する。
class Envelope {
 public:
  enum class Stage { Idle, Attack, Decay, Sustain, Release };
  enum class Pending : std::uint8_t { None = 0, NoteOn = 1, NoteOff = 2 };

  Envelope() = default;

  // Main thread。
  void setSampleRate(double sr) noexcept;
  void setAttackSeconds(double s) noexcept;
  void setDecaySeconds(double s) noexcept;
  void setSustainLevel(double v) noexcept;  // clamp [0, 1]
  void setReleaseSeconds(double s) noexcept;

  // Main thread。pending flag を立てるだけ。次の tick() で消費される。
  void noteOn() noexcept;
  void noteOff() noexcept;

  // RT thread。1 サンプル進めて現在の level [0..1] を返す。
  float tick() noexcept;

  // RT thread が見るための観測用。
  bool isIdle() const noexcept { return stage_ == Stage::Idle; }
  Stage stage() const noexcept { return stage_; }

 private:
  // UI thread parameters
  std::atomic<double> attack_sec_{0.005};
  std::atomic<double> decay_sec_{0.1};
  std::atomic<double> sustain_level_{0.7};
  std::atomic<double> release_sec_{0.2};

  // UI → RT 一方向コマンド。後勝ちセマンティクス: store() で前のイベントを上書きする。
  std::atomic<Pending> pending_{Pending::None};

  // RT thread exclusive
  double sample_rate_ = 48000.0;
  Stage stage_ = Stage::Idle;
  double level_ = 0.0;
  double attack_slope_ = 0.0;
  double decay_slope_ = 0.0;
  double cached_sustain_ = 0.7;
  double release_slope_ = 0.0;
};

}  // namespace moire
