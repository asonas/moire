# Osc3 + Noise + Sub Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 第三 WT オシレータ・ホワイトノイズ・専用サブオシを各 voice のフィルタ前ミックスに加え、WUB ベースの土台を厚くする。osc3 warp/sync を mod 対象に追加する。

**Architecture:** ノイズとサブは小さな header-only ユニット (`NoiseSource` / `SubOscillator`) として切り出し単体テスト。`Synth::VoiceSlot` に `voice3` / `noise` / `sub` を持たせ、render ループの `mixed` に加算 (env・cluster_gain・filter・drive を通る)。mod 宛先に `Osc3Warp(10)`/`Osc3Sync(11)` を足す。ブリッジ→AudioEngine→OscillatorPanel→WUB パッチへ配線。

**Tech Stack:** C++20 (doctest, `mise run test`), Objective-C++ ブリッジ, Swift 5.10 / SwiftUI。iOS は `mise run ios-gen` 後 `xcodebuild ... -destination 'platform=iOS Simulator,name=iPad Pro 13-inch (M5)'`（mise 既定の 11-inch sim は未導入）。

**Worktree:** `/Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/osc3-noise-sub`（ブランチ `feature/osc3-noise-sub`）。git は `git -C <worktree>`。コミットは bare `git ai-commit`（`-m` 不可・メッセージ自動生成。失敗時のみ `git commit -m` フォールバック）。`.xcodeproj` はステージしない。

---

## File Structure

- `dsp/include/moire/noise_source.hpp` — voice ごとホワイトノイズ（header-only, Create）
- `dsp/include/moire/sub_oscillator.hpp` — Sine/Square サブオシ（header-only, Create）
- `dsp/tests/test_noise_source.cpp` / `dsp/tests/test_sub_oscillator.cpp` — 単体テスト（Create）
- `dsp/tests/CMakeLists.txt` — 上記2テストを `moire_tests` に登録（Modify）
- `dsp/include/moire/synth.hpp` / `dsp/src/synth.cpp` — VoiceSlot・atomic・setter・render・mod 宛先（Modify）
- `dsp/tests/test_synth.cpp` — osc3/noise/sub/mod 統合テスト（Modify）
- `ios/Moire/Bridging/MoireDSPKernel.h`/`.mm` — ブリッジ（Modify）
- `ios/Moire/AudioEngine.swift` — Swift ラッパ（Modify）
- `ios/Moire/OscillatorPanel.swift` / `SynthPanel.swift` / `ContentView.swift` — UI + 配線（Modify）

---

## Task 1: NoiseSource ユニット

**Files:**
- Create: `dsp/include/moire/noise_source.hpp`
- Test: `dsp/tests/test_noise_source.cpp`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: 失敗するテストを書く（Red）**

`dsp/tests/test_noise_source.cpp` を新規作成:

```cpp
#include <doctest/doctest.h>
#include "moire/noise_source.hpp"

TEST_CASE("NoiseSource output is finite and in [-1, 1)") {
  moire::NoiseSource n;
  n.seed(12345u);
  for (int i = 0; i < 10000; ++i) {
    const float s = n.tick();
    CHECK(std::isfinite(s));
    CHECK(s >= -1.0f);
    CHECK(s < 1.0f);
  }
}

TEST_CASE("NoiseSource is deterministic for the same seed") {
  moire::NoiseSource a, b;
  a.seed(999u);
  b.seed(999u);
  for (int i = 0; i < 1000; ++i) CHECK(a.tick() == b.tick());
}

TEST_CASE("NoiseSource differs for different seeds") {
  moire::NoiseSource a, b;
  a.seed(1u);
  b.seed(2u);
  int diff = 0;
  for (int i = 0; i < 1000; ++i) if (a.tick() != b.tick()) ++diff;
  CHECK(diff > 900);  // ほぼ全サンプル異なる
}

TEST_CASE("NoiseSource seed 0 is corrected to nonzero") {
  moire::NoiseSource n;
  n.seed(0u);
  CHECK(n.tick() != 0.0f);  // 縮退しない
}
```

`#include <cmath>` は doctest 経由で入らないので、ファイル先頭の include に `#include <cmath>` を追加する。

- [ ] **Step 2: テストを登録する**

`dsp/tests/CMakeLists.txt` の `add_executable(moire_tests` のソース列の `test_lfo_curve.cpp` の行の直後に追加:

```cmake
  test_noise_source.cpp
```

- [ ] **Step 3: テストが失敗（ビルドエラー）することを確認**

Run: `mise run test 2>&1 | grep -i "noise_source\|error" | head`
Expected: `moire/noise_source.hpp` not found のコンパイルエラー。

- [ ] **Step 4: NoiseSource を実装（Green）**

`dsp/include/moire/noise_source.hpp` を新規作成:

```cpp
#pragma once

#include <cstdint>

namespace moire {

// voice ごとのホワイトノイズ。決定的 xorshift32 で [-1, 1) を返す。
class NoiseSource {
 public:
  void seed(std::uint32_t s) noexcept { state_ = (s == 0u) ? 1u : s; }
  void reset() noexcept { state_ = 1u; }

  float tick() noexcept {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    // [0, 2^32) → [-1, 1)
    return static_cast<float>(state_) * (2.0f / 4294967296.0f) - 1.0f;
  }

 private:
  std::uint32_t state_ = 1u;
};

}  // namespace moire
```

