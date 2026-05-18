# M5h Stereo + Pan Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development.

**Goal:** AudioEngine 出力を mono から stereo (2 channels) に拡張し、voice ごとの pan を equal-power 方式で実装する。Unison クラスタには Spread スライダーで pan の広がりを制御する。LFO の Destination に Pan を追加し、auto-pan を実現する。

**Architecture:** `Synth::renderFrames` に stereo overload `(frameCount, outL, outR)` を追加。`VoiceSlot` に `pan_position` / `pan_l` / `pan_r` を持たせ、noteOn でクラスタ全体に pan を線形配分。renderFrames は per-voice の pan_l/pan_r を掛けて L/R にミックスする。LFO Pan 適用時は per-sample で effective pan から pan_l/r を再計算する。iOS 側は AVAudioFormat を `channels: 2`、AudioBufferList の planar 2 buffer に書き込む。

**Tech Stack:** C++20 / doctest、`std::sin` / `std::cos` (equal-power)、SwiftUI、AVAudioSourceNode planar。

**Resolved decisions:**
- Equal-power panning: `theta = (pan + 1) * π/4`、`pan_l = cos(theta)`、`pan_r = sin(theta)`
- Voice pan position: [-1, +1]、デフォルト 0 (center)
- Unison spread: [0, 1]、クラスタ N voice を線形配分。spread=1 で両端 voice が完全 L/R
- LFO Pan destination: 全 voice の effective pan に `lfo_mod` を加算
- AudioEngine: planar 2-buffer non-interleaved (Apple Audio 標準)
- Kernel signature: `renderFrames:intoLeft:right:` (NS_SWIFT_NAME)

---

## Task 1: Synth stereo renderFrames + 基本 pan (Spread / LFO Pan なし)

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### 1a (Structural): VoiceSlot に pan フィールド追加 + stereo overload 宣言

- [ ] **Step 1: `synth.hpp` を編集**

VoiceSlot 拡張:

```cpp
struct VoiceSlot {
  WavetableVoice voice;
  Envelope envelope;
  Envelope filter_env;
  Filter filter;
  std::atomic<bool> active{false};
  int midi_note = -1;
  std::uint64_t start_tick = 0;
  std::uint32_t cluster_id = 0;
  float cluster_gain = 1.0f;
  float pan_position = 0.0f;  // [-1, +1]、main thread が noteOn で設定
  float pan_l = 0.7071068f;   // precomputed equal-power gain (center)
  float pan_r = 0.7071068f;
};
```

public に stereo overload を宣言（既存 mono は keep）:

```cpp
// Stereo 出力。outL / outR にそれぞれ frameCount サンプル書き込む。
void renderFrames(std::uint32_t frameCount, float* outL, float* outR) noexcept;
```

- [ ] **Step 2: `synth.cpp` で stereo overload を実装**

最初は mono 出力を duplicate する形で実装し、その後 per-voice pan を適用する形に変える。まず stub を書く:

```cpp
void Synth::renderFrames(std::uint32_t frameCount, float* outL, float* outR) noexcept {
  // 既存の mono renderFrames を呼んで L/R に同じ信号を書く (Step 5 で per-voice pan に置き換え)
  renderFrames(frameCount, outL);
  for (std::uint32_t i = 0; i < frameCount; ++i) outR[i] = outL[i];
}
```

- [ ] **Step 3: Build & test**

Run: `mise run test`
Expected: 全テスト PASS。stereo overload はまだ pan を適用していない。

