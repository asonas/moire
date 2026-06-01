#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

#include "moire/distortion.hpp"
#include "moire/envelope.hpp"
#include "moire/filter.hpp"
#include "moire/lfo.hpp"
#include "moire/scope_capture.hpp"
#include "moire/wavetable_store.hpp"
#include "moire/wavetable_voice.hpp"
#include "moire/noise_source.hpp"
#include "moire/sub_oscillator.hpp"

namespace moire {

// LFO 値 [-1, 1] を polarity に応じて変換する。unipolar は [0, 1] へ写像。
inline float apply_lfo_polarity(float value, bool unipolar) noexcept {
  return unipolar ? (value + 1.0f) * 0.5f : value;
}

class Synth {
 public:
  static constexpr std::size_t kNumVoices = 24;
  static constexpr std::size_t kMaxUnison = 7;

  Synth();
  Synth(const Synth&) = delete;
  Synth& operator=(const Synth&) = delete;
  Synth(Synth&&) = delete;
  Synth& operator=(Synth&&) = delete;

  void setSampleRate(double sr) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  std::size_t numFrames() const noexcept;

  // ADSR (main thread)。値は全 voice の envelope に同じ値を伝搬する。
  void setAttack(double seconds) noexcept;
  void setDecay(double seconds) noexcept;
  void setSustain(double level) noexcept;
  void setRelease(double seconds) noexcept;

  // Filter (main thread)。全 voice に同じ値を伝搬する。
  void setFilterCutoff(double hz) noexcept;
  void setFilterResonance(double q) noexcept;
  void setFilterType(int type) noexcept;  // 0=LPF, 1=HPF, 2=BPF
  void setFilterDrive(double drive) noexcept;  // [0, 1]。フィルタ入力段の飽和。

  // Filter envelope (main thread)。Amp envelope と独立に Attack/Decay/Sustain/Release を持つ。
  void setFilterEnvAttack(double seconds) noexcept;
  void setFilterEnvDecay(double seconds) noexcept;
  void setFilterEnvSustain(double level) noexcept;
  void setFilterEnvRelease(double seconds) noexcept;

  // Filter envelope の cutoff へのモジュレーション深さ [-1, +1]。±4 octave。
  void setFilterEnvDepth(double depth) noexcept;

  // Distortion (master 段、main thread)。soft_clip 前に適用。
  // mode: 0=None(bypass), 1=Soft, 2=Asym, 3=Hard。drive/mix は [0, 1]。
  void setDistortionMode(int mode) noexcept;
  void setDistortionDrive(double drive) noexcept;
  void setDistortionMix(double mix) noexcept;

  enum class LfoDestination : std::uint8_t {
    None = 0,
    Pitch = 1,
    Cutoff = 2,
    Volume = 3,
    FramePosition = 4,
    Pan = 5,
    FilterDrive = 6,
    OscWarp = 7,
    OscSync = 8,
    FmAmount = 9,
    Osc3Warp = 10,
    Osc3Sync = 11
  };

  // LFO (main thread)
  void setLfoRate(double hz) noexcept;
  void setLfoWaveform(int waveform) noexcept;  // 0=Sine, 1=Triangle, 2=Square, 3=Saw, 4=Custom
  void setLfoDepth(double depth) noexcept;     // clamp [0, 1]
  void setLfoDestination(int dest) noexcept;   // 0=None, 1=Pitch, 2=Cutoff, 3=Volume, 4=FramePosition, 5=Pan, 6=FilterDrive

  // カスタムカーブのプリセットを選び、LFO 波形を Custom にする (main thread)。
  // 0=Down Ramp, 1=Up Ramp, 2=Wobble2, 3=Pulse, 4=Sine-ish。
  void setLfoCurvePreset(int preset) noexcept;

  // 任意点列でカスタムカーブを設定し、波形を Custom にする (main thread)。
  void setLfoCustomCurvePoints(const float* xs, const float* ys, std::size_t count) noexcept;
  // loopback (Envelope モード)。有効時、noteOn で LFO を位相 0 に再トリガする。
  void setLfoLoopback(bool enabled, double start, double end) noexcept;

  // LFO テンポ同期 (main thread)。sync 有効時は bpm と division から実効レートを算出する。
  // division: 0=1/1, 1=1/2, 2=1/4, 3=1/8, 4=1/16, 5=1/32, 6=1/4T, 7=1/8T, 8=1/16T, 9=1/8D, 10=1/4D。
  void setTempoBpm(double bpm) noexcept;
  void setLfoSyncEnabled(bool enabled) noexcept;
  void setLfoSyncDivision(int division) noexcept;
  double lfoRateHz() const noexcept;  // Observation (test 用)。実効レート。

