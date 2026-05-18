# M5g LFO Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development to implement this plan task-by-task.

**Goal:** 1 本の global LFO (free-running) を追加し、destination Picker で Pitch / Cutoff / Volume / FramePosition のいずれかに変調を適用する。波形は Sine / Triangle / Square / Saw の 4 種、レートは 0.01-30 Hz、depth は [0, 1]。

**Architecture:** 新規 `moire::LFO` クラス (位相を 0..1 で持ち、波形ごとに値を生成)。`Synth` が単一の LFO インスタンスを持ち、destination atomic に応じて `renderFrames` 内で各 voice の出力経路へ適切に変調を適用する。Pitch と FramePosition は `WavetableVoice::processSample` に新規 overload を追加して per-sample で渡す。Cutoff は既存 filter env と合算、Volume は per-voice cluster_gain にスケールを掛ける。

**Tech Stack:** C++20 / doctest、`std::atomic`、`std::sin`、SwiftUI Picker + Slider。

**Resolved decisions:**
- 1 LFO + 1 destination picker
- Global phase (per-voice ではない、free-running)
- 4 波形: Sine / Triangle / Square / Saw
- Rate 0.01-30 Hz
- Modulation depth scaling:
  - Pitch: ±12 semitones at depth=1 (1 オクターブ振動)
  - Cutoff: ±4 octave at depth=1 (filter env と同じスケール、両者は加算)
  - Volume: ±0.5 swing at depth=1 (`vol_mod = 1.0 + lfo * depth * 0.5`、0.5〜1.5 のレンジ)
  - FramePosition: ±num_frames at depth=1 (波形を端から端までスキャン)

---

## Task 1: `moire::LFO` モジュール

**Files:**
- Create: `dsp/include/moire/lfo.hpp`
- Create: `dsp/src/lfo.cpp`
- Create: `dsp/tests/test_lfo.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `dsp/tests/CMakeLists.txt`

### 1a (Structural): スカフォールド + プレースホルダー

- [ ] **Step 1: `dsp/include/moire/lfo.hpp` を作成**

```cpp
#pragma once

#include <atomic>
#include <cstdint>

namespace moire {

class LFO {
 public:
  enum class Waveform : std::uint8_t { Sine = 0, Triangle = 1, Square = 2, Saw = 3 };

  LFO() = default;

  // Main thread
  void setSampleRate(double sr) noexcept;
  void setRateHz(double hz) noexcept;     // clamp [0.01, 30.0]
  void setWaveform(Waveform wf) noexcept;

  // Observation (test 用)
  double rateHz() const noexcept;
  Waveform waveform() const noexcept;

  // RT thread。1 サンプル進めて現在値を [-1, +1] で返す。
  float tick() noexcept;

  // RT thread。位相 0 にリセット。
  void reset() noexcept;

 private:
  std::atomic<double> rate_hz_{1.0};
  std::atomic<Waveform> waveform_{Waveform::Sine};

  // RT thread exclusive
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;  // [0, 1)
};

}  // namespace moire
```

- [ ] **Step 2: `dsp/src/lfo.cpp` を作成（プレースホルダー process）**

```cpp
#include "moire/lfo.hpp"

#include <algorithm>
#include <cmath>

namespace moire {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
}

void LFO::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void LFO::setRateHz(double hz) noexcept {
  rate_hz_.store(std::clamp(hz, 0.01, 30.0), std::memory_order_relaxed);
}

void LFO::setWaveform(Waveform wf) noexcept {
  waveform_.store(wf, std::memory_order_relaxed);
}

double LFO::rateHz() const noexcept {
  return rate_hz_.load(std::memory_order_relaxed);
}

LFO::Waveform LFO::waveform() const noexcept {
  return waveform_.load(std::memory_order_relaxed);
}

void LFO::reset() noexcept {
  phase_ = 0.0;
}

float LFO::tick() noexcept {
  return 0.0f;  // placeholder。Task 1b で波形を実装。
}

}  // namespace moire
```

- [ ] **Step 3: `dsp/CMakeLists.txt` に登録**

`src/lfo.cpp` と `include/moire/lfo.hpp` をそれぞれの target_sources ブロックに追加。

- [ ] **Step 4: `dsp/tests/CMakeLists.txt` に登録**

`test_lfo.cpp` を追加。

- [ ] **Step 5: `dsp/tests/test_lfo.cpp` を作成（最低限）**

```cpp
#include <doctest/doctest.h>
#include "moire/lfo.hpp"