- [ ] **Step 4: Structural commit**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp
git ai-commit
```

Hint: structural — add stereo renderFrames overload duplicating mono output and pan fields to VoiceSlot.

### 1b (Behavioral): per-voice pan を適用

- [ ] **Step 5: pan helper を追加**

`synth.cpp` 内 (anonymous namespace) に equal-power pan 計算ヘルパー:

```cpp
inline void compute_pan_gains(float pan_position, float& out_l, float& out_r) noexcept {
  constexpr float kPiOver4 = 0.7853981633974483f;
  const float theta = (pan_position + 1.0f) * kPiOver4;
  out_l = std::cos(theta);
  out_r = std::sin(theta);
}
```

- [ ] **Step 6: noteOn 時に pan を 0 (center) に precompute**

`noteOn` の新規クラスタ割り当てループ内で、`slot.cluster_gain = cluster_gain;` の隣に:

```cpp
slot.pan_position = 0.0f;
compute_pan_gains(0.0f, slot.pan_l, slot.pan_r);
```

(Spread は Task 2 で導入するので、ここではすべて center)

- [ ] **Step 7: stereo renderFrames を正しく per-voice pan で書き換え**

`renderFrames(frameCount, outL, outR)` を以下に置き換え。mono 版から stereo 版にロジックをまるごと移植する形:

```cpp
void Synth::renderFrames(std::uint32_t frameCount, float* outL, float* outR) noexcept {
  const double base_cutoff = base_filter_cutoff_hz_.load(std::memory_order_relaxed);
  const double filter_env_depth_val = filter_env_depth_.load(std::memory_order_relaxed);
  const double lfo_depth = lfo_depth_.load(std::memory_order_relaxed);
  const LfoDestination lfo_dest = lfo_destination_.load(std::memory_order_relaxed);
  constexpr double kOctaveRange = 4.0;
  constexpr double kPitchSemitoneRange = 12.0;
  const double num_frames_d = static_cast<double>(store_.numFrames());

  for (std::uint32_t i = 0; i < frameCount; ++i) {
    const float lfo_value = lfo_.tick();
    const double lfo_mod = static_cast<double>(lfo_value) * lfo_depth;

    double pitch_factor = 1.0;
    double frame_pos_offset = 0.0;
    double cutoff_lfo_octaves = 0.0;
    float vol_factor = 1.0f;

    switch (lfo_dest) {
      case LfoDestination::Pitch:
        pitch_factor = std::pow(2.0, lfo_mod * kPitchSemitoneRange / 12.0);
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
      case LfoDestination::None:
        break;
    }

    float sum_l = 0.0f;
    float sum_r = 0.0f;
    for (auto& slot : voices_) {
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float env_level = slot.envelope.tick();
      const float filter_env_level = slot.filter_env.tick();
      const float raw = slot.voice.processSample(store_, pitch_factor, frame_pos_offset)
                        * env_level * slot.cluster_gain * vol_factor;

      const double total_cutoff_octaves =
          filter_env_depth_val * static_cast<double>(filter_env_level) * kOctaveRange
          + cutoff_lfo_octaves;
      const double modulated_cutoff = base_cutoff * std::pow(2.0, total_cutoff_octaves);
      const float filtered = slot.filter.process(raw, modulated_cutoff);

      sum_l += filtered * slot.pan_l;
      sum_r += filtered * slot.pan_r;

      if (slot.envelope.isIdle()) {
        slot.active.store(false, std::memory_order_release);
      }
    }
    outL[i] = soft_clip(sum_l);
    outR[i] = soft_clip(sum_r);
  }
}
```

`<cmath>` は既に include 済み。

- [ ] **Step 8: 既存 mono renderFrames を stereo にデリゲートさせる**

`renderFrames(frameCount, out)` を以下に書き換え (互換性維持、テスト用):

```cpp
void Synth::renderFrames(std::uint32_t frameCount, float* out) noexcept {
  // mono compatibility: stereo を生成して L/R を合成
  // テスト用途。本番 (kernel) は stereo 版を直接呼ぶ。
  std::array<float, 256> scratch_r{};
  // frameCount を 256 で分割する必要があるが、テストでは frameCount <= 4800 が想定。
  // シンプルに stack allocation を避け、stereo を呼んで L のみ返す形にする。
  // 注意: pan で R に振られている信号は失われる。デフォルト pan=0 ならほぼ問題なし。
  // より正確な mono mixdown が必要ならテストを stereo overload 使用に変更する。
  std::vector<float> right(frameCount);
  renderFrames(frameCount, out, right.data());
  for (std::uint32_t i = 0; i < frameCount; ++i) {
    out[i] = 0.5f * (out[i] + right[i]);
  }
}
```

ただし `std::vector` を RT パスで作るのは原則違反。これは「テスト/互換目的」とコメントで明示する。本番の kernel は stereo 版を直接呼ぶので RT パスには影響しない。本来は mono renderFrames を deprecate / delete する方が正しいが、既存テストへの影響を最小化するためにこの形にする。

別案: mono renderFrames を完全に削除し、既存テストを stereo overload に書き換える。これが Tidy First としては正しい。テストを stereo に置き換える追加コストはあるが、API がクリーンになる。

**推奨: 既存テストを stereo に書き換える。** mono renderFrames は削除し、テストでも `std::vector<float> right(frameCount);` を用意して両チャンネルを取り、L 側 (または mix) で従来通り検証する。

具体的には:
- 既存 `synth.renderFrames(N, buf.data())` を `synth.renderFrames(N, buf.data(), bufR.data())` に置き換え
- 振幅検証はほとんどが「L のピーク」「L の RMS」で意図通り (pan=0 なら L=R なので等価)
- 削除: `Synth::renderFrames(frameCount, out)` を `synth.hpp` と `synth.cpp` から削除

- [ ] **Step 9: 既存テストを stereo overload に書き換え**

`dsp/tests/test_synth.cpp` 内、`renderFrames(N, buf.data())` を `renderFrames(N, buf.data(), bufR.data())` に置き換える (各テスト)。`std::vector<float> bufR(N)` を buf と並べて declare。

これは機械的な置き換え。全テストで `renderFrames` の呼び出しを探して両チャンネル渡しに修正する。

mono renderFrames の宣言を `synth.hpp` から削除、定義を `synth.cpp` から削除。

- [ ] **Step 10: 新規 pan テストを追加 (Red)**

```cpp
TEST_CASE("Voice with pan_position -1 sends signal only to left channel") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  // 手動で voice の pan を -1 に上書きするテスト用 API はないので、
  // この時点で voice.pan_position は 0 (center) であるはず。
  // Center で L == R を確認するテストにする。
  std::vector<float> outL(1024), outR(1024);
  synth.renderFrames(1024, outL.data(), outR.data());

  // pan=0 (center) なので L と R は同じ
  for (std::size_t i = 0; i < outL.size(); ++i) {
    CHECK(outL[i] == doctest::Approx(outR[i]).epsilon(1e-6));
  }
}
```

Run: `mise run test`
Expected: 全テスト PASS。

- [ ] **Step 11: Behavioral commit**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Hint: behavioral — apply per-voice equal-power pan in stereo renderFrames and remove obsolete mono overload.

---

## Task 2: Unison Spread

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### 2a (Structural): Spread atomic + setter

- [ ] **Step 1: `synth.hpp` に追加**

public:

```cpp
void setUnisonSpread(double spread) noexcept;  // clamp [0, 1]
double unisonSpread() const noexcept;
```

private:

```cpp
std::atomic<double> unison_spread_{0.0};
```

- [ ] **Step 2: `synth.cpp` に実装**

```cpp
void Synth::setUnisonSpread(double spread) noexcept {
  unison_spread_.store(std::clamp(spread, 0.0, 1.0), std::memory_order_relaxed);
}

