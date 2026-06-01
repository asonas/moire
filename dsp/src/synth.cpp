#include "moire/synth.hpp"

#include <algorithm>
#include <cmath>
#include "moire/soft_clip.hpp"

namespace moire {

namespace {

double midi_to_hz(int midi) noexcept {
  return 440.0 * std::pow(2.0, (static_cast<double>(midi) - 69.0) / 12.0);
}

inline void compute_pan_gains(float pan_position, float& out_l, float& out_r) noexcept {
  constexpr float kPiOver4 = 0.7853981633974483f;
  const float theta = (pan_position + 1.0f) * kPiOver4;
  out_l = std::cos(theta);
  out_r = std::sin(theta);
}

// 変調量 mod を宛先 dest (0=None,1=Pitch,2=Cutoff,3=Volume,4=FramePosition,5=Pan) の
// アキュムレータへ加算する。単一 LFO dest と mod スロットの双方から呼ぶ。
inline void apply_mod_destination(int dest, double mod, double num_frames_d, double pitch_range,
                                  double oct_range, double& pitch_semitones_mod,
                                  double& cutoff_octaves_mod, double& vol_mod,
                                  double& frame_pos_offset, float& pan_shift,
                                  double& drive_mod, double& warp_mod,
                                  double& sync_mod, double& fm_mod,
                                  double& osc3_warp_mod, double& osc3_sync_mod) noexcept {
  switch (dest) {
    case 1: pitch_semitones_mod += mod * pitch_range; break;
    case 2: cutoff_octaves_mod += mod * oct_range; break;
    case 3: vol_mod += mod; break;
    case 4: frame_pos_offset += mod * num_frames_d; break;
    case 5: pan_shift += static_cast<float>(mod); break;
    case 6: drive_mod += mod; break;
    case 7: warp_mod += mod; break;
    case 8: sync_mod += mod; break;
    case 9: fm_mod += mod; break;
    case 10: osc3_warp_mod += mod; break;
    case 11: osc3_sync_mod += mod; break;
    default: break;
  }
}

LFO::Waveform waveform_from_int(int waveform) noexcept {
  switch (waveform) {
    case 1: return LFO::Waveform::Triangle;
    case 2: return LFO::Waveform::Square;
    case 3: return LFO::Waveform::Saw;
    case 4: return LFO::Waveform::Custom;
    default: return LFO::Waveform::Sine;
  }
}

// 組み込みカーブプリセットを LFO に設定し、波形を Custom にする。y は [0,1]。
void apply_curve_preset(LFO& lfo, int preset) noexcept {
  switch (preset) {
    case 1: {  // Up Ramp
      const float xs[] = {0.0f, 1.0f};
      const float ys[] = {0.0f, 1.0f};
      lfo.setCustomCurve(xs, ys, 2);
      break;
    }
    case 2: {  // Wobble2 (2 dips)
      const float xs[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
      const float ys[] = {1.0f, 0.0f, 1.0f, 0.0f, 1.0f};
      lfo.setCustomCurve(xs, ys, 5);
      break;
    }
    case 3: {  // Pulse (top half then drop)
      const float xs[] = {0.0f, 0.5f, 0.5f, 1.0f};
      const float ys[] = {1.0f, 1.0f, 0.0f, 0.0f};
      lfo.setCustomCurve(xs, ys, 4);
      break;
    }
    case 4: {  // Sine-ish
      const float xs[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
      const float ys[] = {0.5f, 1.0f, 0.5f, 0.0f, 0.5f};
      lfo.setCustomCurve(xs, ys, 5);
      break;
    }
    default: {  // 0: Down Ramp
      const float xs[] = {0.0f, 1.0f};
      const float ys[] = {1.0f, 0.0f};
      lfo.setCustomCurve(xs, ys, 2);
      break;
    }
  }
  lfo.setWaveform(LFO::Waveform::Custom);
}

// sync 有効時は bpm と division から、無効時は free_hz から実効レート(Hz)を算出する。
double synced_lfo_hz(double free_hz, bool sync_enabled, int division, double bpm) noexcept {
  if (!sync_enabled) return free_hz;
  // division → 1 サイクルあたりの拍数 (whole note = 4 拍基準。triplet ×2/3、dotted ×1.5)。
  constexpr double kBeatsPerCycle[] = {
      4.0,               // 0: 1/1
      2.0,               // 1: 1/2
      1.0,               // 2: 1/4
      0.5,               // 3: 1/8
      0.25,              // 4: 1/16
      0.125,             // 5: 1/32
      1.0 * 2.0 / 3.0,   // 6: 1/4T
      0.5 * 2.0 / 3.0,   // 7: 1/8T
      0.25 * 2.0 / 3.0,  // 8: 1/16T
      0.5 * 1.5,         // 9: 1/8D
      1.0 * 1.5,         // 10: 1/4D
  };
  constexpr int kNumDivisions = static_cast<int>(sizeof(kBeatsPerCycle) / sizeof(kBeatsPerCycle[0]));
  const int div = std::clamp(division, 0, kNumDivisions - 1);
  return bpm / (60.0 * kBeatsPerCycle[div]);
}

}  // namespace

Synth::Synth() {
  for (auto& p : mod_polarity_) p.store(-1, std::memory_order_relaxed);  // 既定: グローバル継承
  lfo_.setSampleRate(sample_rate_);
  lfo2_.setSampleRate(sample_rate_);
  std::uint32_t noise_seed = 1u;
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
    slot.voice2.setSampleRate(sample_rate_);
    slot.voice3.setSampleRate(sample_rate_);
    slot.sub.setSampleRate(sample_rate_);
    slot.noise.seed(noise_seed * 2654435761u + 1u);  // voice ごとに無相関
    ++noise_seed;
    slot.envelope.setSampleRate(sample_rate_);
    slot.filter_env.setSampleRate(sample_rate_);
    slot.filter.setSampleRate(sample_rate_);
  }
}

void Synth::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
  lfo_.setSampleRate(sample_rate_);
  lfo2_.setSampleRate(sample_rate_);
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
    slot.voice2.setSampleRate(sample_rate_);
    slot.voice3.setSampleRate(sample_rate_);
    slot.sub.setSampleRate(sample_rate_);
    slot.envelope.setSampleRate(sample_rate_);
    slot.filter_env.setSampleRate(sample_rate_);
    slot.filter.setSampleRate(sample_rate_);
  }
}