TEST_CASE("LFO defaults") {
  moire::LFO lfo;
  CHECK(lfo.rateHz() == doctest::Approx(1.0));
  CHECK(lfo.waveform() == moire::LFO::Waveform::Sine);
}

TEST_CASE("LFO clamps rate") {
  moire::LFO lfo;
  lfo.setRateHz(0.0);
  CHECK(lfo.rateHz() == doctest::Approx(0.01));
  lfo.setRateHz(100.0);
  CHECK(lfo.rateHz() == doctest::Approx(30.0));
}

TEST_CASE("LFO placeholder tick returns 0") {
  moire::LFO lfo;
  lfo.setSampleRate(48000.0);
  CHECK(lfo.tick() == 0.0f);
}
```

- [ ] **Step 6: Build & test**

Run: `mise run test`
Expected: 全テスト PASS。LFO テスト 3 件追加。

- [ ] **Step 7: Structural commit**

```bash
git add dsp/include/moire/lfo.hpp dsp/src/lfo.cpp dsp/tests/test_lfo.cpp dsp/CMakeLists.txt dsp/tests/CMakeLists.txt
git ai-commit
```

Hint: structural — scaffold LFO class with atomic params and placeholder tick.

### 1b (Behavioral): 4 波形を実装

- [ ] **Step 8: 波形テストを追加（Red）**

`test_lfo.cpp` 末尾に追加:

```cpp
#include <vector>
#include <cmath>

namespace {
constexpr double kSampleRate = 48000.0;

std::vector<float> render(moire::LFO& lfo, std::size_t n) {
  std::vector<float> out(n);
  for (std::size_t i = 0; i < n; ++i) out[i] = lfo.tick();
  return out;
}
}  // namespace

TEST_CASE("LFO Sine produces bipolar smooth wave") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(10.0);
  lfo.setWaveform(moire::LFO::Waveform::Sine);

  auto out = render(lfo, 4800);  // 0.1s = 1 full cycle
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
  CHECK(min_v > -1.01f);
  CHECK(max_v < 1.01f);
}

TEST_CASE("LFO Triangle has linear ramps") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Triangle);

  auto out = render(lfo, 48000);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
}

TEST_CASE("LFO Square alternates between -1 and +1") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Square);

  auto out = render(lfo, 48000);
  // Square: 値は -1 または +1 のいずれか (ほぼ)
  int pos = 0, neg = 0;
  for (float s : out) {
    if (s > 0.9f) ++pos;
    else if (s < -0.9f) ++neg;
  }
  CHECK(pos > 20000);
  CHECK(neg > 20000);
}

TEST_CASE("LFO Saw ramps from -1 to +1 then drops") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);

  auto out = render(lfo, 48000);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.95f);
  CHECK(max_v > 0.95f);
}