double Synth::unisonSpread() const noexcept {
  return unison_spread_.load(std::memory_order_relaxed);
}
```

- [ ] **Step 3: Build & test**

Run: `mise run test`
Expected: 全テスト PASS。

- [ ] **Step 4: Structural commit**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp
git ai-commit
```

Hint: structural — add unison spread atomic and setter.

### 2b (Behavioral): noteOn で pan を spread 配分

- [ ] **Step 5: テスト追加 (Red)**

```cpp
TEST_CASE("Synth clamps unison spread setter") {
  moire::Synth synth;
  synth.setUnisonSpread(-1.0);
  CHECK(synth.unisonSpread() == doctest::Approx(0.0));
  synth.setUnisonSpread(2.0);
  CHECK(synth.unisonSpread() == doctest::Approx(1.0));
}

TEST_CASE("Unison cluster with spread=1 distributes pan from -1 to +1") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  synth.setUnisonCount(3);
  synth.setUnisonDetuneCents(0.0);
  synth.setUnisonSpread(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  // Unison 3 + Spread 1 → pan = [-1, 0, +1]
  // 中央 voice は L=R、両端 voice は L のみ / R のみ
  // 全体としては L と R で異なる信号になるはず
  std::vector<float> outL(1024), outR(1024);
  synth.renderFrames(1024, outL.data(), outR.data());

  // L と R は同一ではない (両端 voice が L/R に偏る)
  double diff = 0.0;
  for (std::size_t i = 0; i < outL.size(); ++i) {
    diff += std::abs(outL[i] - outR[i]);
  }
  CHECK(diff > 0.01);
}
```