- [ ] **Step 5: テストが通ることを確認（Green）**

Run: `mise run test 2>&1 | tail -4`
Expected: 全テスト PASS。

- [ ] **Step 6: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/osc3-noise-sub add dsp/include/moire/noise_source.hpp dsp/tests/test_noise_source.cpp dsp/tests/CMakeLists.txt
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/osc3-noise-sub ai-commit
```

---

## Task 2: SubOscillator ユニット

**Files:**
- Create: `dsp/include/moire/sub_oscillator.hpp`
- Test: `dsp/tests/test_sub_oscillator.cpp`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: 失敗するテストを書く（Red）**

`dsp/tests/test_sub_oscillator.cpp` を新規作成:

```cpp
#include <doctest/doctest.h>
#include "moire/sub_oscillator.hpp"

#include <cmath>
#include <vector>

TEST_CASE("SubOscillator sine is bounded and finite") {
  moire::SubOscillator s;
  s.setSampleRate(48000.0);
  s.setFrequency(100.0);
  s.setWaveform(0);  // Sine
  for (int i = 0; i < 4800; ++i) {
    const float v = s.tick();
    CHECK(std::isfinite(v));
    CHECK(v >= -1.001f);
    CHECK(v <= 1.001f);
  }
}

TEST_CASE("SubOscillator square outputs only +/-1") {
  moire::SubOscillator s;
  s.setSampleRate(48000.0);
  s.setFrequency(100.0);
  s.setWaveform(1);  // Square
  for (int i = 0; i < 4800; ++i) {
    const float v = s.tick();
    CHECK((v == 1.0f || v == -1.0f));
  }
}

TEST_CASE("SubOscillator sine period matches frequency") {
  moire::SubOscillator s;
  s.setSampleRate(48000.0);
  s.setFrequency(100.0);  // 周期 = 480 サンプル
  s.setWaveform(0);
  // ゼロ交差 (負→正) の間隔が約 480 サンプルになる
  std::vector<int> crossings;
  float prev = s.tick();
  for (int i = 1; i < 4800; ++i) {
    const float v = s.tick();
    if (prev < 0.0f && v >= 0.0f) crossings.push_back(i);
    prev = v;
  }
  REQUIRE(crossings.size() >= 2);
  const int period = crossings[1] - crossings[0];
  CHECK(period >= 470);
  CHECK(period <= 490);
}
```

- [ ] **Step 2: テストを登録する**

`dsp/tests/CMakeLists.txt` の `test_noise_source.cpp` 行の直後に追加:

```cmake
  test_sub_oscillator.cpp
```

- [ ] **Step 3: テストが失敗することを確認**

Run: `mise run test 2>&1 | grep -i "sub_oscillator\|error" | head`
Expected: `moire/sub_oscillator.hpp` not found。

- [ ] **Step 4: SubOscillator を実装（Green）**

`dsp/include/moire/sub_oscillator.hpp` を新規作成:

```cpp
#pragma once

#include <cmath>
#include <numbers>

namespace moire {

// 専用サブオシレータ。位相アキュムレータ式。0=Sine, 1=Square。
class SubOscillator {
 public:
  void setSampleRate(double sr) noexcept { sample_rate_ = sr > 0.0 ? sr : 48000.0; }
  void setFrequency(double hz) noexcept { freq_hz_ = hz; }
  void setWaveform(int wf) noexcept { waveform_ = wf; }  // 0=Sine, 1=Square
  void reset() noexcept { phase_ = 0.0; }

  float tick() noexcept {
    const float out = (waveform_ == 1)
        ? (phase_ < 0.5 ? 1.0f : -1.0f)
        : static_cast<float>(std::sin(2.0 * std::numbers::pi * phase_));
    phase_ += freq_hz_ / sample_rate_;
    if (phase_ >= 1.0) phase_ -= 1.0;
    return out;
  }

 private:
  double sample_rate_ = 48000.0;
  double freq_hz_ = 0.0;
  int waveform_ = 0;
  double phase_ = 0.0;
};

}  // namespace moire
```

- [ ] **Step 5: テストが通ることを確認（Green）**

Run: `mise run test 2>&1 | tail -4`
Expected: 全テスト PASS。

- [ ] **Step 6: コミット**

```bash
git -C <worktree> add dsp/include/moire/sub_oscillator.hpp dsp/tests/test_sub_oscillator.cpp dsp/tests/CMakeLists.txt
git -C <worktree> ai-commit
```

---

## Task 3: Synth に osc3 / noise / sub を追加し render に合算

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Test: `dsp/tests/test_synth.cpp`

このタスクでは osc3 は **base warp/sync**（osc2 と同形）を使う。mod 対象化は Task 4。

- [ ] **Step 1: 失敗する統合テストを書く（Red）**

`dsp/tests/test_synth.cpp` 末尾に追記:

```cpp
TEST_CASE("Synth: osc3 enabled changes output") {
  auto render = [](bool osc3) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc3Enabled(osc3);
    synth.setOsc3Level(1.0);
    synth.setOsc3Detune(7.0);
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto off = render(false);
  const auto on = render(true);
  double diff = 0.0;
  for (std::size_t i = 0; i < off.size(); ++i) diff += std::abs(off[i] - on[i]);
  CHECK(diff > 1e-3);
}