TEST_CASE("LFO reset returns phase to zero (sine starts at 0 and rises)") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Sine);
  lfo.tick(); lfo.tick();
  lfo.reset();
  const float first = lfo.tick();
  // sine(2*pi*0) = 0 だが、reset 後の最初の tick で位相が 1/48000 進むため僅かに > 0
  CHECK(std::abs(first) < 0.001f);
}
```

`<algorithm>` の `std::min` / `std::max` のため `<algorithm>` を追加すること。

Run: `mise run test`
Expected: FAIL（placeholder が 0 を返すため）。

- [ ] **Step 9: `lfo.cpp` の `tick()` を実装**

placeholder を以下に置き換え:

```cpp
float LFO::tick() noexcept {
  const double rate = rate_hz_.load(std::memory_order_relaxed);
  const Waveform wf = waveform_.load(std::memory_order_relaxed);

  float out = 0.0f;
  switch (wf) {
    case Waveform::Sine:
      out = static_cast<float>(std::sin(kTwoPi * phase_));
      break;
    case Waveform::Triangle:
      // phase [0, 0.5) → -1 から +1、[0.5, 1) → +1 から -1
      out = phase_ < 0.5
        ? static_cast<float>(-1.0 + 4.0 * phase_)
        : static_cast<float>(3.0 - 4.0 * phase_);
      break;
    case Waveform::Square:
      out = phase_ < 0.5 ? 1.0f : -1.0f;
      break;
    case Waveform::Saw:
      // phase [0, 1) → -1 から +1
      out = static_cast<float>(2.0 * phase_ - 1.0);
      break;
  }

  phase_ += rate / sample_rate_;
  if (phase_ >= 1.0) phase_ -= 1.0;

  return out;
}
```

- [ ] **Step 10: テスト再実行**

Run: `mise run test`
Expected: 全 テスト PASS (LFO 関連 8 件)。

- [ ] **Step 11: Behavioral commit**

```bash
git add dsp/src/lfo.cpp dsp/tests/test_lfo.cpp
git ai-commit
```

Hint: behavioral — implement LFO waveform generation for Sine/Triangle/Square/Saw.

---

## Task 2: `WavetableVoice::processSample` に変調 overload を追加

**Files:**
- Modify: `dsp/include/moire/wavetable_voice.hpp`
- Modify: `dsp/src/wavetable_voice.cpp`
- Modify: `dsp/tests/test_wavetable_voice.cpp`

### Step 1: ヘッダに overload を宣言

`wavetable_voice.hpp` の既存 `processSample(const WavetableStore& store)` の隣に:

```cpp
// RT thread。pitch_factor は phase_increment への倍率 (1.0 = 変調なし)、
// frame_position_offset は frame_position に加算するオフセット (0.0 = 変調なし)。
float processSample(const WavetableStore& store,
                    double pitch_factor,
                    double frame_position_offset) noexcept;
```

### Step 2: `wavetable_voice.cpp` で実装を切り出し

既存 `processSample(store)` を新 overload への委譲に書き換え:

```cpp
float WavetableVoice::processSample(const WavetableStore& store) noexcept {
  return processSample(store, 1.0, 0.0);
}

float WavetableVoice::processSample(const WavetableStore& store,
                                    double pitch_factor,
                                    double frame_position_offset) noexcept {
  // 既存の processSample 本体を移植し、以下 2 点を変更:
  // - phase_increment_ の load 結果に pitch_factor を掛けたものを effective phase increment とする
  // - frame_position_ の load 結果に frame_position_offset を加算し、[0, num_frames-1] にクランプ
}
```

具体的には:

```cpp
float WavetableVoice::processSample(const WavetableStore& store,
                                    double pitch_factor,
                                    double frame_position_offset) noexcept {
  const auto* snapshot = store.acquireSnapshot();
  if (snapshot == nullptr || snapshot->num_frames == 0) return 0.0f;

  const double phase_inc_base = phase_increment_.load(std::memory_order_relaxed);
  const double effective_phase_inc = phase_inc_base * pitch_factor;

  const double frame_base = frame_position_.load(std::memory_order_relaxed);
  const double max_frame = static_cast<double>(snapshot->num_frames - 1);
  const double effective_frame = std::clamp(frame_base + frame_position_offset, 0.0, max_frame);

  // 残りの mipmap/トリリニア補間は既存のまま。frame_position の代わりに effective_frame を使うこと。
  // phase advance は effective_phase_inc を使う。
  // ...既存の処理...

  phase_ += effective_phase_inc;
  if (phase_ >= 1.0) phase_ -= 1.0;
  if (phase_ < 0.0) phase_ += 1.0;  // pitch_factor が負になるケースは想定外だが防衛的に

  return sample;
}
```

`std::clamp` のため `<algorithm>` を追加 (既にあれば不要)。

既存処理を新変数 `effective_frame` と `effective_phase_inc` に置き換えるだけで、ロジックそのものは変えない。

### Step 3: テストを追加 (Red → Green)

`test_wavetable_voice.cpp` に:

```cpp
TEST_CASE("WavetableVoice processSample with pitch_factor=1.0 matches base call") {
  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(440.0);
  std::vector<float> table(2048);
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = std::sin(2.0 * M_PI * i / table.size());
  }
  moire::WavetableStore store;
  store.loadWavetable(table, 1);

  std::vector<float> a(256), b(256);
  for (auto& s : a) s = v.processSample(store);

  moire::WavetableVoice v2;
  v2.setSampleRate(48000.0);
  v2.setFrequency(440.0);
  for (auto& s : b) s = v2.processSample(store, 1.0, 0.0);

  for (size_t i = 0; i < 256; ++i) {
    CHECK(a[i] == doctest::Approx(b[i]).epsilon(1e-6));
  }
}