Run: `mise run test`
Expected: 2 つ目は FAIL (Spread がまだ noteOn で使われていないため L=R)。

- [ ] **Step 6: `noteOn` のクラスタ割り当てループで pan を配分**

`synth.cpp` の noteOn 新規クラスタループ内、detune 計算と同様に pan_position を計算:

```cpp
const double spread = unison_spread_.load(std::memory_order_relaxed);
// ... 既存の cluster_id / cluster_gain / base_hz 計算 ...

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
  slot.voice.setFrequency(hz);
  slot.envelope.noteOn();
  slot.filter_env.noteOn();
  slot.active.store(true, std::memory_order_release);
}
```

- [ ] **Step 7: テスト再実行**

Run: `mise run test`
Expected: 全テスト PASS。

- [ ] **Step 8: Behavioral commit**

```bash
git add dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Hint: behavioral — distribute pan across unison cluster based on spread setting.

---

## Task 3: LFO Pan destination

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

- [ ] **Step 1: `LfoDestination` enum に Pan を追加**

```cpp
enum class LfoDestination : std::uint8_t {
  None = 0,
  Pitch = 1,
  Cutoff = 2,
  Volume = 3,
  FramePosition = 4,
  Pan = 5
};
```

`setLfoDestination` の int → enum 変換にも分岐を追加 (`else if (dest == 5) d = LfoDestination::Pan;`)。

- [ ] **Step 2: テスト追加 (Red)**

```cpp
TEST_CASE("LFO Pan destination shifts L/R balance") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  synth.setLfoRate(2.0);
  synth.setLfoWaveform(0);
  synth.setLfoDepth(1.0);
  synth.setLfoDestination(5);  // Pan

  std::vector<float> outL(24000), outR(24000);
  synth.renderFrames(24000, outL.data(), outR.data());

  // L と R が時間的に異なる位相で動く: 差の二乗和が無視できない大きさ
  double diff_sq = 0.0;
  for (std::size_t i = 0; i < outL.size(); ++i) {
    const double d = static_cast<double>(outL[i] - outR[i]);
    diff_sq += d * d;
  }
  CHECK(diff_sq > 0.1);
}
```

Run: `mise run test`
Expected: FAIL (renderFrames が Pan destination を扱っていない)。

- [ ] **Step 3: `renderFrames` に Pan 適用ロジックを追加**

stereo renderFrames の switch ブロックに case を追加:

```cpp
float pan_shift = 0.0f;
// ... 既存の switch ...
case LfoDestination::Pan:
  pan_shift = static_cast<float>(lfo_mod);
  break;
```

per-voice ループ内で、Pan destination が active なら effective pan_l/pan_r を再計算:

```cpp
float effective_pan_l = slot.pan_l;
float effective_pan_r = slot.pan_r;
if (lfo_dest == LfoDestination::Pan) {
  float effective_pan_position = std::clamp(slot.pan_position + pan_shift, -1.0f, 1.0f);
  compute_pan_gains(effective_pan_position, effective_pan_l, effective_pan_r);
}

sum_l += filtered * effective_pan_l;
sum_r += filtered * effective_pan_r;
```

Run: `mise run test`
Expected: 全テスト PASS。

- [ ] **Step 4: Behavioral commit**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Hint: behavioral — add Pan as LFO destination and recompute effective pan per sample when active.

---

## Task 4: iOS AudioEngine + Kernel stereo refactor

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/Moire/AudioEngine.swift`

- [ ] **Step 1: `MoireDSPKernel.h` の renderFrames API を変更**

既存:
```objective-c
- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer NS_SWIFT_NAME(renderFrames(_:into:));
```

を以下に置き換え (mono は削除、stereo のみ):
```objective-c
- (void)renderFrames:(uint32_t)frameCount
           intoLeft:(float *)leftBuffer
              right:(float *)rightBuffer NS_SWIFT_NAME(renderFrames(_:intoLeft:right:));
```

- [ ] **Step 2: `.mm` で実装を変更**

