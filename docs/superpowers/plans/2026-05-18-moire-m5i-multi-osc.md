# M5i Multi-Oscillator Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development.

**Goal:** `VoiceSlot` ごとに 2 つの `WavetableVoice` を持たせ、Osc 1 / Osc 2 として独立に detune (±24 semitone)、frame position、level を設定できるようにする。Osc 2 は enable トグルで on/off。両 osc は同じ wavetable を共有する。

**Architecture:** `VoiceSlot` に `WavetableVoice voice2` と `double base_freq_hz` を追加。`Synth` に per-osc atomic を 5 つ追加 (`osc1_detune_semitones_`, `osc2_detune_semitones_`, `osc1_level_`, `osc2_level_`, `osc2_enabled_`)。`renderFrames` で voice1 と voice2 を independent に process、pitch_factor に LFO × osc detune を multiply。既存 `setFramePosition` は `setOsc1FramePosition` にリネームし、`setOsc2FramePosition` を新設。

**Tech Stack:** C++20 / doctest、`std::atomic`、`std::pow`、SwiftUI、Obj-C++ ブリッジ。

**Resolved decisions:**
- 2 oscillator
- 全 osc で 1 wavetable を共有
- per-osc detune: ±24 semitone (±2 octave)
- per-osc level: [0, 1]
- per-osc frame position: [0, num_frames-1]
- Osc 2 のみ enable トグル (Osc 1 は常時 on)
- 既存の `setFramePosition` は `setOsc1FramePosition` にリネーム (mono 時代の API クリーンアップ)

---

## Task 1: VoiceSlot に voice2 + per-osc atomic + setter を追加

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### 1a (Structural): voice2 を VoiceSlot に追加 + sample rate 伝搬

- [ ] **Step 1: `synth.hpp` を編集**

VoiceSlot 拡張:

```cpp
struct VoiceSlot {
  WavetableVoice voice;   // Osc 1
  WavetableVoice voice2;  // Osc 2
  Envelope envelope;
  Envelope filter_env;
  Filter filter;
  std::atomic<bool> active{false};
  int midi_note = -1;
  std::uint64_t start_tick = 0;
  std::uint32_t cluster_id = 0;
  float cluster_gain = 1.0f;
  float pan_position = 0.0f;
  float pan_l = 0.7071068f;
  float pan_r = 0.7071068f;
  double base_freq_hz = 0.0;  // cluster detune 適用後の base 周波数。osc detune は per-sample で適用
};
```

- [ ] **Step 2: `synth.cpp` の `Synth()` と `setSampleRate` に voice2 用初期化を追加**

```cpp
Synth::Synth() {
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
    slot.voice2.setSampleRate(sample_rate_);
    slot.envelope.setSampleRate(sample_rate_);
    slot.filter_env.setSampleRate(sample_rate_);
    slot.filter.setSampleRate(sample_rate_);
  }
}
```

setSampleRate も同様に voice2 を追加。

`loadWavetable` で voice2 の frame_position もリセット:

```cpp
void Synth::loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept {
  store_.loadWavetable(data, num_frames);
  for (auto& slot : voices_) {
    slot.voice.setFramePosition(0.0);
    slot.voice2.setFramePosition(0.0);
  }
}
```

- [ ] **Step 3: `noteOn` で voice1 と voice2 の両方に setFrequency**

クラスタ allocation ループ内、`slot.voice.setFrequency(hz);` の隣に:

```cpp
slot.base_freq_hz = hz;
slot.voice.setFrequency(hz);
slot.voice2.setFrequency(hz);
```

- [ ] **Step 4: Build & test**

Run: `mise run test`
Expected: 全テスト PASS。voice2 はまだ renderFrames で使われていないので挙動は変わらない。

- [ ] **Step 5: Structural commit**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp
git ai-commit
```

Hint: structural — add second WavetableVoice (Osc 2) to VoiceSlot and propagate sample rate / wavetable loads.

### 1b (Structural): Synth に per-osc atomic + setter を追加

- [ ] **Step 6: `synth.hpp` に追加**

public setter:

```cpp
// Multi-oscillator (main thread)。
void setOsc1Detune(double semitones) noexcept;   // clamp [-24, +24]
void setOsc2Detune(double semitones) noexcept;
void setOsc1Level(double level) noexcept;         // clamp [0, 1]
void setOsc2Level(double level) noexcept;
void setOsc2Enabled(bool enabled) noexcept;