TEST_CASE("WavetableVoice processSample with pitch_factor=2.0 doubles the apparent frequency") {
  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(220.0);  // 220Hz @ factor=2 → 440Hz
  std::vector<float> table(2048);
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = std::sin(2.0 * M_PI * i / table.size());
  }
  moire::WavetableStore store;
  store.loadWavetable(table, 1);

  std::vector<float> out(48000);
  for (auto& s : out) s = v.processSample(store, 2.0, 0.0);

  // ゼロクロスをカウントして実効周波数を推定
  int crossings = 0;
  for (size_t i = 1; i < out.size(); ++i) {
    if ((out[i-1] < 0.0f) != (out[i] < 0.0f)) ++crossings;
  }
  const double estimated_hz = crossings / 2.0;
  CHECK(estimated_hz == doctest::Approx(440.0).epsilon(0.05));
}
```

### Step 4: Build & test

Run: `mise run test`
Expected: 全テスト PASS。

### Step 5: Commit (structural — overload 追加で振る舞いは変わらず)

```bash
git add dsp/include/moire/wavetable_voice.hpp dsp/src/wavetable_voice.cpp dsp/tests/test_wavetable_voice.cpp
git ai-commit
```

Hint: structural — add WavetableVoice::processSample overload with pitch and frame position modulation.

---

## Task 3: Synth に LFO 統合

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### 3a (Structural): LFO メンバ + destination atomic + setter

- [ ] **Step 1: `synth.hpp` に変更**

include 追加:

```cpp
#include "moire/lfo.hpp"
```

`Synth` クラス public に追加:

```cpp
enum class LfoDestination : std::uint8_t { None = 0, Pitch = 1, Cutoff = 2, Volume = 3, FramePosition = 4 };

// LFO (main thread)
void setLfoRate(double hz) noexcept;
void setLfoWaveform(int waveform) noexcept;  // 0=Sine, 1=Triangle, 2=Square, 3=Saw
void setLfoDepth(double depth) noexcept;     // clamp [0, 1]
void setLfoDestination(int dest) noexcept;   // 0=None, 1=Pitch, 2=Cutoff, 3=Volume, 4=FramePosition
```

private に追加:

```cpp
LFO lfo_;
std::atomic<double> lfo_depth_{0.0};
std::atomic<LfoDestination> lfo_destination_{LfoDestination::None};
```

- [ ] **Step 2: `synth.cpp` で setter 実装と sample rate 伝搬**

ctor と `setSampleRate` に `lfo_.setSampleRate(sample_rate_);` を追加。

setter 実装:

```cpp
void Synth::setLfoRate(double hz) noexcept {
  lfo_.setRateHz(hz);
}