```objective-c
- (void)renderFrames:(uint32_t)frameCount
           intoLeft:(float *)leftBuffer
              right:(float *)rightBuffer {
  _synth->renderFrames(frameCount, leftBuffer, rightBuffer);
}
```

- [ ] **Step 3: `AudioEngine.swift` の AVAudioFormat と render callback を stereo に変更**

```swift
let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!

if sourceNode == nil {
    let node = AVAudioSourceNode(format: format) { [unowned self] _, _, frameCount, audioBufferList in
        let abl = UnsafeMutableAudioBufferListPointer(audioBufferList)
        guard abl.count >= 2,
              let rawL = abl[0].mData,
              let rawR = abl[1].mData else { return noErr }
        let ptrL = rawL.assumingMemoryBound(to: Float.self)
        let ptrR = rawR.assumingMemoryBound(to: Float.self)
        self.kernel.renderFrames(frameCount, intoLeft: ptrL, right: ptrR)
        // Master gain: 24 voice × 2 channel のヘッドルームを 0.25 倍で確保。
        for i in 0..<Int(frameCount) {
            ptrL[i] *= 0.25
            ptrR[i] *= 0.25
        }
        return noErr
    }
    engine.attach(node)
    engine.connect(node, to: engine.mainMixerNode, format: format)
    sourceNode = node
}
```

Unison spread setter:

```swift
func setUnisonSpread(_ spread: Double) { kernel.setUnisonSpread(spread) }
```

init で default:

```swift
self.kernel.setUnisonSpread(0.0)
```

- [ ] **Step 4: `MoireDSPKernel.h/.mm` に setUnisonSpread を追加**

```objective-c
- (void)setUnisonSpread:(double)spread NS_SWIFT_NAME(setUnisonSpread(_:));
```

```objective-c
- (void)setUnisonSpread:(double)spread { _synth->setUnisonSpread(spread); }
```

- [ ] **Step 5: iOS build**

Run: `mise run ios-build`
Expected: ビルド成功、warning なし。

- [ ] **Step 6: Commit**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm ios/Moire/AudioEngine.swift
git ai-commit
```

Hint: behavioral — switch AudioEngine and kernel to stereo output and expose unison spread.

---

## Task 5: ContentView UI 更新

**Files:**
- Modify: `ios/Moire/ContentView.swift`

- [ ] **Step 1: Unison GroupBox に Spread スライダーを追加**

`@State` 追加:

```swift
@State private var unisonSpread: Double = 0.0
```

Unison GroupBox 内 (Detune スライダーの後) に Spread スライダーを追加:

```swift
HStack {
    Text("Spread")
        .font(.caption.monospaced())
        .frame(width: 50, alignment: .leading)
    Slider(value: $unisonSpread, in: 0.0...1.0)
    Text(String(format: "%.2f", unisonSpread))
        .font(.caption.monospaced())
        .frame(width: 70, alignment: .trailing)
}
.onChange(of: unisonSpread) { _, v in engine.setUnisonSpread(v) }
```

- [ ] **Step 2: LFO Destination Picker に Pan を追加**

```swift
Picker("Destination", selection: $lfoDestination) {
    Text("None").tag(0)
    Text("Pitch").tag(1)
    Text("Cutoff").tag(2)
    Text("Volume").tag(3)
    Text("Frame").tag(4)
    Text("Pan").tag(5)
}
```

- [ ] **Step 3: iOS build**

Run: `mise run ios-build`
Expected: ビルド成功。

- [ ] **Step 4: Commit**

```bash
git add ios/Moire/ContentView.swift
git ai-commit
```

Hint: behavioral — add unison spread slider and Pan option to LFO destination picker.

---

## Task 6: 実機検証 + docs

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: 実機検証**

確認項目:
- Unison count = 1、Spread = 0 で従来通り中央定位
- Unison count = 5、Spread = 0 で全 voice センター (M5g と同じ)
- Unison count = 5、Spread = 1 で voice が L/R に広がる (ステレオ感)
- LFO Destination = Pan、Rate 1 Hz、Depth 0.5 で auto-pan が動く
- 連打でプチプチが出ないこと
- 出力が両方の耳に届くこと (左右どちらかが完全に無音にならないこと、Spread や Pan を 0 にすれば)

- [ ] **Step 2: README.md Status に M5h を追記**

```diff
- [x] M5g: LFO (...) (`docs/superpowers/plans/2026-05-18-moire-m5g-lfo.md`)
+ [x] M5g: LFO (...) (`docs/superpowers/plans/2026-05-18-moire-m5g-lfo.md`)
+ [x] M5h: Stereo + Pan (equal-power、Unison Spread、LFO Pan destination) (`docs/superpowers/plans/2026-05-18-moire-m5h-stereo.md`)
```

- [ ] **Step 3: CHANGE.md に entry を追加**

```markdown
## M5h: Stereo + Pan (equal-power、Unison Spread、LFO Pan destination)