// 既存 setFramePosition を osc 別にリネーム
void setOsc1FramePosition(double position) noexcept;
void setOsc2FramePosition(double position) noexcept;

// 観察用 (test 用)
double osc1Detune() const noexcept;
double osc2Detune() const noexcept;
double osc1Level() const noexcept;
double osc2Level() const noexcept;
bool osc2Enabled() const noexcept;
```

既存の `setFramePosition` 宣言を削除。

private atomic:

```cpp
std::atomic<double> osc1_detune_semitones_{0.0};
std::atomic<double> osc2_detune_semitones_{0.0};
std::atomic<double> osc1_level_{1.0};
std::atomic<double> osc2_level_{0.0};
std::atomic<bool> osc2_enabled_{false};
```

- [ ] **Step 7: `synth.cpp` に setter 実装**

```cpp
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

double Synth::osc1Detune() const noexcept { return osc1_detune_semitones_.load(std::memory_order_relaxed); }
double Synth::osc2Detune() const noexcept { return osc2_detune_semitones_.load(std::memory_order_relaxed); }
double Synth::osc1Level() const noexcept { return osc1_level_.load(std::memory_order_relaxed); }
double Synth::osc2Level() const noexcept { return osc2_level_.load(std::memory_order_relaxed); }
bool Synth::osc2Enabled() const noexcept { return osc2_enabled_.load(std::memory_order_relaxed); }
```

既存の `setFramePosition` を削除。

- [ ] **Step 8: テスト追加**

```cpp
TEST_CASE("Synth clamps multi-osc setters") {
  moire::Synth synth;
  synth.setOsc1Detune(-100.0);  CHECK(synth.osc1Detune() == doctest::Approx(-24.0));
  synth.setOsc1Detune(100.0);   CHECK(synth.osc1Detune() == doctest::Approx(24.0));
  synth.setOsc2Detune(-100.0);  CHECK(synth.osc2Detune() == doctest::Approx(-24.0));
  synth.setOsc2Detune(100.0);   CHECK(synth.osc2Detune() == doctest::Approx(24.0));
  synth.setOsc1Level(-1.0);     CHECK(synth.osc1Level() == doctest::Approx(0.0));
  synth.setOsc1Level(2.0);      CHECK(synth.osc1Level() == doctest::Approx(1.0));
  synth.setOsc2Level(-1.0);     CHECK(synth.osc2Level() == doctest::Approx(0.0));
  synth.setOsc2Level(2.0);      CHECK(synth.osc2Level() == doctest::Approx(1.0));
  synth.setOsc2Enabled(true);   CHECK(synth.osc2Enabled() == true);
  synth.setOsc2Enabled(false);  CHECK(synth.osc2Enabled() == false);
}
```

既存のテストで `setFramePosition(...)` を呼んでいる箇所があれば、`setOsc1FramePosition(...)` にリネームする (機械的な置き換え)。

- [ ] **Step 9: Build & test**

Run: `mise run test`
Expected: 全テスト PASS。

- [ ] **Step 10: Structural commit**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Hint: structural — add per-osc detune/level/enabled atomics and rename setFramePosition to setOsc1FramePosition.

---

## Task 2: renderFrames で 2 osc を mix

**Files:**
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### Step 1: テストを追加 (Red)

```cpp
TEST_CASE("Osc 2 enabled adds second oscillator at detuned pitch") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  synth.setOsc1Level(1.0);
  synth.setOsc2Level(1.0);
  synth.setOsc2Detune(12.0);    // 1 octave up
  synth.setOsc2Enabled(true);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);  // A4 = 440 Hz

  // Osc 1: 440 Hz, Osc 2: 880 Hz (1 oct up)。両方鳴る
  std::vector<float> outL(4800), outR(4800);
  synth.renderFrames(4800, outL.data(), outR.data());

  // 零交差数で実効周波数を推定。440 + 880 が同時に鳴っているはず。
  int crossings = 0;
  for (std::size_t i = 1; i < outL.size(); ++i) {
    if ((outL[i-1] < 0.0f) != (outL[i] < 0.0f)) ++crossings;
  }
  // 880 Hz × 0.1s = 88 cycle × 2 = 176 零交差程度、加えて 440 Hz が低周波で乗っている
  // 単純な確認: 440 Hz 単体 (88 crossings) よりも 50% 以上多いはず
  CHECK(crossings > 130);
}

