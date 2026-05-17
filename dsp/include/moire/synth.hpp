#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

#include "moire/wavetable_store.hpp"
#include "moire/wavetable_voice.hpp"

namespace moire {

// 8 voice polyphonic synth。main thread から noteOn/noteOff/allNotesOff、
// RT thread から renderFrames を呼ぶ。voice の active 状態は atomic で公開する。
class Synth {
 public:
  static constexpr std::size_t kNumVoices = 8;

  Synth();
  Synth(const Synth&) = delete;
  Synth& operator=(const Synth&) = delete;
  Synth(Synth&&) = delete;
  Synth& operator=(Synth&&) = delete;

  void setSampleRate(double sr) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  void setFramePosition(double position) noexcept;
  std::size_t numFrames() const noexcept;

  void noteOn(int midi, int velocity) noexcept;
  void noteOff(int midi) noexcept;
  void allNotesOff() noexcept;

  std::size_t activeVoiceCount() const noexcept;

  void renderFrames(std::uint32_t frameCount, float* out) noexcept;

 private:
  struct VoiceSlot {
    WavetableVoice voice;
    std::atomic<bool> active{false};
    int midi_note = -1;
    std::uint64_t start_tick = 0;
  };

  VoiceSlot& allocateVoice() noexcept;
  VoiceSlot* findActiveByNote(int midi) noexcept;

  WavetableStore store_;
  double sample_rate_ = 48000.0;
  std::array<VoiceSlot, kNumVoices> voices_;
  std::uint64_t tick_counter_ = 0;
};

}  // namespace moire