void Synth::setLfoWaveform(int waveform) noexcept {
  LFO::Waveform wf = LFO::Waveform::Sine;
  if (waveform == 1) wf = LFO::Waveform::Triangle;
  else if (waveform == 2) wf = LFO::Waveform::Square;
  else if (waveform == 3) wf = LFO::Waveform::Saw;
  lfo_.setWaveform(wf);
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
  lfo_destination_.store(d, std::memory_order_relaxed);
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

Hint: structural — add LFO instance and destination/depth atomics to Synth.

### 3b (Behavioral): renderFrames で LFO を適用

- [ ] **Step 5: LFO 適用テストを追加（Red）**

`test_synth.cpp` に追加:

```cpp
TEST_CASE("LFO modulates volume when destination is Volume") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  // 高速 LFO で 1 ブロックに複数周期分含める
  synth.setLfoRate(20.0);
  synth.setLfoWaveform(0);  // Sine
  synth.setLfoDepth(1.0);
  synth.setLfoDestination(3);  // Volume

  std::vector<float> out(4800);
  synth.renderFrames(4800, out.data());

  // LFO 適用で振幅が変動する範囲を確認: max は base の約 1.5 倍を超え、
  // min はベース振幅より明らかに小さい
  float peak = 0.0f, valley = 1e9f;
  for (size_t i = 100; i < out.size() - 100; ++i) {  // attack 領域を除外
    const float abs_s = std::abs(out[i]);
    peak = std::max(peak, abs_s);
    valley = std::min(valley, abs_s);
  }
  CHECK(peak > valley * 2.0f);  // 振幅が大きく変動している
}
```

Run: `mise run test`
Expected: FAIL (LFO がまだ適用されていない)。

- [ ] **Step 6: `renderFrames` を LFO 対応に書き換え**

```cpp
void Synth::renderFrames(std::uint32_t frameCount, float* out) noexcept {
  const double base_cutoff = base_filter_cutoff_hz_.load(std::memory_order_relaxed);
  const double filter_env_depth = filter_env_depth_.load(std::memory_order_relaxed);
  const double lfo_depth = lfo_depth_.load(std::memory_order_relaxed);
  const LfoDestination lfo_dest = lfo_destination_.load(std::memory_order_relaxed);
  constexpr double kOctaveRange = 4.0;
  constexpr double kPitchSemitoneRange = 12.0;

  for (std::uint32_t i = 0; i < frameCount; ++i) {
    const float lfo_value = lfo_.tick();
    const double lfo_mod = lfo_value * lfo_depth;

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
        frame_pos_offset = lfo_mod * static_cast<double>(store_.numFrames());
        break;
      case LfoDestination::None:
        break;
    }

    float sum = 0.0f;
    for (auto& slot : voices_) {
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float env_level = slot.envelope.tick();
      const float filter_env_level = slot.filter_env.tick();
      const float raw = slot.voice.processSample(store_, pitch_factor, frame_pos_offset)
                        * env_level * slot.cluster_gain * vol_factor;

      const double total_cutoff_octaves = filter_env_depth * filter_env_level * kOctaveRange + cutoff_lfo_octaves;
      const double modulated_cutoff = base_cutoff * std::pow(2.0, total_cutoff_octaves);
      sum += slot.filter.process(raw, modulated_cutoff);

      if (slot.envelope.isIdle()) {
        slot.active.store(false, std::memory_order_release);
      }
    }
    out[i] = soft_clip(sum);
  }
}
```

注意点:
- LFO は per-sample で tick (位相は毎サンプル進む)
- destination が None のとき pitch_factor=1.0, frame_pos_offset=0.0, vol_factor=1.0, cutoff_lfo_octaves=0.0 となり M5f と同じ挙動
- voice.processSample に第 2 引数の overload を呼び出している (Task 2)
- Cutoff destination: filter env と LFO の貢献を octave で加算

- [ ] **Step 7: テスト再実行**

Run: `mise run test`
Expected: 新規 1 件 PASS、既存 75 件も全 green。

destination = None で M5f と同じ挙動になるよう、既存テスト全てに影響がないことを確認する。

- [ ] **Step 8: Behavioral commit**

```bash
git add dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Hint: behavioral — apply LFO modulation to selected destination in renderFrames.

---

## Task 4: iOS ブリッジ + UI

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/Moire/AudioEngine.swift`
- Modify: `ios/Moire/ContentView.swift`

### 4a: ブリッジ + AudioEngine

- [ ] **Step 1: `MoireDSPKernel.h` に宣言**

```objective-c
// LFO (main thread)。
- (void)setLfoRate:(double)hz NS_SWIFT_NAME(setLfoRate(_:));
- (void)setLfoWaveform:(int)waveform NS_SWIFT_NAME(setLfoWaveform(_:));
- (void)setLfoDepth:(double)depth NS_SWIFT_NAME(setLfoDepth(_:));
- (void)setLfoDestination:(int)dest NS_SWIFT_NAME(setLfoDestination(_:));
```

- [ ] **Step 2: `.mm` に実装**

```objective-c
- (void)setLfoRate:(double)hz { _synth->setLfoRate(hz); }
- (void)setLfoWaveform:(int)waveform { _synth->setLfoWaveform(waveform); }
- (void)setLfoDepth:(double)depth { _synth->setLfoDepth(depth); }
- (void)setLfoDestination:(int)dest { _synth->setLfoDestination(dest); }
```

- [ ] **Step 3: `AudioEngine.swift` に wrapper + init defaults**

```swift
func setLfoRate(_ hz: Double) { kernel.setLfoRate(hz) }
func setLfoWaveform(_ wf: Int) { kernel.setLfoWaveform(Int32(wf)) }
func setLfoDepth(_ depth: Double) { kernel.setLfoDepth(depth) }
func setLfoDestination(_ dest: Int) { kernel.setLfoDestination(Int32(dest)) }
```

init で defaults:

```swift
self.kernel.setLfoRate(1.0)
self.kernel.setLfoWaveform(0)  // Sine
self.kernel.setLfoDepth(0.0)
self.kernel.setLfoDestination(0)  // None
```

- [ ] **Step 4: iOS build**

Run: `mise run ios-build`
Expected: 成功。

- [ ] **Step 5: Commit**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm ios/Moire/AudioEngine.swift
git ai-commit
```

Hint: behavioral — wire LFO setters from Swift through to the DSP kernel.

### 4b: ContentView に LFO GroupBox

- [ ] **Step 6: `@State` 変数追加**

```swift
@State private var lfoRate: Double = 1.0
@State private var lfoWaveform: Int = 0  // 0=Sine, 1=Triangle, 2=Square, 3=Saw
@State private var lfoDepth: Double = 0.0
@State private var lfoDestination: Int = 0  // 0=None, 1=Pitch, 2=Cutoff, 3=Volume, 4=FramePosition
```

- [ ] **Step 7: LazyVGrid の 5 番目の GroupBox として追加**

現在のグリッド配置 (Row 1: ADSR / Filter、Row 2: Unison / Filter Env) に LFO を追加するため、3 行レイアウトに拡張する:

- Row 1: ADSR (左) / Filter (右)
- Row 2: Unison (左) / Filter Env (右)
- Row 3: LFO (左、または全幅)

LazyVGrid は要素数が偶数でないと最後の段が片側だけになるため、LFO を 1 要素として追加し、右側は空になる。または LFO GroupBox に `.gridCellColumns(2)` を付けて全幅にする (iOS 16+):

```swift
GroupBox(label: Text("LFO")) {
    VStack(alignment: .leading, spacing: 4) {
        Picker("Waveform", selection: $lfoWaveform) {
            Text("Sine").tag(0)
            Text("Tri").tag(1)
            Text("Sqr").tag(2)
            Text("Saw").tag(3)
        }
        .pickerStyle(.segmented)
        .onChange(of: lfoWaveform) { _, v in engine.setLfoWaveform(v) }

        Picker("Destination", selection: $lfoDestination) {
            Text("None").tag(0)
            Text("Pitch").tag(1)
            Text("Cutoff").tag(2)
            Text("Volume").tag(3)
            Text("Frame").tag(4)
        }
        .pickerStyle(.segmented)
        .onChange(of: lfoDestination) { _, v in engine.setLfoDestination(v) }

        HStack {
            Text("Rate")
            Slider(value: $lfoRate, in: 0.01...30.0)
            Text(String(format: "%.2f Hz", lfoRate))
        }
        .onChange(of: lfoRate) { _, v in engine.setLfoRate(v) }

        HStack {
            Text("Depth")
            Slider(value: $lfoDepth, in: 0.0...1.0)
            Text(String(format: "%.2f", lfoDepth))
        }
        .onChange(of: lfoDepth) { _, v in engine.setLfoDepth(v) }
    }
}
```

LFO GroupBox は他より中身が多い (waveform picker + destination picker + 2 sliders) ため、見やすさのため全幅にすることを検討。iOS 16+ の `Grid` を使えば `.gridCellColumns(2)` で 1 要素を 2 列分にできる。LazyVGrid では難しいので、シンプルに 5 GroupBox を 2 列レイアウトのままにし、最後の LFO を 1 セル占有とする (右側は空き) — 視覚的な許容範囲ならこれで OK。

- [ ] **Step 8: iOS build**

Run: `mise run ios-build`
Expected: 成功、warning なし。

- [ ] **Step 9: Commit**

```bash
git add ios/Moire/ContentView.swift
git ai-commit
```

Hint: behavioral — add LFO GroupBox with waveform / destination pickers and rate / depth sliders.

---

## Task 5: 実機検証 + docs

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: 実機検証**

確認項目:
- Destination = None で M5f と同じ挙動 (LFO は走っているが何も変調しない)
- Destination = Pitch、Rate 5Hz、Depth 0.3 でビブラート
- Destination = Cutoff、Rate 2Hz、Depth 0.7 で auto-wah
- Destination = Volume、Rate 4Hz、Depth 0.5 でトレモロ
- Destination = Frame Position、Rate 0.5Hz、Depth 0.5 で wavetable scanning が動く
- 4 波形 (Sine / Triangle / Square / Saw) の切り替えで音色変化を確認
- Rate スライダー 0.01〜30 Hz で滑らかに変化

- [ ] **Step 2: README.md Status に M5g を追記**

```diff
- [x] M5f: Filter envelope (...) (`docs/superpowers/plans/2026-05-18-moire-m5f-filter-envelope.md`)
+ [x] M5f: Filter envelope (...) (`docs/superpowers/plans/2026-05-18-moire-m5f-filter-envelope.md`)
+ [x] M5g: LFO (1 本、4 波形、4 destinations) (`docs/superpowers/plans/2026-05-18-moire-m5g-lfo.md`)
```

- [ ] **Step 3: CHANGE.md に entry を追加**

```markdown
## M5g: LFO (1 本、4 波形、4 destinations)

- 2026-05-18 merged from `feature/m5g-lfo`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5g-lfo.md](docs/superpowers/plans/2026-05-18-moire-m5g-lfo.md)