TEST_CASE("Synth: noise level changes output") {
  auto render = [](double noise) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setNoiseLevel(noise);
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto dry = render(0.0);
  const auto noisy = render(0.5);
  double diff = 0.0;
  for (std::size_t i = 0; i < dry.size(); ++i) diff += std::abs(dry[i] - noisy[i]);
  CHECK(diff > 1e-3);
}

TEST_CASE("Synth: sub level changes output") {
  auto render = [](double sub) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setSubLevel(sub);
    synth.setSubWaveform(0);  // Sine
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto dry = render(0.0);
  const auto withSub = render(0.6);
  double diff = 0.0;
  for (std::size_t i = 0; i < dry.size(); ++i) diff += std::abs(dry[i] - withSub[i]);
  CHECK(diff > 1e-3);
}

TEST_CASE("Synth: all generators render finite non-silent audio") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.setOsc2Enabled(true); synth.setOsc2Level(0.5);
  synth.setOsc3Enabled(true); synth.setOsc3Level(0.5); synth.setOsc3Detune(12.0);
  synth.setNoiseLevel(0.2);
  synth.setSubLevel(0.5); synth.setSubWaveform(1);
  synth.noteOn(45, 110);
  const std::size_t n = 96000;
  std::vector<float> l(n), r(n);
  synth.renderFrames(static_cast<std::uint32_t>(n), l.data(), r.data());
  double energy = 0.0;
  for (std::size_t i = 0; i < n; ++i) { CHECK(std::isfinite(l[i])); energy += l[i] * l[i]; }
  CHECK(energy > 0.0);
}
```

`kFrameSize` の正確なシンボルを確認すること（`grep -rn "kFrameSize" dsp/include`）。既存の test_synth で wavetable をロードしている TEST_CASE があればその書き方（`generate_sine_table(...)` の引数）に合わせる。引数が異なる場合はその形に直す（報告する）。

- [ ] **Step 2: テストが失敗（ビルドエラー）することを確認**

Run: `mise run test 2>&1 | grep -i "setOsc3\|setNoiseLevel\|setSubLevel\|error" | head`
Expected: 未宣言メソッドのコンパイルエラー。

- [ ] **Step 3: synth.hpp に include / VoiceSlot メンバ / atomic / setter を追加**

`dsp/include/moire/synth.hpp` の `#include "moire/wavetable_voice.hpp"` の直後に追加:

```cpp
#include "moire/noise_source.hpp"
#include "moire/sub_oscillator.hpp"
```

`struct VoiceSlot {` 内、`WavetableVoice voice2;  // Osc 2` の直後に追加:

```cpp
    WavetableVoice voice3;  // Osc 3
    NoiseSource noise;
    SubOscillator sub;
```

`std::atomic<double> fm_amount_{0.0};`（synth.hpp:214 付近）の直後に追加:

```cpp
  std::atomic<bool> osc3_enabled_{false};
  std::atomic<double> osc3_detune_semitones_{0.0};
  std::atomic<double> osc3_level_{0.0};
  std::atomic<double> osc3_warp_{0.0};
  std::atomic<double> osc3_sync_{0.0};
  std::atomic<double> noise_level_{0.0};
  std::atomic<double> sub_level_{0.0};
  std::atomic<int> sub_waveform_{0};
```

public setter 宣言を `void setOsc2Sync(double sync) noexcept;` の近く（osc2 setter 群の直後）に追加:

```cpp
  void setOsc3Enabled(bool enabled) noexcept;
  void setOsc3Detune(double semitones) noexcept;
  void setOsc3Level(double level) noexcept;
  void setOsc3Warp(double warp) noexcept;
  void setOsc3Sync(double sync) noexcept;
  void setOsc3FramePosition(double position) noexcept;
  void setNoiseLevel(double level) noexcept;
  void setSubLevel(double level) noexcept;
  void setSubWaveform(int waveform) noexcept;  // 0=Sine, 1=Square
```

- [ ] **Step 4: synth.cpp の init / loadWavetable / noteOn を更新**

`Synth::Synth()`（synth.cpp:115）の voices_ ループを、noise シードと voice3/sub のサンプルレート設定を含む形に置き換える。現在の:
```cpp
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
    slot.voice2.setSampleRate(sample_rate_);
    slot.envelope.setSampleRate(sample_rate_);
    slot.filter_env.setSampleRate(sample_rate_);
    slot.filter.setSampleRate(sample_rate_);
  }
```
を次に置き換える:
```cpp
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
```

`Synth::setSampleRate`（synth.cpp:132）の voices_ ループに、`slot.voice2.setSampleRate(sample_rate_);` の直後 2 行を追加:
```cpp
    slot.voice3.setSampleRate(sample_rate_);
    slot.sub.setSampleRate(sample_rate_);
```

`Synth::loadWavetable`（synth.cpp:143）の voices_ ループの `slot.voice2.setFramePosition(0.0);` の直後に追加:
```cpp
    slot.voice3.setFramePosition(0.0);
```