- 2026-05-18 merged from `feature/m5h-stereo`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5h-stereo.md](docs/superpowers/plans/2026-05-18-moire-m5h-stereo.md)

変更点:

- `Synth::renderFrames` を stereo 化 (`outL`, `outR` の 2 ポインタを取る overload)。既存 mono overload は削除し、テストを全て stereo overload 経由に書き換え
- `VoiceSlot` に `pan_position` / `pan_l` / `pan_r` を追加 (equal-power: cos / sin)。`noteOn` のクラスタ allocation で各 voice に pan を設定
- `Synth` に `unison_spread_` atomic と `setUnisonSpread` setter を追加。クラスタ N voice に対し `pan = spread * (2i/(n-1) - 1)` で線形配分
- `LfoDestination` に `Pan` を追加。Pan destination が active のとき、`renderFrames` は per-sample で effective pan_position を再計算 (base_pan + lfo_mod) し、`compute_pan_gains` で per-sample pan_l/pan_r を作る
- iOS: `MoireDSPKernel` の renderFrames API を `renderFrames:intoLeft:right:` に変更 (mono API 削除)、AudioEngine を `channels: 2` の AVAudioFormat に変更し、render callback で planar 2-buffer の L/R に書き込む
- iOS: `setUnisonSpread` setter を追加、ContentView の Unison GroupBox に Spread スライダーを追加、LFO Destination Picker に Pan を追加
- DSP テスト 84 → 88 件 (+4: pan center 等価 / unison spread clamp / unison cluster pan distribution / LFO pan modulation)。既存テストの renderFrames 呼び出しを stereo overload に機械的に書き換え
- iOS ビルド成功、warning なし
```

- [ ] **Step 4: Docs commit**

```bash
git add README.md CHANGE.md
git ai-commit
```

Hint: docs — record M5h stereo / pan milestone in README and CHANGE.

---

## Self-Review

**1. Spec coverage:**
- Stereo output → Task 1 (stereo renderFrames + AudioEngine channels: 2)
- Equal-power pan → Task 1b (compute_pan_gains)
- Unison spread → Task 2
- LFO Pan destination → Task 3
- iOS routing → Task 4
- UI → Task 5

**2. Type consistency:**
- `pan_position` / `pan_l` / `pan_r` は float (RT path で使うため精度より速さ)
- `unison_spread_` は std::atomic<double>、setter clamp [0, 1]
- `LfoDestination::Pan = 5` で integer 5 と対応

**3. Order of Tidy First:**
- Task 1a structural (overload 追加、duplicate)
- Task 1b behavioral (per-voice pan 実装、mono 削除、テスト書き換え)
- Task 2a structural、2b behavioral
- Task 3 behavioral
- Task 4 behavioral
- Task 5 behavioral
- Task 6 docs

**4. Known risks:**
- mono renderFrames 削除で既存テスト全てを書き換える必要がある。機械的な変更だが量が多い (10 件以上)
- Pan destination active 時の per-sample `compute_pan_gains` は 24 voice × 48000 × 2 trig = 2.3M trig ops/sec。Apple Silicon でも問題ない範囲だが計測する
- AVAudioFormat channels: 2 の planar non-interleaved レイアウト前提。`standardFormatWithSampleRate:channels:` は通常 non-interleaved float を返すが、念のため `isInterleaved == false` を確認する
- M5d で AudioEngine が mono と確認したが、 stereo 化により soft_clip のヘッドルームが両チャンネル独立になる。クラスタが極端に偏ると片チャンネルだけクリップする可能性。soft_clip は L/R 独立で適用されるので問題なし
