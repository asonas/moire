#include "moire/synth.hpp"

#include <cmath>

namespace moire {

namespace {

double midi_to_hz(int midi) noexcept {
  return 440.0 * std::pow(2.0, (static_cast<double>(midi) - 69.0) / 12.0);
}

}  // namespace

Synth::Synth() {
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
  }
}

void Synth::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
  }
}

void Synth::loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept {
  store_.loadWavetable(data, num_frames);
  for (auto& slot : voices_) {
    slot.voice.setFramePosition(0.0);
  }
}

void Synth::setFramePosition(double position) noexcept {
  for (auto& slot : voices_) {
    slot.voice.setFramePosition(position);
  }
}

std::size_t Synth::numFrames() const noexcept {
  return store_.numFrames();
}

Synth::VoiceSlot& Synth::allocateVoice() noexcept {
  // Priority 1: 完全に idle (一度も使われていない / clear 済み) な voice
  for (auto& slot : voices_) {
    if (!slot.active.load(std::memory_order_relaxed) && slot.midi_note == -1) {
      return slot;
    }
  }
  // Priority 2: release 済みだが midi_note は残っている voice
  for (auto& slot : voices_) {
    if (!slot.active.load(std::memory_order_relaxed)) {
      return slot;
    }
  }
  // Priority 3: 最古の active voice を盗む
  VoiceSlot* oldest = &voices_[0];
  for (auto& slot : voices_) {
    if (slot.start_tick < oldest->start_tick) {
      oldest = &slot;
    }
  }
  return *oldest;
}

Synth::VoiceSlot* Synth::findActiveByNote(int midi) noexcept {
  for (auto& slot : voices_) {
    if (slot.active.load(std::memory_order_relaxed) && slot.midi_note == midi) {
      return &slot;
    }
  }
  return nullptr;
}

void Synth::noteOn(int midi, int velocity) noexcept {
  (void)velocity;  // velocity は M5b では未使用 (将来 envelope/gain 用)
  if (midi < 0 || midi > 127) return;

  // 既に同じ note が鳴っている場合は retrigger (voice 再利用)
  if (auto* existing = findActiveByNote(midi)) {
    existing->start_tick = ++tick_counter_;
    existing->voice.setFrequency(midi_to_hz(midi));
    return;
  }

  VoiceSlot& slot = allocateVoice();
  // active=false の状態で voice 状態を書き換え、最後に release で公開する
  slot.active.store(false, std::memory_order_relaxed);
  slot.midi_note = midi;
  slot.start_tick = ++tick_counter_;
  slot.voice.setFrequency(midi_to_hz(midi));
  slot.active.store(true, std::memory_order_release);
}

void Synth::noteOff(int midi) noexcept {
  for (auto& slot : voices_) {
    if (slot.active.load(std::memory_order_relaxed) && slot.midi_note == midi) {
      slot.active.store(false, std::memory_order_release);
      slot.midi_note = -1;
    }
  }
}

void Synth::allNotesOff() noexcept {
  for (auto& slot : voices_) {
    slot.active.store(false, std::memory_order_release);
    slot.midi_note = -1;
  }
}

std::size_t Synth::activeVoiceCount() const noexcept {
  std::size_t n = 0;
  for (const auto& slot : voices_) {
    if (slot.active.load(std::memory_order_acquire)) ++n;
  }
  return n;
}

void Synth::renderFrames(std::uint32_t frameCount, float* out) noexcept {
  for (std::uint32_t i = 0; i < frameCount; ++i) {
    float sum = 0.0f;
    for (auto& slot : voices_) {
      if (slot.active.load(std::memory_order_acquire)) {
        sum += slot.voice.processSample(store_);
      }
    }
    out[i] = sum;
  }
}

}  // namespace moire