`Synth::noteOn` の新規 voice 確保ループ（synth.cpp:480 付近、`slot.voice2.setFrequency(hz);` の直後）に追加:
```cpp
    slot.voice3.setFrequency(hz);
    slot.sub.setSampleRate(sample_rate_);
    slot.sub.setWaveform(sub_waveform_.load(std::memory_order_relaxed));
    slot.sub.setFrequency(hz * 0.5);
    slot.sub.reset();
```

- [ ] **Step 5: synth.cpp に setter 実装を追加**

`Synth::setOsc2Sync` 実装（synth.cpp:199-203）の直後に追加:

```cpp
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
```

- [ ] **Step 6: render の block-setup で osc3/noise/sub の base 値を読む**

`dsp/src/synth.cpp` の base 値読み込み群（`const double base_osc1_sync = ...;` 周辺、synth.cpp:533 付近）に続けて追加（`osc2_pitch_factor_base` 算出, synth.cpp:547 の直後がよい）:

```cpp
  const bool osc3_enabled = osc3_enabled_.load(std::memory_order_relaxed);
  const double osc3_level = osc3_level_.load(std::memory_order_relaxed);
  const double base_osc3_warp = osc3_warp_.load(std::memory_order_relaxed);
  const double base_osc3_sync = osc3_sync_.load(std::memory_order_relaxed);
  const double osc3_detune = osc3_detune_semitones_.load(std::memory_order_relaxed);
  const double osc3_pitch_factor_base = std::pow(2.0, osc3_detune / 12.0);
  const double noise_level = noise_level_.load(std::memory_order_relaxed);
  const double sub_level = sub_level_.load(std::memory_order_relaxed);
```

- [ ] **Step 7: DerivedMods と derive に osc3_pitch_factor を追加**

`struct DerivedMods` に、`double osc2_pitch_factor;` の直後に追加:
```cpp
    double osc3_pitch_factor;
```
`derive` ラムダの return 集約初期化（synth.cpp:621）で、`lfo_pitch_factor * osc2_pitch_factor_base,` の直後に追加:
```cpp
        lfo_pitch_factor * osc3_pitch_factor_base,
```
（フィールド順と初期化順が一致していることを確認する。）

- [ ] **Step 8: voice ループの mixed に osc3/noise/sub を加算**

`dsp/src/synth.cpp` の voice ループ内、osc2 加算ブロック（synth.cpp:729-732）の直後、`const float raw = mixed * ...` の直前に追加:

```cpp
      if (osc3_enabled) {
        const float sample3 = slot.voice3.processSample(store_, m.osc3_pitch_factor,
                                                         m.frame_pos_offset, base_osc3_warp,
                                                         base_osc3_sync);
        mixed += sample3 * static_cast<float>(osc3_level);
      }
      if (noise_level > 0.0) {
        mixed += slot.noise.tick() * static_cast<float>(noise_level);
      }
      mixed += slot.sub.tick() * static_cast<float>(sub_level);
```

- [ ] **Step 9: テストが通ることを確認（Green）**

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS。

- [ ] **Step 10: コミット**

```bash
git -C <worktree> add dsp/include/moire/synth.hpp dsp/src/synth.cpp dsp/tests/test_synth.cpp
git -C <worktree> ai-commit
```

---

## Task 4: mod 宛先 Osc3Warp / Osc3Sync を追加

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Test: `dsp/tests/test_synth.cpp`

`apply_mod_destination` にアキュムレータ2つを足し、4箇所の呼び出し・accumulator 宣言・vel 配列・per-voice 経路・DerivedMods・derive・osc3 processSample を更新する。

- [ ] **Step 1: 失敗するテストを書く（Red）**

`dsp/tests/test_synth.cpp` 末尾に追記:

```cpp
TEST_CASE("Synth: mod slot Lfo->Osc3Warp modulates output") {
  auto render = [](bool route) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc3Enabled(true); synth.setOsc3Level(1.0);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);  // unipolar
    if (route) synth.setModSlot(0, 1, 10, 0.8);  // Lfo -> Osc3Warp
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto noMod = render(false);
  const auto warpMod = render(true);
  double diff = 0.0;
  for (std::size_t i = 0; i < noMod.size(); ++i) diff += std::abs(noMod[i] - warpMod[i]);
  CHECK(diff > 1e-3);
}

TEST_CASE("Synth: mod slot Lfo->Osc3Sync modulates output") {
  auto render = [](bool route) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    auto sine = moire::generate_sine_table(moire::kFrameSize);
    synth.loadWavetable(sine, 1);
    synth.setOsc3Enabled(true); synth.setOsc3Level(1.0);
    synth.setLfoRate(5.0);
    synth.setLfoPolarity(1);
    if (route) synth.setModSlot(0, 1, 11, 0.8);  // Lfo -> Osc3Sync
    synth.noteOn(57, 100);
    std::vector<float> l(2048), r(2048);
    synth.renderFrames(2048, l.data(), r.data());
    return l;
  };
  const auto noMod = render(false);
  const auto syncMod = render(true);
  double diff = 0.0;
  for (std::size_t i = 0; i < noMod.size(); ++i) diff += std::abs(noMod[i] - syncMod[i]);
  CHECK(diff > 1e-3);
}
```

`setModSlot` の正確なシグネチャを確認すること（`grep -n "setModSlot" dsp/include/moire/synth.hpp`）。既存の `Synth: mod slot Lfo->OscWarp` テストの呼び出し形に合わせる（引数の並び・型）。異なれば合わせる（報告）。