TEST_CASE("Osc 2 disabled silences second oscillator") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  synth.setOsc1Level(1.0);
  synth.setOsc2Level(1.0);
  synth.setOsc2Detune(12.0);
  synth.setOsc2Enabled(false);  // disabled
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> outL(4800), outR(4800);
  synth.renderFrames(4800, outL.data(), outR.data());

  // Osc 2 off なので 440 Hz だけ。零交差 ~ 88
  int crossings = 0;
  for (std::size_t i = 1; i < outL.size(); ++i) {
    if ((outL[i-1] < 0.0f) != (outL[i] < 0.0f)) ++crossings;
  }
  CHECK(crossings < 110);
  CHECK(crossings > 70);
}
```

Run `mise run test` → expect FAIL (renderFrames が voice2 を処理していない)。

### Step 2: `renderFrames` を 2 osc 対応に書き換え

現状の `renderFrames` の per-voice 内 `voice.processSample(...)` 呼び出し箇所を以下に置き換え:

```cpp
void Synth::renderFrames(std::uint32_t frameCount, float* outL, float* outR) noexcept {
  const double base_cutoff = base_filter_cutoff_hz_.load(std::memory_order_relaxed);
  const double filter_env_depth_val = filter_env_depth_.load(std::memory_order_relaxed);
  const double lfo_depth = lfo_depth_.load(std::memory_order_relaxed);
  const LfoDestination lfo_dest = lfo_destination_.load(std::memory_order_relaxed);
  const double osc1_detune = osc1_detune_semitones_.load(std::memory_order_relaxed);
  const double osc2_detune = osc2_detune_semitones_.load(std::memory_order_relaxed);
  const double osc1_level = osc1_level_.load(std::memory_order_relaxed);
  const double osc2_level = osc2_level_.load(std::memory_order_relaxed);
  const bool osc2_enabled = osc2_enabled_.load(std::memory_order_relaxed);

  const double osc1_pitch_factor_base = std::pow(2.0, osc1_detune / 12.0);
  const double osc2_pitch_factor_base = std::pow(2.0, osc2_detune / 12.0);

  constexpr double kOctaveRange = 4.0;
  constexpr double kPitchSemitoneRange = 12.0;
  const double num_frames_d = static_cast<double>(store_.numFrames());

  for (std::uint32_t i = 0; i < frameCount; ++i) {
    const float lfo_value = lfo_.tick();
    const double lfo_mod = static_cast<double>(lfo_value) * lfo_depth;

    double lfo_pitch_factor = 1.0;
    double frame_pos_offset = 0.0;
    double cutoff_lfo_octaves = 0.0;
    float vol_factor = 1.0f;
    float pan_shift = 0.0f;

    switch (lfo_dest) {
      case LfoDestination::Pitch:
        lfo_pitch_factor = std::pow(2.0, lfo_mod * kPitchSemitoneRange / 12.0);
        break;
      case LfoDestination::Cutoff:
        cutoff_lfo_octaves = lfo_mod * kOctaveRange;
        break;
      case LfoDestination::Volume:
        vol_factor = static_cast<float>(1.0 + lfo_mod * 0.5);
        break;
      case LfoDestination::FramePosition:
        frame_pos_offset = lfo_mod * num_frames_d;
        break;
      case LfoDestination::Pan:
        pan_shift = static_cast<float>(lfo_mod);
        break;
      case LfoDestination::None:
        break;
    }

    const double osc1_pitch_factor = lfo_pitch_factor * osc1_pitch_factor_base;
    const double osc2_pitch_factor = lfo_pitch_factor * osc2_pitch_factor_base;

    float sum_l = 0.0f;
    float sum_r = 0.0f;
    for (auto& slot : voices_) {
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float env_level = slot.envelope.tick();
      const float filter_env_level = slot.filter_env.tick();

      const float sample1 = slot.voice.processSample(store_, osc1_pitch_factor, frame_pos_offset);
      float mixed = sample1 * static_cast<float>(osc1_level);
      if (osc2_enabled) {
        const float sample2 = slot.voice2.processSample(store_, osc2_pitch_factor, frame_pos_offset);
        mixed += sample2 * static_cast<float>(osc2_level);
      }
      const float raw = mixed * env_level * slot.cluster_gain * vol_factor;

      const double total_cutoff_octaves =
          filter_env_depth_val * static_cast<double>(filter_env_level) * kOctaveRange
          + cutoff_lfo_octaves;
      const double modulated_cutoff = base_cutoff * std::pow(2.0, total_cutoff_octaves);
      const float filtered = slot.filter.process(raw, modulated_cutoff);

      float effective_pan_l = slot.pan_l;
      float effective_pan_r = slot.pan_r;
      if (lfo_dest == LfoDestination::Pan) {
        const float effective_pan_position = std::clamp(slot.pan_position + pan_shift, -1.0f, 1.0f);
        compute_pan_gains(effective_pan_position, effective_pan_l, effective_pan_r);
      }

      sum_l += filtered * effective_pan_l;
      sum_r += filtered * effective_pan_r;

      if (slot.envelope.isIdle()) {
        slot.active.store(false, std::memory_order_release);
      }
    }
    outL[i] = soft_clip(sum_l);
    outR[i] = soft_clip(sum_r);
  }
}
```

### Step 3: テスト再実行

Run: `mise run test`
Expected: 全テスト PASS。

注意: 既存テストは default osc2_level=0 / osc2_enabled=false なので、デフォルト挙動は単音オシレーターのままで変わらない。

### Step 4: Behavioral commit

```bash
git add dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Hint: behavioral — mix Osc 1 and Osc 2 with per-osc detune and level in renderFrames.