  // LFO polarity (main thread)。0=bipolar (既定, [-1,1])、1=unipolar ([0,1])。
  void setLfoPolarity(int polarity) noexcept;

  // 第二 LFO (main thread)。mod マトリクスの source=5 (LFO2) として使う。
  // polarity は接続ごと (setModSlotPolarity) に従う。tempo BPM は LFO1 と共有。
  void setLfo2Rate(double hz) noexcept;
  void setLfo2Waveform(int waveform) noexcept;  // 0=Sine,1=Triangle,2=Square,3=Saw,4=Custom
  void setLfo2CurvePreset(int preset) noexcept;
  void setLfo2SyncEnabled(bool enabled) noexcept;
  void setLfo2SyncDivision(int division) noexcept;
  double lfo2RateHz() const noexcept;  // Observation (test 用)。実効レート。

  // Mod マトリクス (main thread)。1 ソースを複数宛先へ amount 付きでルーティングする。
  // index は [0, kModSlots)。source: 0=None, 1=Lfo, 2=Velocity(per-voice)。
  // destination: 0=None,1=Pitch,2=Cutoff,3=Volume,4=FramePosition,5=Pan,6=FilterDrive。amount は [-1, 1]。
  // 既存の単一 LFO dest / filter env と並存 (加算)。全スロット None で挙動不変。
  static constexpr std::size_t kModSlots = 8;
  void setModSlot(int index, int source, int destination, double amount) noexcept;

  // 接続(スロット)ごとの polarity (main thread)。
  // polarity: -1=グローバル polarity を継承 (既定), 0=bipolar, 1=unipolar。
  // 単一 LFO dest 経路はこの設定の影響を受けず、従来どおり setLfoPolarity に従う。
  void setModSlotPolarity(int index, int polarity) noexcept;

  // Multi-oscillator (main thread)。
  void setOsc1Detune(double semitones) noexcept;
  void setOsc2Detune(double semitones) noexcept;
  void setOsc1Level(double level) noexcept;
  void setOsc2Level(double level) noexcept;
  void setOsc2Enabled(bool enabled) noexcept;

  void setOsc1FramePosition(double position) noexcept;
  void setOsc2FramePosition(double position) noexcept;

  // 位相歪み (Phase Distortion)。[-1, 1]、0 = 歪みなし。
  void setOsc1Warp(double warp) noexcept;
  void setOsc2Warp(double warp) noexcept;

  // ハードシンク (kSync)。[0, 1]、0 = シンクなし。
  void setOsc1Sync(double sync) noexcept;
  void setOsc2Sync(double sync) noexcept;

  // 第三 WT オシレータ / ノイズ / サブオシ (main thread)。
  void setOsc3Enabled(bool enabled) noexcept;
  void setOsc3Detune(double semitones) noexcept;
  void setOsc3Level(double level) noexcept;
  void setOsc3Warp(double warp) noexcept;
  void setOsc3Sync(double sync) noexcept;
  void setOsc3FramePosition(double position) noexcept;
  void setNoiseLevel(double level) noexcept;
  void setSubLevel(double level) noexcept;
  void setSubWaveform(int waveform) noexcept;  // 0=Sine, 1=Square

  // オシレータ間 FM (kFM_OSC2)。osc2 → osc1 の位相変調量 [0, 1]。0 = FM なし。
  void setFmAmount(double amount) noexcept;

  // Observation (test 用)
  double osc1Detune() const noexcept;
  double osc2Detune() const noexcept;
  double osc1Level() const noexcept;
  double osc2Level() const noexcept;
  bool osc2Enabled() const noexcept;

  // Unison (main thread)。count は [1, kMaxUnison] にクランプ。cents は [0, 100] にクランプ。
  void setUnisonCount(int count) noexcept;
  void setUnisonDetuneCents(double cents) noexcept;
  void setUnisonSpread(double spread) noexcept;  // clamp [0, 1]
  int unisonCount() const noexcept;
  double unisonDetuneCents() const noexcept;
  double unisonSpread() const noexcept;

  void noteOn(int midi, int velocity) noexcept;
  void noteOff(int midi) noexcept;
  void allNotesOff() noexcept;

  std::size_t activeVoiceCount() const noexcept;

  void renderFrames(std::uint32_t frameCount, float* outL, float* outR) noexcept;

  bool copyScopeSamples(ScopeTraceId id, std::span<float> dest) const noexcept;