- [ ] **Step 2: テストが失敗することを確認（Red）**

Run: `mise run test 2>&1 | grep -i "Osc3Warp\|Osc3Sync\|FAILED\|assertion" | head`
Expected: FAIL（宛先 10/11 が無効で diff が出ない）。

- [ ] **Step 3: enum に宛先を追加**

`dsp/include/moire/synth.hpp` の `LfoDestination` enum（synth.hpp:66）の `FmAmount = 9` の直後に追加（`}` の前、`9` の行末カンマを補う）:

```cpp
    FmAmount = 9,
    Osc3Warp = 10,
    Osc3Sync = 11
```

- [ ] **Step 4: apply_mod_destination にアキュムレータと case を追加**

`dsp/src/synth.cpp` の `apply_mod_destination`（synth.cpp:24）の引数リスト末尾 `double& sync_mod, double& fm_mod` を次に変更:
```cpp
                                  double& sync_mod, double& fm_mod,
                                  double& osc3_warp_mod, double& osc3_sync_mod) noexcept {
```
switch の `case 9: fm_mod += mod; break;` の直後に追加:
```cpp
    case 10: osc3_warp_mod += mod; break;
    case 11: osc3_sync_mod += mod; break;
```

- [ ] **Step 5: per-sample アキュムレータ宣言を追加**

`dsp/src/synth.cpp` の per-sample アキュムレータ（synth.cpp:641-649、`double fm_mod = 0.0;` の行）の直後に追加:
```cpp
    double osc3_warp_mod = 0.0;
    double osc3_sync_mod = 0.0;
```

- [ ] **Step 6: velocity 配列を追加**

`dsp/src/synth.cpp` の vel 配列宣言（synth.cpp:587-589）の `std::array<double, kNumVoices> vel_drive{}, vel_warp{}, vel_sync{}, vel_fm{};` の直後に追加:
```cpp
  std::array<double, kNumVoices> vel_osc3_warp{}, vel_osc3_sync{};
```

- [ ] **Step 7: DerivedMods と derive を更新**

`struct DerivedMods` の `double modulated_fm;` の直後に追加:
```cpp
    double modulated_osc3_warp;
    double modulated_osc3_sync;
```
`derive` ラムダの引数 `double fm` の後に2引数を追加:
```cpp
  auto derive = [&](double pitch_semi, double cutoff_oct, double vol, double frame_off, float pan_sh,
                    double drive, double warp, double sync, double fm,
                    double osc3_warp, double osc3_sync) -> DerivedMods {
```
return 集約初期化の `std::clamp(base_fm + fm, 0.0, 1.0),` の直後（`frame_off,` の前）に追加:
```cpp
        std::clamp(base_osc3_warp + osc3_warp, -1.0, 1.0),
        std::clamp(base_osc3_sync + osc3_sync, 0.0, 1.0),
```
（DerivedMods のフィールド順は `modulated_fm` の直後に osc3 warp/sync、その後 `frame_pos_offset`, `pan_shift`。初期化順を一致させる。）

- [ ] **Step 8: 4箇所の apply_mod_destination 呼び出しに新引数を渡す**

各呼び出しの末尾引数に対応する osc3 アキュムレータを2つ追加する。

(a) velocity 経路（synth.cpp:598-600）: 末尾 `vel_sync[v], vel_fm[v]);` を `vel_sync[v], vel_fm[v], vel_osc3_warp[v], vel_osc3_sync[v]);` に変更。

(b) 単一 LFO dest（synth.cpp:651-653）: 末尾 `sync_mod, fm_mod);` を `sync_mod, fm_mod, osc3_warp_mod, osc3_sync_mod);` に変更。

(c) LFO/LFO2 スロット経路（synth.cpp:663 付近、`apply_mod_destination(mod_dst[s], sv, ...` の呼び出し）: 末尾の `sync_mod, fm_mod)` を `sync_mod, fm_mod, osc3_warp_mod, osc3_sync_mod)` に変更。

(d) envelope スロット経路（synth.cpp:704 付近、per-voice 内 `apply_mod_destination(mod_dst[s], sval, ...` で `a_*` を渡す呼び出し）: 末尾の `a_sync, a_fm)` を `a_sync, a_fm, a_osc3_warp, a_osc3_sync)` に変更。

- [ ] **Step 9: derive 呼び出しと per-voice アキュムレータを更新**

`dsp/src/synth.cpp` には derive 呼び出しが2箇所ある。

(i) LFO 経路の `const DerivedMods shared = derive(pitch_semitones_mod, cutoff_octaves_mod, vol_mod, frame_pos_offset, pan_shift, drive_mod, warp_mod, sync_mod, fm_mod);`（synth.cpp:668 付近）の末尾 `fm_mod);` を `fm_mod, osc3_warp_mod, osc3_sync_mod);` に変更。

