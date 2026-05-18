#include "moire/envelope.hpp"

#include <algorithm>

namespace moire {

namespace {
constexpr double kMinSec = 1e-6;
}

void Envelope::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void Envelope::setAttackSeconds(double s) noexcept {
  attack_sec_.store(std::max(s, kMinSec), std::memory_order_relaxed);
}

void Envelope::setDecaySeconds(double s) noexcept {
  decay_sec_.store(std::max(s, kMinSec), std::memory_order_relaxed);
}

void Envelope::setSustainLevel(double v) noexcept {
  sustain_level_.store(std::clamp(v, 0.0, 1.0), std::memory_order_relaxed);
}

void Envelope::setReleaseSeconds(double s) noexcept {
  release_sec_.store(std::max(s, kMinSec), std::memory_order_relaxed);
}

void Envelope::noteOn() noexcept {
  pending_.store(Pending::NoteOn, std::memory_order_relaxed);
}

void Envelope::noteOff() noexcept {
  pending_.store(Pending::NoteOff, std::memory_order_relaxed);
}

float Envelope::tick() noexcept {
  // consume pending event (last-wins: store() overwrites any earlier event)
  const Pending event = pending_.exchange(Pending::None, std::memory_order_relaxed);
  if (event == Pending::NoteOn) {
    stage_ = Stage::Attack;
    // 現在の level_ から 1.0 まで attack_sec で到達するよう slope を再計算する。
    // level_ をゼロにリセットすると Sustain/Release 中のリトリガで段差ができ、Filter が click を鳴らす。
    const double attack_sec = attack_sec_.load(std::memory_order_relaxed);
    const double remaining = 1.0 - level_;
    attack_slope_ = remaining > 0.0 ? remaining / (attack_sec * sample_rate_) : 0.0;
  } else if (event == Pending::NoteOff) {
    if (stage_ != Stage::Idle) {
      stage_ = Stage::Release;
      const double release_sec = release_sec_.load(std::memory_order_relaxed);
      release_slope_ = level_ / (release_sec * sample_rate_);
    }
  }

  switch (stage_) {
    case Stage::Idle:
      level_ = 0.0;
      break;
    case Stage::Attack:
      level_ += attack_slope_;
      if (level_ >= 1.0) {
        level_ = 1.0;
        stage_ = Stage::Decay;
        const double decay_sec = decay_sec_.load(std::memory_order_relaxed);
        cached_sustain_ = sustain_level_.load(std::memory_order_relaxed);
        decay_slope_ = (1.0 - cached_sustain_) / (decay_sec * sample_rate_);
      }
      break;
    case Stage::Decay:
      level_ -= decay_slope_;
      if (level_ <= cached_sustain_) {
        level_ = cached_sustain_;
        stage_ = Stage::Sustain;
      }
      break;
    case Stage::Sustain:
      cached_sustain_ = sustain_level_.load(std::memory_order_relaxed);
      level_ = cached_sustain_;
      break;
    case Stage::Release:
      level_ -= release_slope_;
      if (level_ <= 0.0) {
        level_ = 0.0;
        stage_ = Stage::Idle;
      }
      break;
  }
  return static_cast<float>(level_);
}

}  // namespace moire