 private:
  struct VoiceSlot {
    WavetableVoice voice;   // Osc 1
    WavetableVoice voice2;  // Osc 2
    WavetableVoice voice3;  // Osc 3
    NoiseSource noise;
    SubOscillator sub;
    Envelope envelope;
    Envelope filter_env;
    Filter filter;
    std::atomic<bool> active{false};
    int midi_note = -1;        // main thread only。Release 中も保持。
    std::uint64_t start_tick = 0;
    std::uint32_t cluster_id = 0;  // 0 = no cluster (default / legacy mono path)
    float cluster_gain = 1.0f;     // 1/sqrt(N) を precompute。M5d 前は常に 1.0。
    float pan_position = 0.0f;
    float pan_l = 0.7071068f;
    float pan_r = 0.7071068f;
    double base_freq_hz = 0.0;
    float velocity01 = 1.0f;  // [0,1]。mod source=Velocity 用。noteOn で velocity/127 を格納。
  };

  VoiceSlot& allocateVoice() noexcept;

  // sync 有効/無効と bpm/division から実効レートを算出し lfo_ に反映する。
  void updateLfoRate() noexcept;
  void updateLfo2Rate() noexcept;

  template <typename F>
  void forEachActiveByNote(int midi, F&& fn) noexcept {
    for (auto& slot : voices_) {
      if (slot.active.load(std::memory_order_acquire) && slot.midi_note == midi) {
        fn(slot);
      }
    }
  }

  std::atomic<double> osc1_detune_semitones_{0.0};
  std::atomic<double> osc2_detune_semitones_{0.0};
  std::atomic<double> osc1_level_{1.0};
  std::atomic<double> osc2_level_{0.0};
  std::atomic<bool> osc2_enabled_{false};
  std::atomic<double> osc1_warp_{0.0};
  std::atomic<double> osc2_warp_{0.0};
  std::atomic<double> osc1_sync_{0.0};
  std::atomic<double> osc2_sync_{0.0};
  std::atomic<double> fm_amount_{0.0};
  std::atomic<bool> osc3_enabled_{false};
  std::atomic<double> osc3_detune_semitones_{0.0};
  std::atomic<double> osc3_level_{0.0};
  std::atomic<double> osc3_warp_{0.0};
  std::atomic<double> osc3_sync_{0.0};
  std::atomic<double> noise_level_{0.0};
  std::atomic<double> sub_level_{0.0};
  std::atomic<int> sub_waveform_{0};

  WavetableStore store_;
  double sample_rate_ = 48000.0;
  std::array<VoiceSlot, kNumVoices> voices_;
  std::uint64_t tick_counter_ = 0;
  std::uint32_t next_cluster_id_ = 1;
  std::atomic<int> unison_count_{1};
  std::atomic<double> unison_detune_cents_{0.0};
  std::atomic<double> unison_spread_{0.0};
  std::atomic<double> base_filter_cutoff_hz_{20000.0};
  std::atomic<double> base_filter_drive_{0.0};
  std::atomic<double> filter_env_depth_{0.0};
  LFO lfo_;
  std::atomic<double> lfo_depth_{0.0};
  std::atomic<LfoDestination> lfo_destination_{LfoDestination::None};
  std::atomic<double> tempo_bpm_{120.0};
  std::atomic<bool> lfo_sync_enabled_{false};
  std::atomic<int> lfo_sync_division_{2};  // 1/4
  std::atomic<double> lfo_free_rate_hz_{1.0};
  std::atomic<int> lfo_polarity_{0};  // 0=bipolar, 1=unipolar
  std::atomic<bool> lfo_loopback_enabled_{false};
  LFO lfo2_;
  std::atomic<bool> lfo2_sync_enabled_{false};
  std::atomic<int> lfo2_sync_division_{2};  // 1/4
  std::atomic<double> lfo2_free_rate_hz_{1.0};
  std::atomic<int> mod_source_[kModSlots]{};   // 0=None, 1=Lfo
  std::atomic<int> mod_dest_[kModSlots]{};     // 0..9 (LfoDestination と同じ並び)
  std::atomic<double> mod_amount_[kModSlots]{};
  std::atomic<int> mod_polarity_[kModSlots]{};  // -1=継承, 0=bipolar, 1=unipolar。ctor で -1 初期化。
  Distortion distortion_;
  std::atomic<int> dist_mode_{0};
  std::atomic<double> dist_drive_{0.0};
  std::atomic<double> dist_mix_{1.0};
  ScopeCapture scope_;
};

}  // namespace moire