(ii) per-voice 経路（has_pervoice ブロック、synth.cpp:674 付近）の `a_*` 宣言群に2つ追加。`double a_fm = fm_mod + vel_fm[v];` の直後に:
```cpp
        double a_osc3_warp = osc3_warp_mod + vel_osc3_warp[v];
        double a_osc3_sync = osc3_sync_mod + vel_osc3_sync[v];
```
そして per-voice の derive 呼び出し `m = derive(a_pitch, a_cutoff, a_vol, a_frame, a_pan, a_drive, a_warp, a_sync, a_fm);`（synth.cpp:696 付近）の末尾 `a_fm);` を `a_fm, a_osc3_warp, a_osc3_sync);` に変更。

- [ ] **Step 10: osc3 processSample を変調済み warp/sync に切替**

Task 3 Step 8 で追加した osc3 加算ブロックの `base_osc3_warp, base_osc3_sync` を `m.modulated_osc3_warp, m.modulated_osc3_sync` に変更:
```cpp
      if (osc3_enabled) {
        const float sample3 = slot.voice3.processSample(store_, m.osc3_pitch_factor,
                                                         m.frame_pos_offset,
                                                         m.modulated_osc3_warp,
                                                         m.modulated_osc3_sync);
        mixed += sample3 * static_cast<float>(osc3_level);
      }
```

- [ ] **Step 11: テストが通ることを確認（Green）**

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS（既存テストも含め回帰なし）。

- [ ] **Step 12: コミット**

```bash
git -C <worktree> add dsp/include/moire/synth.hpp dsp/src/synth.cpp dsp/tests/test_synth.cpp
git -C <worktree> ai-commit
```

---

## Task 5: ObjC++ ブリッジ

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`

- [ ] **Step 1: ヘッダに宣言を追加**

`ios/Moire/Bridging/MoireDSPKernel.h` の `- (void)setOsc2Sync:(double)sync ...;` 宣言の直後に追加（既存 osc2 系の NS_SWIFT_NAME 規約に合わせる。osc2 の宣言を確認して同形にする）:

```objc
- (void)setOsc3Enabled:(BOOL)enabled NS_SWIFT_NAME(setOsc3Enabled(_:));
- (void)setOsc3Detune:(double)semitones NS_SWIFT_NAME(setOsc3Detune(_:));
- (void)setOsc3Level:(double)level NS_SWIFT_NAME(setOsc3Level(_:));
- (void)setOsc3Warp:(double)warp NS_SWIFT_NAME(setOsc3Warp(_:));
- (void)setOsc3Sync:(double)sync NS_SWIFT_NAME(setOsc3Sync(_:));
- (void)setOsc3FramePosition:(double)position NS_SWIFT_NAME(setOsc3FramePosition(_:));
- (void)setNoiseLevel:(double)level NS_SWIFT_NAME(setNoiseLevel(_:));
- (void)setSubLevel:(double)level NS_SWIFT_NAME(setSubLevel(_:));
- (void)setSubWaveform:(int)waveform NS_SWIFT_NAME(setSubWaveform(_:));
```

- [ ] **Step 2: 実装を追加**

`ios/Moire/Bridging/MoireDSPKernel.mm` の `- (void)setOsc2Sync:(double)sync { _synth->setOsc2Sync(sync); }` の直後に追加:

```objc
- (void)setOsc3Enabled:(BOOL)enabled { _synth->setOsc3Enabled(enabled); }
- (void)setOsc3Detune:(double)semitones { _synth->setOsc3Detune(semitones); }
- (void)setOsc3Level:(double)level { _synth->setOsc3Level(level); }
- (void)setOsc3Warp:(double)warp { _synth->setOsc3Warp(warp); }
- (void)setOsc3Sync:(double)sync { _synth->setOsc3Sync(sync); }
- (void)setOsc3FramePosition:(double)position { _synth->setOsc3FramePosition(position); }
- (void)setNoiseLevel:(double)level { _synth->setNoiseLevel(level); }
- (void)setSubLevel:(double)level { _synth->setSubLevel(level); }
- (void)setSubWaveform:(int)waveform { _synth->setSubWaveform(waveform); }
```

- [ ] **Step 3: ビルド確認**

```
mise run ios-gen
xcodebuild build -project ios/Moire.xcodeproj -scheme Moire -destination 'platform=iOS Simulator,name=iPad Pro 13-inch (M5)' | xcbeautify --quiet --disable-colored-output
```
（worktree 内で `mise run ios-gen` を実行。）Expected: BUILD SUCCEEDED。

- [ ] **Step 4: コミット**

```bash
git -C <worktree> add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm
git -C <worktree> ai-commit
```

---

## Task 6: AudioEngine ラッパ

**Files:**
- Modify: `ios/Moire/AudioEngine.swift`

- [ ] **Step 1: ラッパメソッドを追加**

`ios/Moire/AudioEngine.swift` の osc2 ラッパ群の近く（`func setOsc2Sync(_ sync: Double) { kernel.setOsc2Sync(sync) }` の直後など。実ファイルの osc2 ラッパの記法を確認して同形にする）に追加:

```swift
    func setOsc3Enabled(_ enabled: Bool) { kernel.setOsc3Enabled(enabled) }
    func setOsc3Detune(_ semitones: Double) { kernel.setOsc3Detune(semitones) }
    func setOsc3Level(_ level: Double) { kernel.setOsc3Level(level) }
    func setOsc3Warp(_ warp: Double) { kernel.setOsc3Warp(warp) }
    func setOsc3Sync(_ sync: Double) { kernel.setOsc3Sync(sync) }
    func setOsc3FramePosition(_ position: Double) { kernel.setOsc3FramePosition(position) }
    func setNoiseLevel(_ level: Double) { kernel.setNoiseLevel(level) }
    func setSubLevel(_ level: Double) { kernel.setSubLevel(level) }
    func setSubWaveform(_ waveform: Int) { kernel.setSubWaveform(Int32(waveform)) }