void Synth::loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept {
  store_.loadWavetable(data, num_frames);
  for (auto& slot : voices_) {
    slot.voice.setFramePosition(0.0);
    slot.voice2.setFramePosition(0.0);
    slot.voice3.setFramePosition(0.0);
  }
}

std::size_t Synth::numFrames() const noexcept {
  return store_.numFrames();
}

void Synth::setOsc1Detune(double semitones) noexcept {
  osc1_detune_semitones_.store(std::clamp(semitones, -24.0, 24.0), std::memory_order_relaxed);
}

void Synth::setOsc2Detune(double semitones) noexcept {
  osc2_detune_semitones_.store(std::clamp(semitones, -24.0, 24.0), std::memory_order_relaxed);
}

void Synth::setOsc1Level(double level) noexcept {
  osc1_level_.store(std::clamp(level, 0.0, 1.0), std::memory_order_relaxed);
}

void Synth::setOsc2Level(double level) noexcept {
  osc2_level_.store(std::clamp(level, 0.0, 1.0), std::memory_order_relaxed);
}

void Synth::setOsc2Enabled(bool enabled) noexcept {
  osc2_enabled_.store(enabled, std::memory_order_relaxed);
}

void Synth::setOsc1FramePosition(double position) noexcept {
  for (auto& slot : voices_) slot.voice.setFramePosition(position);
}

void Synth::setOsc2FramePosition(double position) noexcept {
  for (auto& slot : voices_) slot.voice2.setFramePosition(position);
}