変更点:

- 新規 `moire::LFO` クラス (位相 0..1 で持つ free-running 発振器、Sine / Triangle / Square / Saw)
- `WavetableVoice::processSample` に変調 overload を追加。pitch_factor (phase_increment 倍率) と frame_position_offset (frame_position 加算) を per-sample で渡せる
- `Synth` に LFO 1 本と `lfo_depth_` / `lfo_destination_` の atomic を追加。`setLfoRate` / `setLfoWaveform` / `setLfoDepth` / `setLfoDestination` setter を公開
- destination は None / Pitch / Cutoff / Volume / FramePosition の 5 種から Picker で 1 つ選択。Pitch は ±12 semitone、Cutoff は ±4 octave (filter env と加算)、Volume は 0.5〜1.5 倍、FramePosition は ±num_frames のレンジ
- `renderFrames` で毎サンプル `lfo.tick()` を呼び、destination に応じて適切な変調を適用
- iOS: `MoireDSPKernel` / AudioEngine に対応 setter、ContentView に LFO GroupBox (Waveform picker / Destination picker / Rate / Depth スライダー) を追加
- DSP テスト 75 → 84 件 (+9: LFO defaults / clamp / 4 波形 / reset / processSample overload 整合 / pitch_factor=2 / LFO volume modulation)
- iOS ビルド成功、warning なし
```

- [ ] **Step 4: Docs commit**

```bash
git add README.md CHANGE.md
git ai-commit
```

Hint: docs — record M5g LFO milestone in README and CHANGE.

---

## Self-Review

**1. Spec coverage:**
- Global LFO → Task 1 + 3 (single LFO instance in Synth)
- 4 波形 → Task 1b (Sine / Triangle / Square / Saw)
- Rate clamping → Task 1a (`setRateHz` clamps to [0.01, 30.0])
- Destination picker → Task 3a (LfoDestination enum + setter), Task 4b (UI)
- Modulation scaling: ±12 semi / ±4 oct / 0.5 vol swing / ±num_frames → Task 3b (renderFrames switch)

**2. Type consistency:**
- LFO::Waveform enum class、Synth は int 引数で受けて変換
- LfoDestination も enum class、Synth は int 引数で受けて変換
- pitch_factor / frame_position_offset は double

**3. Order of Tidy First:**
- Task 1a: structural (placeholder)
- Task 1b: behavioral (波形実装)
- Task 2: structural (overload 追加で振る舞いは変わらず)
- Task 3a: structural (LFO メンバ + setter、renderFrames は触らない)
- Task 3b: behavioral (renderFrames に LFO 統合)
- Task 4: behavioral / UI
- Task 5: docs

**4. Known risks:**
- `std::pow(2.0, ...)` を毎サンプル × pitch 用に 1 回 + 24 voice 別の filter cutoff 用に 24 回 = 25 pow/sample。Apple Silicon で 1.2M pow/sec、まだ余裕はあるが pitch 用は voice ループ外に出してあるので 1 回/sample で良い (実装済み)
- LFO destination 切替時に直前の変調が残った状態で次の destination が突然 0 から始まる、というケース。実用上は問題ない (None → Pitch でも瞬間的にゼロから振動が始まるだけ)
- `store_.numFrames()` が 0 のときの FramePosition modulation は frame_pos_offset=0 となり問題なし