```

`setSubWaveform` の bridge 引数型が `int` なので `Int32(waveform)` に変換する（他の `Int` 引数 setter の記法に合わせる。bridge が `int` の場合 `Int32` ラップが必要）。

- [ ] **Step 2: ビルド確認**

```
mise run ios-gen
xcodebuild build -project ios/Moire.xcodeproj -scheme Moire -destination 'platform=iOS Simulator,name=iPad Pro 13-inch (M5)' | xcbeautify --quiet --disable-colored-output
```
Expected: BUILD SUCCEEDED。

- [ ] **Step 3: コミット**

```bash
git -C <worktree> add ios/Moire/AudioEngine.swift
git -C <worktree> ai-commit
```

---

## Task 7: OscillatorPanel UI + バインディング配線

**Files:**
- Modify: `ios/Moire/OscillatorPanel.swift`
- Modify: `ios/Moire/SynthPanel.swift`
- Modify: `ios/Moire/ContentView.swift`

`oscillatorRow` を osc3 に流用し、最下部の FM 行を Noise/Sub/FM 帯に拡張する。バインディングは ContentView → SynthPanel → OscillatorPanel（**呼び出し2箇所**: SynthPanel:185 と :287）。

- [ ] **Step 1: OscillatorPanel に @Binding を追加**

`ios/Moire/OscillatorPanel.swift` の `@Binding var fmAmount: Double` の直後に追加:

```swift
    @Binding var osc3Enabled: Bool
    @Binding var osc3Detune: Double
    @Binding var osc3Level: Double
    @Binding var osc3FramePosition: Double
    @Binding var osc3Warp: Double
    @Binding var osc3Sync: Double
    @Binding var noiseLevel: Double
    @Binding var subLevel: Double
    @Binding var subWaveform: Int
```

- [ ] **Step 2: Osc 3 行を追加**

`ios/Moire/OscillatorPanel.swift` の Osc 2 行の後の `Divider()`（FM 行の前）と FM 行の間に、Osc 3 行 + Divider を挿入する。具体的には、`oscillatorRow(title: "Osc 2", ...)` の `.opacity(...)` 修飾の後の `Divider()` の直後に追加:

```swift
            oscillatorRow(
                title: "Osc 3",
                enabled: $osc3Enabled,
                detune: $osc3Detune,
                level: $osc3Level,
                frame: $osc3FramePosition,
                warp: $osc3Warp,
                sync: $osc3Sync,
                isToggleVisible: true
            )
            .opacity(osc3Enabled ? 1.0 : 0.55)

            Divider()
```

- [ ] **Step 3: FM 行を Noise / Sub / FM 帯に拡張**

`ios/Moire/OscillatorPanel.swift` の既存 FM 行（`HStack { Text("FM 2→1") ... KnobControl(title: "FM", ...) }`）を次の HStack に置き換える:

```swift
            HStack(spacing: 8) {
                KnobControl(title: "Noise", value: $noiseLevel, range: 0.0...1.0, defaultValue: 0.0, size: 58) {
                    String(format: "%.0f%%", $0 * 100.0)
                }
                KnobControl(title: "Sub", value: $subLevel, range: 0.0...1.0, defaultValue: 0.0, size: 58) {
                    String(format: "%.0f%%", $0 * 100.0)
                }
                VStack(spacing: 4) {
                    Text("Sub Wave").font(.caption2).foregroundStyle(.secondary)
                    Picker("Sub Wave", selection: $subWaveform) {
                        Text("Sine").tag(0)
                        Text("Sqr").tag(1)
                    }
                    .labelsHidden()
                    .pickerStyle(.segmented)
                    .controlSize(.small)
                }
                KnobControl(title: "FM 2→1", value: $fmAmount, range: 0.0...1.0, defaultValue: 0.0, size: 58) {
                    String(format: "%.0f%%", $0 * 100.0)
                }
            }
```

- [ ] **Step 4: onChange を追加**

`ios/Moire/OscillatorPanel.swift` の `.onChange(of: fmAmount) { _, v in engine.setFmAmount(v) }` の直後に追加:

```swift
        .onChange(of: osc3Enabled) { _, v in engine.setOsc3Enabled(v) }
        .onChange(of: osc3Detune) { _, v in engine.setOsc3Detune(v) }
        .onChange(of: osc3Level) { _, v in engine.setOsc3Level(v) }
        .onChange(of: osc3FramePosition) { _, v in engine.setOsc3FramePosition(v) }
        .onChange(of: osc3Warp) { _, v in engine.setOsc3Warp(v) }
        .onChange(of: osc3Sync) { _, v in engine.setOsc3Sync(v) }
        .onChange(of: noiseLevel) { _, v in engine.setNoiseLevel(v) }
        .onChange(of: subLevel) { _, v in engine.setSubLevel(v) }
        .onChange(of: subWaveform) { _, v in engine.setSubWaveform(v) }