---

## Task 3: iOS bridge + Osc UI

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/Moire/AudioEngine.swift`
- Modify: `ios/Moire/ContentView.swift`

### 3a: Bridge + AudioEngine

- [ ] **Step 1: `MoireDSPKernel.h` を編集**

既存:
```objective-c
- (void)setFramePosition:(double)position;
```

これを削除し、以下を追加:

```objective-c
- (void)setOsc1FramePosition:(double)position NS_SWIFT_NAME(setOsc1FramePosition(_:));
- (void)setOsc2FramePosition:(double)position NS_SWIFT_NAME(setOsc2FramePosition(_:));

// Multi-oscillator
- (void)setOsc1Detune:(double)semitones NS_SWIFT_NAME(setOsc1Detune(_:));
- (void)setOsc2Detune:(double)semitones NS_SWIFT_NAME(setOsc2Detune(_:));
- (void)setOsc1Level:(double)level NS_SWIFT_NAME(setOsc1Level(_:));
- (void)setOsc2Level:(double)level NS_SWIFT_NAME(setOsc2Level(_:));
- (void)setOsc2Enabled:(BOOL)enabled NS_SWIFT_NAME(setOsc2Enabled(_:));
```

ファイル先頭の doc コメントで `setFramePosition` の言及を `setOsc1FramePosition / setOsc2FramePosition` に更新。

- [ ] **Step 2: `MoireDSPKernel.mm` で実装**

既存の `setFramePosition` を削除し、以下を追加:

```objective-c
- (void)setOsc1FramePosition:(double)position { _synth->setOsc1FramePosition(position); }
- (void)setOsc2FramePosition:(double)position { _synth->setOsc2FramePosition(position); }
- (void)setOsc1Detune:(double)semitones { _synth->setOsc1Detune(semitones); }
- (void)setOsc2Detune:(double)semitones { _synth->setOsc2Detune(semitones); }
- (void)setOsc1Level:(double)level { _synth->setOsc1Level(level); }
- (void)setOsc2Level:(double)level { _synth->setOsc2Level(level); }
- (void)setOsc2Enabled:(BOOL)enabled { _synth->setOsc2Enabled(enabled); }
```

- [ ] **Step 3: `AudioEngine.swift` を編集**

既存の `setFramePosition(_:)` を以下に変更:

```swift
func setOsc1FramePosition(_ position: Double) { kernel.setOsc1FramePosition(position) }
func setOsc2FramePosition(_ position: Double) { kernel.setOsc2FramePosition(position) }

func setOsc1Detune(_ semitones: Double) { kernel.setOsc1Detune(semitones) }
func setOsc2Detune(_ semitones: Double) { kernel.setOsc2Detune(semitones) }
func setOsc1Level(_ level: Double) { kernel.setOsc1Level(level) }
func setOsc2Level(_ level: Double) { kernel.setOsc2Level(level) }
func setOsc2Enabled(_ enabled: Bool) { kernel.setOsc2Enabled(enabled) }
```

init で defaults:

```swift
self.kernel.setOsc1Detune(0.0)
self.kernel.setOsc2Detune(0.0)
self.kernel.setOsc1Level(1.0)
self.kernel.setOsc2Level(0.0)
self.kernel.setOsc2Enabled(false)
self.kernel.setOsc1FramePosition(0.0)
self.kernel.setOsc2FramePosition(0.0)
```

- [ ] **Step 4: iOS ビルド確認**

Run: `mise run ios-build`
Expected: ビルド成功、warning なし。

- [ ] **Step 5: Bridge commit**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm ios/Moire/AudioEngine.swift
git ai-commit
```