void Synth::setOsc1Warp(double warp) noexcept {
  const double clamped = std::clamp(warp, -1.0, 1.0);
  osc1_warp_.store(clamped, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.voice.setPhaseWarp(warp);
}

void Synth::setOsc2Warp(double warp) noexcept {
  const double clamped = std::clamp(warp, -1.0, 1.0);
  osc2_warp_.store(clamped, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.voice2.setPhaseWarp(warp);
}

void Synth::setOsc1Sync(double sync) noexcept {
  const double clamped = std::clamp(sync, 0.0, 1.0);
  osc1_sync_.store(clamped, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.voice.setSyncAmount(sync);
}

void Synth::setOsc2Sync(double sync) noexcept {
  const double clamped = std::clamp(sync, 0.0, 1.0);
  osc2_sync_.store(clamped, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.voice2.setSyncAmount(sync);
}

void Synth::setOsc3Enabled(bool enabled) noexcept {
  osc3_enabled_.store(enabled, std::memory_order_relaxed);
}

void Synth::setOsc3Detune(double semitones) noexcept {
  osc3_detune_semitones_.store(std::clamp(semitones, -24.0, 24.0), std::memory_order_relaxed);
}

void Synth::setOsc3Level(double level) noexcept {
  osc3_level_.store(std::clamp(level, 0.0, 1.0), std::memory_order_relaxed);
}

void Synth::setOsc3Warp(double warp) noexcept {
  const double clamped = std::clamp(warp, -1.0, 1.0);
  osc3_warp_.store(clamped, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.voice3.setPhaseWarp(warp);
}

void Synth::setOsc3Sync(double sync) noexcept {
  const double clamped = std::clamp(sync, 0.0, 1.0);
  osc3_sync_.store(clamped, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.voice3.setSyncAmount(sync);
}

void Synth::setOsc3FramePosition(double position) noexcept {
  for (auto& slot : voices_) slot.voice3.setFramePosition(position);
}

void Synth::setNoiseLevel(double level) noexcept {
  noise_level_.store(std::clamp(level, 0.0, 1.0), std::memory_order_relaxed);
}

void Synth::setSubLevel(double level) noexcept {
  sub_level_.store(std::clamp(level, 0.0, 1.0), std::memory_order_relaxed);
}

void Synth::setSubWaveform(int waveform) noexcept {
  sub_waveform_.store(waveform, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.sub.setWaveform(waveform);
}

void Synth::setFmAmount(double amount) noexcept {
  fm_amount_.store(std::clamp(amount, 0.0, 1.0), std::memory_order_relaxed);
}

double Synth::osc1Detune() const noexcept { return osc1_detune_semitones_.load(std::memory_order_relaxed); }
double Synth::osc2Detune() const noexcept { return osc2_detune_semitones_.load(std::memory_order_relaxed); }
double Synth::osc1Level() const noexcept { return osc1_level_.load(std::memory_order_relaxed); }
double Synth::osc2Level() const noexcept { return osc2_level_.load(std::memory_order_relaxed); }
bool Synth::osc2Enabled() const noexcept { return osc2_enabled_.load(std::memory_order_relaxed); }

void Synth::setFilterCutoff(double hz) noexcept {
  const double clamped = std::clamp(hz, 20.0, 20000.0);
  base_filter_cutoff_hz_.store(clamped, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.filter.setCutoffHz(hz);
}

void Synth::setFilterResonance(double q) noexcept {
  for (auto& slot : voices_) slot.filter.setResonance(q);
}

void Synth::setFilterType(int type) noexcept {
  Filter::Type t = Filter::Type::LPF;
  if (type == 1) t = Filter::Type::HPF;
  else if (type == 2) t = Filter::Type::BPF;
  for (auto& slot : voices_) slot.filter.setType(t);
}

void Synth::setFilterDrive(double drive) noexcept {
  const double clamped = std::clamp(drive, 0.0, 1.0);
  base_filter_drive_.store(clamped, std::memory_order_relaxed);
  for (auto& slot : voices_) slot.filter.setDrive(drive);
}

void Synth::setFilterEnvAttack(double seconds) noexcept {
  for (auto& slot : voices_) slot.filter_env.setAttackSeconds(seconds);
}

void Synth::setFilterEnvDecay(double seconds) noexcept {
  for (auto& slot : voices_) slot.filter_env.setDecaySeconds(seconds);
}

void Synth::setFilterEnvSustain(double level) noexcept {
  for (auto& slot : voices_) slot.filter_env.setSustainLevel(level);
}

void Synth::setFilterEnvRelease(double seconds) noexcept {
  for (auto& slot : voices_) slot.filter_env.setReleaseSeconds(seconds);
}

void Synth::setFilterEnvDepth(double depth) noexcept {
  filter_env_depth_.store(std::clamp(depth, -1.0, 1.0), std::memory_order_relaxed);
}

void Synth::setLfoRate(double hz) noexcept {
  lfo_free_rate_hz_.store(hz, std::memory_order_relaxed);
  updateLfoRate();
}

void Synth::setTempoBpm(double bpm) noexcept {
  tempo_bpm_.store(std::clamp(bpm, 20.0, 300.0), std::memory_order_relaxed);
  updateLfoRate();
  updateLfo2Rate();
}

void Synth::setLfoSyncEnabled(bool enabled) noexcept {
  lfo_sync_enabled_.store(enabled, std::memory_order_relaxed);
  updateLfoRate();
}

void Synth::setLfoSyncDivision(int division) noexcept {
  lfo_sync_division_.store(division, std::memory_order_relaxed);
  updateLfoRate();
}

double Synth::lfoRateHz() const noexcept {
  return lfo_.rateHz();
}

void Synth::setLfoPolarity(int polarity) noexcept {
  lfo_polarity_.store(polarity, std::memory_order_relaxed);
}

void Synth::setModSlot(int index, int source, int destination, double amount) noexcept {
  if (index < 0 || index >= static_cast<int>(kModSlots)) return;
  mod_source_[index].store(source, std::memory_order_relaxed);
  mod_dest_[index].store(destination, std::memory_order_relaxed);
  mod_amount_[index].store(std::clamp(amount, -1.0, 1.0), std::memory_order_relaxed);
}

void Synth::setModSlotPolarity(int index, int polarity) noexcept {
  if (index < 0 || index >= static_cast<int>(kModSlots)) return;
  mod_polarity_[index].store(std::clamp(polarity, -1, 1), std::memory_order_relaxed);
}

void Synth::updateLfoRate() noexcept {
  lfo_.setRateHz(synced_lfo_hz(lfo_free_rate_hz_.load(std::memory_order_relaxed),
                               lfo_sync_enabled_.load(std::memory_order_relaxed),
                               lfo_sync_division_.load(std::memory_order_relaxed),
                               tempo_bpm_.load(std::memory_order_relaxed)));
}

void Synth::updateLfo2Rate() noexcept {
  lfo2_.setRateHz(synced_lfo_hz(lfo2_free_rate_hz_.load(std::memory_order_relaxed),
                                lfo2_sync_enabled_.load(std::memory_order_relaxed),
                                lfo2_sync_division_.load(std::memory_order_relaxed),
                                tempo_bpm_.load(std::memory_order_relaxed)));
}

void Synth::setLfo2Rate(double hz) noexcept {
  lfo2_free_rate_hz_.store(hz, std::memory_order_relaxed);
  updateLfo2Rate();
}

void Synth::setLfo2SyncEnabled(bool enabled) noexcept {
  lfo2_sync_enabled_.store(enabled, std::memory_order_relaxed);
  updateLfo2Rate();
}

void Synth::setLfo2SyncDivision(int division) noexcept {
  lfo2_sync_division_.store(division, std::memory_order_relaxed);
  updateLfo2Rate();
}

double Synth::lfo2RateHz() const noexcept {
  return lfo2_.rateHz();
}

void Synth::setLfo2Waveform(int waveform) noexcept {
  lfo2_.setWaveform(waveform_from_int(waveform));
}

void Synth::setLfo2CurvePreset(int preset) noexcept {
  apply_curve_preset(lfo2_, preset);
}

void Synth::setLfoWaveform(int waveform) noexcept {
  lfo_.setWaveform(waveform_from_int(waveform));
}

void Synth::setLfoCurvePreset(int preset) noexcept {
  apply_curve_preset(lfo_, preset);
}

void Synth::setLfoCustomCurvePoints(const float* xs, const float* ys, std::size_t count) noexcept {
  lfo_.setWaveform(LFO::Waveform::Custom);
  lfo_.setCustomCurve(xs, ys, count);
}

void Synth::setLfoLoopback(bool enabled, double start, double end) noexcept {
  lfo_loopback_enabled_.store(enabled, std::memory_order_relaxed);
  lfo_.setLoopback(enabled, start, end);
}

void Synth::setLfoDepth(double depth) noexcept {
  lfo_depth_.store(std::clamp(depth, 0.0, 1.0), std::memory_order_relaxed);
}

void Synth::setLfoDestination(int dest) noexcept {
  LfoDestination d = LfoDestination::None;
  if (dest == 1) d = LfoDestination::Pitch;
  else if (dest == 2) d = LfoDestination::Cutoff;
  else if (dest == 3) d = LfoDestination::Volume;
  else if (dest == 4) d = LfoDestination::FramePosition;
  else if (dest == 5) d = LfoDestination::Pan;
  lfo_destination_.store(d, std::memory_order_relaxed);
}

void Synth::setDistortionMode(int mode) noexcept {
  dist_mode_.store(mode, std::memory_order_relaxed);
}

void Synth::setDistortionDrive(double drive) noexcept {
  dist_drive_.store(std::clamp(drive, 0.0, 1.0), std::memory_order_relaxed);
}

void Synth::setDistortionMix(double mix) noexcept {
  dist_mix_.store(std::clamp(mix, 0.0, 1.0), std::memory_order_relaxed);
}

void Synth::setAttack(double seconds) noexcept {
  for (auto& slot : voices_) slot.envelope.setAttackSeconds(seconds);
}

void Synth::setDecay(double seconds) noexcept {
  for (auto& slot : voices_) slot.envelope.setDecaySeconds(seconds);
}

void Synth::setSustain(double level) noexcept {
  for (auto& slot : voices_) slot.envelope.setSustainLevel(level);
}

void Synth::setRelease(double seconds) noexcept {
  for (auto& slot : voices_) slot.envelope.setReleaseSeconds(seconds);
}

void Synth::setUnisonCount(int count) noexcept {
  const int clamped = std::clamp(count, 1, static_cast<int>(kMaxUnison));
  unison_count_.store(clamped, std::memory_order_relaxed);
}

void Synth::setUnisonDetuneCents(double cents) noexcept {
  unison_detune_cents_.store(std::clamp(cents, 0.0, 100.0), std::memory_order_relaxed);
}

int Synth::unisonCount() const noexcept {
  return unison_count_.load(std::memory_order_relaxed);
}

double Synth::unisonDetuneCents() const noexcept {
  return unison_detune_cents_.load(std::memory_order_relaxed);
}

void Synth::setUnisonSpread(double spread) noexcept {
  unison_spread_.store(std::clamp(spread, 0.0, 1.0), std::memory_order_relaxed);
}

double Synth::unisonSpread() const noexcept {
  return unison_spread_.load(std::memory_order_relaxed);
}

Synth::VoiceSlot& Synth::allocateVoice() noexcept {
  // Priority 1: 完全に idle な voice (active=false かつ midi_note=-1)
  for (auto& slot : voices_) {
    if (!slot.active.load(std::memory_order_acquire) && slot.midi_note == -1) {
      return slot;
    }
  }
  // Priority 2: active=false の voice (Release 完了済みで RT が解放したが midi_note 残)
  for (auto& slot : voices_) {
    if (!slot.active.load(std::memory_order_acquire)) {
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

void Synth::noteOn(int midi, int velocity) noexcept {
  if (midi < 0 || midi > 127) return;
  if (lfo_loopback_enabled_.load(std::memory_order_relaxed)) {
    lfo_.retrigger();
  }
  const float velocity01 = std::clamp(velocity, 0, 127) / 127.0f;

  const int n = unison_count_.load(std::memory_order_relaxed);
  const double detune_cents = unison_detune_cents_.load(std::memory_order_relaxed);
  const double spread = unison_spread_.load(std::memory_order_relaxed);

  bool retriggered = false;
  forEachActiveByNote(midi, [&](VoiceSlot& slot) {
    slot.start_tick = ++tick_counter_;
    slot.envelope.noteOn();
    slot.filter_env.noteOn();
    retriggered = true;
  });
  if (retriggered) return;

  const std::uint32_t cluster_id = next_cluster_id_++;
  const float cluster_gain = 1.0f / std::sqrt(static_cast<float>(n));
  const double base_hz = midi_to_hz(midi);

  for (int i = 0; i < n; ++i) {
    double cents_offset = 0.0;
    double pan_offset = 0.0;
    if (n > 1) {
      const double normalized = (2.0 * static_cast<double>(i) / static_cast<double>(n - 1) - 1.0);
      cents_offset = detune_cents * normalized;
      pan_offset = spread * normalized;
    }
    const double hz = base_hz * std::pow(2.0, cents_offset / 1200.0);

    VoiceSlot& slot = allocateVoice();
    slot.active.store(false, std::memory_order_release);
    slot.filter.reset();
    slot.midi_note = midi;
    slot.start_tick = ++tick_counter_;
    slot.cluster_id = cluster_id;
    slot.cluster_gain = cluster_gain;
    slot.pan_position = static_cast<float>(pan_offset);
    compute_pan_gains(slot.pan_position, slot.pan_l, slot.pan_r);
    slot.base_freq_hz = hz;
    slot.velocity01 = velocity01;
    slot.voice.setFrequency(hz);
    slot.voice2.setFrequency(hz);
    slot.voice3.setFrequency(hz);
    slot.sub.setSampleRate(sample_rate_);
    slot.sub.setWaveform(sub_waveform_.load(std::memory_order_relaxed));
    slot.sub.setFrequency(hz * 0.5);
    slot.sub.reset();
    slot.envelope.noteOn();
    slot.filter_env.noteOn();
    slot.active.store(true, std::memory_order_release);
  }
}

void Synth::noteOff(int midi) noexcept {
  // active かつ midi 一致の voice に noteOff を送る。
  // midi_note は **クリアしない**: Release 完了は RT 側が active=false で示す。
  forEachActiveByNote(midi, [](VoiceSlot& slot) {
    slot.envelope.noteOff();
    slot.filter_env.noteOff();
  });
}

void Synth::allNotesOff() noexcept {
  for (auto& slot : voices_) {
    if (slot.active.load(std::memory_order_acquire)) {
      slot.envelope.noteOff();
      slot.filter_env.noteOff();
    }
  }
}

std::size_t Synth::activeVoiceCount() const noexcept {
  std::size_t n = 0;
  for (const auto& slot : voices_) {
    if (slot.active.load(std::memory_order_acquire)) ++n;
  }
  return n;
}


void Synth::renderFrames(std::uint32_t frameCount, float* outL, float* outR) noexcept {
  const double base_cutoff = base_filter_cutoff_hz_.load(std::memory_order_relaxed);
  const double base_drive = base_filter_drive_.load(std::memory_order_relaxed);
  const double base_osc1_warp = osc1_warp_.load(std::memory_order_relaxed);
  const double base_osc2_warp = osc2_warp_.load(std::memory_order_relaxed);
  const double base_osc1_sync = osc1_sync_.load(std::memory_order_relaxed);
  const double base_osc2_sync = osc2_sync_.load(std::memory_order_relaxed);
  const double base_fm = fm_amount_.load(std::memory_order_relaxed);
  const double filter_env_depth_val = filter_env_depth_.load(std::memory_order_relaxed);
  const double lfo_depth = lfo_depth_.load(std::memory_order_relaxed);
  const LfoDestination lfo_dest = lfo_destination_.load(std::memory_order_relaxed);
  const bool lfo_unipolar = lfo_polarity_.load(std::memory_order_relaxed) == 1;
  const double osc1_detune = osc1_detune_semitones_.load(std::memory_order_relaxed);
  const double osc2_detune = osc2_detune_semitones_.load(std::memory_order_relaxed);
  const double osc1_level = osc1_level_.load(std::memory_order_relaxed);
  const double osc2_level = osc2_level_.load(std::memory_order_relaxed);
  const bool osc2_enabled = osc2_enabled_.load(std::memory_order_relaxed);

  const double osc1_pitch_factor_base = std::pow(2.0, osc1_detune / 12.0);
  const double osc2_pitch_factor_base = std::pow(2.0, osc2_detune / 12.0);
  const bool osc3_enabled = osc3_enabled_.load(std::memory_order_relaxed);
  const double osc3_level = osc3_level_.load(std::memory_order_relaxed);
  const double base_osc3_warp = osc3_warp_.load(std::memory_order_relaxed);
  const double base_osc3_sync = osc3_sync_.load(std::memory_order_relaxed);
  const double osc3_detune = osc3_detune_semitones_.load(std::memory_order_relaxed);
  const double osc3_pitch_factor_base = std::pow(2.0, osc3_detune / 12.0);
  const double noise_level = noise_level_.load(std::memory_order_relaxed);
  const double sub_level = sub_level_.load(std::memory_order_relaxed);

  switch (dist_mode_.load(std::memory_order_relaxed)) {
    case 1: distortion_.setMode(Distortion::Mode::Soft); break;
    case 2: distortion_.setMode(Distortion::Mode::Asym); break;
    case 3: distortion_.setMode(Distortion::Mode::Hard); break;
    default: distortion_.setMode(Distortion::Mode::None); break;
  }
  distortion_.setDrive(dist_drive_.load(std::memory_order_relaxed));
  distortion_.setMix(dist_mix_.load(std::memory_order_relaxed));

  constexpr double kOctaveRange = 4.0;
  constexpr double kPitchSemitoneRange = 12.0;
  const double num_frames_d = static_cast<double>(store_.numFrames());

  // mod スロット設定をブロック先頭で一度だけ load する。
  int mod_src[kModSlots];
  int mod_dst[kModSlots];
  double mod_amt[kModSlots];
  bool mod_uni[kModSlots];  // スロットごとの実効 unipolar (継承は global を解決済み)
  bool pan_active = (lfo_dest == LfoDestination::Pan);
  for (std::size_t s = 0; s < kModSlots; ++s) {
    mod_src[s] = mod_source_[s].load(std::memory_order_relaxed);
    mod_dst[s] = mod_dest_[s].load(std::memory_order_relaxed);
    mod_amt[s] = mod_amount_[s].load(std::memory_order_relaxed);
    const int pol = mod_polarity_[s].load(std::memory_order_relaxed);
    mod_uni[s] = (pol == -1) ? lfo_unipolar : (pol == 1);
    if (mod_src[s] != 0 && mod_dst[s] == 5) pan_active = true;  // どのソースでも → Pan
  }

  bool has_vel = false;
  bool has_env = false;
  for (std::size_t s = 0; s < kModSlots; ++s) {
    if (mod_src[s] == 2) has_vel = true;
    if (mod_src[s] == 3 || mod_src[s] == 4) has_env = true;
  }
  const bool has_pervoice = has_vel || has_env;

  // Velocity ソースは per-voice。velocity はノート内で一定なので、voice ごとの寄与を
  // ブロック先頭で一度だけ各宛先アキュムレータへ畳み込む。
  std::array<double, kNumVoices> vel_pitch{}, vel_cutoff{}, vel_vol{}, vel_frame{};
  std::array<float, kNumVoices> vel_pan{};
  std::array<double, kNumVoices> vel_drive{}, vel_warp{}, vel_sync{}, vel_fm{};
  std::array<double, kNumVoices> vel_osc3_warp{}, vel_osc3_sync{};
  if (has_vel) {
    for (std::size_t v = 0; v < kNumVoices; ++v) {
      auto& slot = voices_[v];
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float vel_raw = 2.0f * slot.velocity01 - 1.0f;  // [0,1] → [-1,1]
      for (std::size_t s = 0; s < kModSlots; ++s) {
        if (mod_src[s] != 2) continue;
        const double sval = static_cast<double>(apply_lfo_polarity(vel_raw, mod_uni[s])) * mod_amt[s];
        apply_mod_destination(mod_dst[s], sval, num_frames_d, kPitchSemitoneRange, kOctaveRange,
                              vel_pitch[v], vel_cutoff[v], vel_vol[v], vel_frame[v], vel_pan[v],
                              vel_drive[v], vel_warp[v], vel_sync[v], vel_fm[v],
                              vel_osc3_warp[v], vel_osc3_sync[v]);
      }
    }
  }

  // 宛先別アキュムレータから実際の変調値を導出する (LFO 経路と velocity 経路で共用)。
  struct DerivedMods {
    double osc1_pitch_factor;
    double osc2_pitch_factor;
    double osc3_pitch_factor;
    float vol_factor;
    double cutoff_lfo_octaves;
    double modulated_drive;
    double modulated_osc1_warp;
    double modulated_osc1_sync;
    double modulated_fm;
    double modulated_osc3_warp;
    double modulated_osc3_sync;
    double frame_pos_offset;
    float pan_shift;
  };
  auto derive = [&](double pitch_semi, double cutoff_oct, double vol, double frame_off, float pan_sh,
                    double drive, double warp, double sync, double fm,
                    double osc3_warp, double osc3_sync) -> DerivedMods {
    const double lfo_pitch_factor = std::pow(2.0, pitch_semi / 12.0);
    return DerivedMods{
        lfo_pitch_factor * osc1_pitch_factor_base,
        lfo_pitch_factor * osc2_pitch_factor_base,
        lfo_pitch_factor * osc3_pitch_factor_base,
        static_cast<float>(1.0 + vol * 0.5),
        cutoff_oct,
        std::clamp(base_drive + drive, 0.0, 1.0),
        std::clamp(base_osc1_warp + warp, -1.0, 1.0),
        std::clamp(base_osc1_sync + sync, 0.0, 1.0),
        std::clamp(base_fm + fm, 0.0, 1.0),
        std::clamp(base_osc3_warp + osc3_warp, -1.0, 1.0),
        std::clamp(base_osc3_sync + osc3_sync, 0.0, 1.0),
        frame_off,
        pan_sh};
  };

  for (std::uint32_t i = 0; i < frameCount; ++i) {
    const float lfo_raw = lfo_.tick();  // [-1, 1]。スロットごとに polarity を変えるため生値を保持。
    const float lfo2_raw = lfo2_.tick();  // LFO2 (source=5)。位相を保つため毎サンプル進める。
    const float lfo_value = apply_lfo_polarity(lfo_raw, lfo_unipolar);  // 単一 dest 経路 (global polarity)
    const double lfo_mod = static_cast<double>(lfo_value) * lfo_depth;

    // 宛先別アキュムレータ。既存の単一 LFO dest と mod スロットの寄与を合算する。
    double pitch_semitones_mod = 0.0;
    double cutoff_octaves_mod = 0.0;
    double vol_mod = 0.0;
    double frame_pos_offset = 0.0;
    float pan_shift = 0.0f;
    double drive_mod = 0.0;
    double warp_mod = 0.0;
    double sync_mod = 0.0;
    double fm_mod = 0.0;
    double osc3_warp_mod = 0.0;
    double osc3_sync_mod = 0.0;

    apply_mod_destination(static_cast<int>(lfo_dest), lfo_mod, num_frames_d, kPitchSemitoneRange,
                          kOctaveRange, pitch_semitones_mod, cutoff_octaves_mod, vol_mod,
                          frame_pos_offset, pan_shift, drive_mod, warp_mod, sync_mod, fm_mod,
                          osc3_warp_mod, osc3_sync_mod);

    // mod スロット: グローバルソース (LFO1=1 / LFO2=5) の寄与を各宛先へ加算する。
    // polarity はスロットごとに解決済み。per-voice ソース (Velocity/Env) は voice ループ側。
    for (std::size_t s = 0; s < kModSlots; ++s) {
      float raw;
      if (mod_src[s] == 1) raw = lfo_raw;
      else if (mod_src[s] == 5) raw = lfo2_raw;
      else continue;
      const double sv = static_cast<double>(apply_lfo_polarity(raw, mod_uni[s])) * mod_amt[s];
      apply_mod_destination(mod_dst[s], sv, num_frames_d, kPitchSemitoneRange, kOctaveRange,
                            pitch_semitones_mod, cutoff_octaves_mod, vol_mod, frame_pos_offset,
                            pan_shift, drive_mod, warp_mod, sync_mod, fm_mod,
                            osc3_warp_mod, osc3_sync_mod);
    }

    // LFO 経路のみの派生値。velocity ソースが無い voice はこれを共用する (fast path)。
    const DerivedMods shared = derive(pitch_semitones_mod, cutoff_octaves_mod, vol_mod,
                                      frame_pos_offset, pan_shift, drive_mod, warp_mod,
                                      sync_mod, fm_mod, osc3_warp_mod, osc3_sync_mod);

    float sum_l = 0.0f;
    float sum_r = 0.0f;
    float osc1_sum = 0.0f;
    float osc2_sum = 0.0f;
    for (std::size_t v = 0; v < kNumVoices; ++v) {
      auto& slot = voices_[v];
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float env_level = slot.envelope.tick();
      const float filter_env_level = slot.filter_env.tick();

      // per-voice ソース (velocity / envelope) があれば、この voice の寄与を加えて導出する。
      // velocity はブロック先頭で畳み込み済み、envelope は毎サンプルの値を使う。
      DerivedMods m;
      if (has_pervoice) {
        double a_pitch = pitch_semitones_mod + vel_pitch[v];
        double a_cutoff = cutoff_octaves_mod + vel_cutoff[v];
        double a_vol = vol_mod + vel_vol[v];
        double a_frame = frame_pos_offset + vel_frame[v];
        float a_pan = pan_shift + vel_pan[v];
        double a_drive = drive_mod + vel_drive[v];
        double a_warp = warp_mod + vel_warp[v];
        double a_sync = sync_mod + vel_sync[v];
        double a_fm = fm_mod + vel_fm[v];
        double a_osc3_warp = osc3_warp_mod + vel_osc3_warp[v];
        double a_osc3_sync = osc3_sync_mod + vel_osc3_sync[v];
        if (has_env) {
          for (std::size_t s = 0; s < kModSlots; ++s) {
            float envv;
            if (mod_src[s] == 3) envv = env_level;
            else if (mod_src[s] == 4) envv = filter_env_level;
            else continue;
            const double sval =
                static_cast<double>(apply_lfo_polarity(2.0f * envv - 1.0f, mod_uni[s])) * mod_amt[s];
            apply_mod_destination(mod_dst[s], sval, num_frames_d, kPitchSemitoneRange, kOctaveRange,
                                  a_pitch, a_cutoff, a_vol, a_frame, a_pan, a_drive, a_warp, a_sync,
                                  a_fm, a_osc3_warp, a_osc3_sync);
          }
        }
        m = derive(a_pitch, a_cutoff, a_vol, a_frame, a_pan, a_drive, a_warp, a_sync, a_fm,
                   a_osc3_warp, a_osc3_sync);
      } else {
        m = shared;
      }

      // FM (kFM_OSC2): osc2 を先に計算して osc1 の位相変調ソースにする。
      // osc2 が無効でも fm>0 なら FM モジュレータとして計算する。
      const bool need_osc2 = osc2_enabled || m.modulated_fm > 0.0;
      float sample2 = 0.0f;
      if (need_osc2) {
        sample2 = slot.voice2.processSample(store_, m.osc2_pitch_factor, m.frame_pos_offset,
                                            base_osc2_warp, base_osc2_sync);
      }
      const double fm_phase_mod = static_cast<double>(sample2) * m.modulated_fm;

      const float sample1 =
          slot.voice.processSample(store_, m.osc1_pitch_factor, m.frame_pos_offset,
                                   m.modulated_osc1_warp, m.modulated_osc1_sync, fm_phase_mod);
      osc1_sum += sample1 * static_cast<float>(osc1_level) * slot.cluster_gain;
      float mixed = sample1 * static_cast<float>(osc1_level);
      if (osc2_enabled) {
        osc2_sum += sample2 * static_cast<float>(osc2_level) * slot.cluster_gain;
        mixed += sample2 * static_cast<float>(osc2_level);
      }
      if (osc3_enabled) {
        const float sample3 = slot.voice3.processSample(store_, m.osc3_pitch_factor,
                                                         m.frame_pos_offset,
                                                         m.modulated_osc3_warp,
                                                         m.modulated_osc3_sync);
        mixed += sample3 * static_cast<float>(osc3_level);
      }
      if (noise_level > 0.0) {
        mixed += slot.noise.tick() * static_cast<float>(noise_level);
      }
      mixed += slot.sub.tick() * static_cast<float>(sub_level);
      const float raw = mixed * env_level * slot.cluster_gain * m.vol_factor;

      const double total_cutoff_octaves =
          filter_env_depth_val * static_cast<double>(filter_env_level) * kOctaveRange
          + m.cutoff_lfo_octaves;
      const double modulated_cutoff = base_cutoff * std::pow(2.0, total_cutoff_octaves);
      const float filtered = slot.filter.process(raw, modulated_cutoff, m.modulated_drive);

      float effective_pan_l = slot.pan_l;
      float effective_pan_r = slot.pan_r;
      if (pan_active) {
        const float effective_pan_position = std::clamp(slot.pan_position + m.pan_shift, -1.0f, 1.0f);
        compute_pan_gains(effective_pan_position, effective_pan_l, effective_pan_r);
      }

      sum_l += filtered * effective_pan_l;
      sum_r += filtered * effective_pan_r;

      if (slot.envelope.isIdle()) {
        slot.active.store(false, std::memory_order_release);
      }
    }
    outL[i] = soft_clip(distortion_.process(sum_l));
    outR[i] = soft_clip(distortion_.process(sum_r));
    scope_.push(ScopeTraceId::Osc1, osc1_sum);
    scope_.push(ScopeTraceId::Osc2, osc2_sum);
    scope_.push(ScopeTraceId::OutL, outL[i]);
    scope_.push(ScopeTraceId::OutR, outR[i]);
  }
  scope_.publish();
}

bool Synth::copyScopeSamples(ScopeTraceId id, std::span<float> dest) const noexcept {
  return scope_.copyTrace(id, dest);
}

}  // namespace moire