```

- [ ] **Step 5: ContentView に @State を追加**

`ios/Moire/ContentView.swift` の osc2 state 群（`@State private var osc2Sync: Double = 0.0` の直後）に追加:

```swift
    @State private var osc3Enabled: Bool = false
    @State private var osc3Detune: Double = 0.0
    @State private var osc3Level: Double = 0.0
    @State private var osc3FramePosition: Double = 0.0
    @State private var osc3Warp: Double = 0.0
    @State private var osc3Sync: Double = 0.0
    @State private var noiseLevel: Double = 0.0
    @State private var subLevel: Double = 0.0
    @State private var subWaveform: Int = 0
```

- [ ] **Step 6: SynthPanel に @Binding を追加し OscillatorPanel 呼び出し2箇所へ渡す**

`ios/Moire/SynthPanel.swift` の osc2 系 `@Binding`（`@Binding var osc2Sync: Double` 付近）の直後に、Step 1 と同じ9つの `@Binding` を追加。

SynthPanel 内の OscillatorPanel 呼び出し **2箇所**（SynthPanel:185 と :287）それぞれに、既存の `fmAmount: $fmAmount,` 引数の直後に追加:

```swift
                osc3Enabled: $osc3Enabled,
                osc3Detune: $osc3Detune,
                osc3Level: $osc3Level,
                osc3FramePosition: $osc3FramePosition,
                osc3Warp: $osc3Warp,
                osc3Sync: $osc3Sync,
                noiseLevel: $noiseLevel,
                subLevel: $subLevel,
                subWaveform: $subWaveform,
```
（各呼び出しのインデント/カンマ様式に合わせる。`grep -n "OscillatorPanel(" ios/Moire/SynthPanel.swift` で両方を確認し、両方に同じ引数を渡す。`fmAmount` を渡している箇所が起点。）

- [ ] **Step 7: ContentView から SynthPanel への受け渡しを追加**

`ios/Moire/ContentView.swift` の SynthPanel（または該当子ビュー）呼び出しで、osc2 系の引数（例 `osc2Sync: $osc2Sync,`）の近くに、9つの `osc3*/noiseLevel/subLevel/subWaveform` バインディングを追加する。`grep -n "osc2Sync: \$osc2Sync" ios/Moire/ContentView.swift` で受け渡し箇所を特定し、その並びに追加する。

- [ ] **Step 8: ビルド確認**

```
mise run ios-gen
xcodebuild build -project ios/Moire.xcodeproj -scheme Moire -destination 'platform=iOS Simulator,name=iPad Pro 13-inch (M5)' | xcbeautify --quiet --disable-colored-output
```
Expected: BUILD SUCCEEDED。バインディング受け渡し漏れは型エラーで顕在化するので、該当箇所に引数を補う（OscillatorPanel/SynthPanel の全呼び出し・preview を含む）。preview が OscillatorPanel/SynthPanel を構築している場合は `.constant(...)` で9引数を補う。

- [ ] **Step 9: コミット**

```bash
git -C <worktree> add ios/Moire/OscillatorPanel.swift ios/Moire/SynthPanel.swift ios/Moire/ContentView.swift
git -C <worktree> ai-commit
```

---

## Task 8: WUB パッチに Sub と Noise を加える

**Files:**
- Modify: `ios/Moire/ContentView.swift`

- [ ] **Step 1: applyWubPreset に sub/noise を追加**

`ios/Moire/ContentView.swift` の `applyWubPreset()` 内、ディストーション設定（`distortionMode = 2; ...` 付近）の直前に、土台を厚くする設定を追加:

```swift
        // 土台の底上げ: 控えめな Sine サブ (-1oct) とホワイトノイズを足す。値は試聴で調整。
        subWaveform = 0; engine.setSubWaveform(0)  // Sine
        subLevel = 0.5; engine.setSubLevel(0.5)
        noiseLevel = 0.06; engine.setNoiseLevel(0.06)
        // osc3 は既定 off のまま (osc2 を FM ソースに使う現構成を尊重)。
        osc3Enabled = false; engine.setOsc3Enabled(false)
```

- [ ] **Step 2: ビルド + 全テスト確認**

```
mise run test
mise run ios-gen
xcodebuild test -project ios/Moire.xcodeproj -scheme Moire -destination 'platform=iOS Simulator,name=iPad Pro 13-inch (M5)' | xcbeautify --quiet --disable-colored-output
```
Expected: DSP ctest 全 PASS、iOS テスト全 PASS。

- [ ] **Step 3: コミット**

```bash
git -C <worktree> add ios/Moire/ContentView.swift
git -C <worktree> ai-commit
```

---

## 完了基準
- DSP: NoiseSource/SubOscillator が単体テストで担保。osc3/noise/sub が render に合算され、osc3 warp/sync が mod 対象（Osc3Warp/Osc3Sync）として効く。統合テスト green。
- iOS: OscillatorPanel に Osc3 行 + Noise/Sub/FM 帯が表示され、各パラメータが engine へ反映。ビルド成功。
- WUB パッチが Sub/Noise を有効化。
- `mise run test` と iOS テストが全 PASS。

## マージ時の追加作業（プラン範囲外）
- `CHANGE.md` に本機能のサマリを追記（MEMORY: changelog-on-merge）。