Hint: behavioral — replace setFramePosition with per-osc framers and expose multi-osc setters.

### 3b: ContentView の Frame Position UI を Osc セクションに変更

- [ ] **Step 6: `@State` を更新**

既存:
```swift
@State private var framePosition: Double = 0.0
@State private var frameMax: Double = 0.0
```

以下に変更:
```swift
@State private var osc1FramePosition: Double = 0.0
@State private var osc2FramePosition: Double = 0.0
@State private var frameMax: Double = 0.0
@State private var osc1Detune: Double = 0.0
@State private var osc2Detune: Double = 0.0
@State private var osc1Level: Double = 1.0
@State private var osc2Level: Double = 0.0
@State private var osc2Enabled: Bool = false
```

- [ ] **Step 7: 既存の Frame Position スライダーを「Osc Mix」GroupBox に置き換え**

現状 ContentView で frame position スライダーが単独で見えている箇所 (`ContentView.swift:76` 付近の `engine.setFramePosition(new)` を含むブロック) を以下に置き換え。レイアウトは LazyVGrid 内の Osc Mix GroupBox として追加する。

新しい Osc Mix GroupBox は以下のスタイル (既存 Filter / Filter Env GroupBox に揃える):

```swift
GroupBox(label: Text("Oscillators")) {
    VStack(alignment: .leading, spacing: 8) {
        // Osc 1
        VStack(alignment: .leading, spacing: 4) {
            Text("Osc 1")
                .font(.caption.bold())
            HStack {
                Text("Detune")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $osc1Detune, in: -24.0...24.0)
                Text(String(format: "%+.1f st", osc1Detune))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: osc1Detune) { _, v in engine.setOsc1Detune(v) }
            HStack {
                Text("Level")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $osc1Level, in: 0.0...1.0)
                Text(String(format: "%.2f", osc1Level))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: osc1Level) { _, v in engine.setOsc1Level(v) }
            HStack {
                Text("Frame")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $osc1FramePosition, in: 0.0...frameMax)
                Text(String(format: "%.2f", osc1FramePosition))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: osc1FramePosition) { _, v in engine.setOsc1FramePosition(v) }
        }

        Divider()

        // Osc 2
        VStack(alignment: .leading, spacing: 4) {
            Toggle("Osc 2", isOn: $osc2Enabled)
                .font(.caption.bold())
                .onChange(of: osc2Enabled) { _, v in engine.setOsc2Enabled(v) }
            HStack {
                Text("Detune")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $osc2Detune, in: -24.0...24.0)
                    .disabled(!osc2Enabled)
                Text(String(format: "%+.1f st", osc2Detune))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: osc2Detune) { _, v in engine.setOsc2Detune(v) }
            HStack {
                Text("Level")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $osc2Level, in: 0.0...1.0)
                    .disabled(!osc2Enabled)
                Text(String(format: "%.2f", osc2Level))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: osc2Level) { _, v in engine.setOsc2Level(v) }
            HStack {
                Text("Frame")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $osc2FramePosition, in: 0.0...frameMax)
                    .disabled(!osc2Enabled)
                Text(String(format: "%.2f", osc2FramePosition))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: osc2FramePosition) { _, v in engine.setOsc2FramePosition(v) }
        }
    }
}
```

- [ ] **Step 8: 既存の `engine.setFramePosition(0.0)` 呼び出しを `engine.setOsc1FramePosition(0.0)` と `engine.setOsc2FramePosition(0.0)` の両方に置き換え (wavetable 読み込み完了時のリセット箇所、2 箇所)**

- [ ] **Step 9: 単独の frame position スライダー (LazyVGrid の外にある場合) を削除し、Osc Mix GroupBox を LazyVGrid に追加**

LazyVGrid は現状 5 個の GroupBox (ADSR / Filter / Unison / Filter Env / LFO)。Osc Mix を 6 個目として追加 → 3 行 × 2 列で綺麗に収まる。

新しいレイアウト:
- Row 1: ADSR / Filter
- Row 2: Unison / Filter Env
- Row 3: LFO / Oscillators

- [ ] **Step 10: iOS build**

Run: `mise run ios-build`
Expected: 成功、warning なし。

- [ ] **Step 11: UI commit**

```bash
git add ios/Moire/ContentView.swift
git ai-commit
```

Hint: behavioral — replace single frame position slider with Oscillators GroupBox covering Osc 1 and Osc 2.

---

## Task 4: 実機検証 + docs

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: 実機検証**

確認項目:
- Osc 2 disabled で従来通り Osc 1 単独 (M5h と同じ挙動)
- Osc 2 enable、Detune +12 (1 oct up)、Level 0.5 で音が厚くなる
- Osc 1 Detune -12 / Osc 2 Detune +12 で 2 オクターブ離れた厚み
- Osc 1 Detune 0 / Osc 2 Detune +7 (5th up) でハーモニー
- Osc 1 と Osc 2 の Frame Position を独立に動かして wavetable のキャラクター変化を確認
- Osc 1 Level=0 / Osc 2 Level=1 で Osc 2 単独
- 連打プチプチが出ないこと
- Unison + Filter + LFO + Osc 2 enable の同時使用で破綻しない

- [ ] **Step 2: README.md Status に M5i を追記**

- [ ] **Step 3: CHANGE.md に entry を追加**

```markdown
## M5i: 複数オシレーター (2 osc + per-osc detune / frame / level)

- 2026-05-18 merged from `feature/m5i-multi-osc`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5i-multi-osc.md](docs/superpowers/plans/2026-05-18-moire-m5i-multi-osc.md)

変更点:

- `VoiceSlot` に `WavetableVoice voice2` を追加し、各 voice が Osc 1 / Osc 2 の 2 つを保持する構造に変更
- `Synth` に per-osc atomic を 5 つ追加 (`osc1_detune_semitones_`, `osc2_detune_semitones_`, `osc1_level_`, `osc2_level_`, `osc2_enabled_`) + setter
- `noteOn` で voice1 / voice2 の両方に同じ base 周波数を `setFrequency`。osc 別 detune は `renderFrames` で per-sample pitch_factor として適用
- `renderFrames` で Osc 1 と Osc 2 を独立に `processSample` し、`mixed = voice1 * osc1_level + (osc2_enabled ? voice2 * osc2_level : 0)` で合成。LFO frame_pos 変調は両 osc に同じ offset を適用
- `setFramePosition` を `setOsc1FramePosition` / `setOsc2FramePosition` に分割
- iOS: `MoireDSPKernel` / AudioEngine に per-osc setter、ContentView に Oscillators GroupBox (Osc 1 + Osc 2 + osc2 enable toggle、各 osc に Detune / Level / Frame Position) を追加。既存の独立 Frame Position スライダーは削除
- LazyVGrid を 3 行 2 列 (ADSR / Filter、Unison / Filter Env、LFO / Oscillators) に拡張
- DSP テスト 89 → 92 件 (+3: clamp 統合 / osc2 enabled で 2 周波数同時 / osc2 disabled で単音)
- iOS ビルド成功、warning なし
- Wavetable は 2 osc で共有。Per-osc 異なる wavetable は次マイルストーン以降
```

- [ ] **Step 4: Docs commit**

```bash
git add README.md CHANGE.md
git ai-commit
```

Hint: docs — record M5i multi-oscillator milestone in README and CHANGE.

---

## Self-Review

**1. Spec coverage:**
- 2 osc per voice → Task 1a
- 共有 wavetable → 既存の WavetableStore は voice 共有なので変更不要
- per-osc detune / level / frame → Task 1b + Task 2
- Osc 2 enable → Task 1b + Task 2

**2. Type consistency:**
- detune は double (semitones)、level は double [0, 1]、enabled は bool
- voice2 は WavetableVoice (voice と同じ型)

**3. Order of Tidy First:**
- 1a structural (voice2 追加、まだ使われない)
- 1b structural (atomic + setter 追加、まだ使われない)
- 2 behavioral (renderFrames で 2 osc mix)
- 3a behavioral (bridge / AudioEngine — API リネーム + 新規 setter)
- 3b behavioral (UI 全面入れ替え)
- 4 docs

**4. Known risks:**
- `pow(2.0, osc_detune/12.0)` を render frame ごとに 2 回計算 (osc1, osc2)。voice ループ外なので 2 / frameCount で十分軽い
- `setFramePosition` API 削除で iOS 側の Bridge が破壊的変更。Task 3 で同期して書き換える必要がある
- ContentView の独立 Frame Position スライダーが削除される。UX 変化を実機で確認
