# M5d Unison Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 1 つの `noteOn` に対して N voice のユニゾンクラスタを割り当てる。各 voice にデチューンを与え、cluster_gain で出力を整える。kNumVoices を 24 に増やし、`Synth::renderFrames` 出力に tanh ソフトクリッパーを通す。エンベロープの pending を atomic enum に集約して同一ブロック内 noteOff/noteOn の race を「後勝ち」で解決し、sustain 中のスライダー変更を live で反映する。

**Architecture:** `VoiceSlot` に `cluster_id` と `cluster_gain` を追加し、`Synth::noteOn` で N voice を一括 publish する。`renderFrames` 内で voice 出力に `env_level * cluster_gain` を掛けてからサミング、最後に `soft_clip(sum)` を通す。Envelope は `std::atomic<Pending>` 1 つに集約し、`tick()` 先頭で `exchange(None)` する。

**Tech Stack:** C++20 / CMake / Ninja / doctest、`std::atomic` (RT-safe)、`std::tanh`、SwiftUI、Obj-C++ ブリッジ。

**Resolved Open Questions (from skeleton):**
- **Q1 (Envelope race):** `std::atomic<Pending>` enum で集約、後勝ち
- **Q2 (Cluster):** `VoiceSlot` に `cluster_id` + `cluster_gain` を追加
- **Q3 (kNumVoices):** 24
- **Q4 (Soft clipper):** `dsp/include/moire/soft_clip.hpp` に切り出して `Synth::renderFrames` の出力直前で適用
- **Q5 (Pan):** AudioEngine が mono のため M5d はデチューンのみ。pan は M5e 以降

---

## Task 1: Envelope を Pending enum + 後勝ち + sustain live-read に書き換え

**Files:**
- Modify: `dsp/include/moire/envelope.hpp`
- Modify: `dsp/src/envelope.cpp`
- Modify: `dsp/tests/test_envelope.cpp`

このタスクは Tidy First で「structural」「behavioral」の 2 コミットに分ける。

### 1a (Structural): `note_on_pending_` + `note_off_pending_` を `std::atomic<Pending>` 1 つに置き換え

- [ ] **Step 1: `envelope.hpp` を編集**

`enum class Stage` の直下に enum を追加:

```cpp
enum class Pending : std::uint8_t { None = 0, NoteOn = 1, NoteOff = 2 };
```

private セクションの 2 つの `std::atomic<bool>` を 1 行に置き換え:

```cpp
// UI → RT 一方向コマンド。後勝ちセマンティクス: store() で前のイベントを上書きする。
std::atomic<Pending> pending_{Pending::None};
```

`#include <cstdint>` を追加。

- [ ] **Step 2: `envelope.cpp` を編集**

`noteOn` / `noteOff` を書き換え:

```cpp
void Envelope::noteOn() noexcept {
  pending_.store(Pending::NoteOn, std::memory_order_relaxed);
}

void Envelope::noteOff() noexcept {
  pending_.store(Pending::NoteOff, std::memory_order_relaxed);
}
```

`tick()` の冒頭 2 つの if ブロックを置き換え:

```cpp
const Pending event = pending_.exchange(Pending::None, std::memory_order_relaxed);
if (event == Pending::NoteOn) {
  stage_ = Stage::Attack;
  level_ = 0.0;
  const double attack_sec = attack_sec_.load(std::memory_order_relaxed);
  attack_slope_ = 1.0 / (attack_sec * sample_rate_);
} else if (event == Pending::NoteOff) {
  if (stage_ != Stage::Idle) {
    stage_ = Stage::Release;
    const double release_sec = release_sec_.load(std::memory_order_relaxed);
    release_slope_ = level_ / (release_sec * sample_rate_);
  }
}
```

- [ ] **Step 3: 既存テストを実行して全 green を確認**

Run: `mise run test:dsp`
Expected: 既存の envelope テスト 5 件すべて PASS（noteOn→Sustain、noteOff→Release、retrigger、noteOff during attack、default idle）。

- [ ] **Step 4: Structural commit**

```bash
git add dsp/include/moire/envelope.hpp dsp/src/envelope.cpp
git ai-commit
```

Commit message hint: structural — replace dual pending bools with atomic Pending enum.

### 1b (Behavioral): 後勝ちセマンティクスと Sustain live-read

- [ ] **Step 5: 後勝ちを検証するテストを追加**

`dsp/tests/test_envelope.cpp` の末尾に追加:

```cpp
TEST_CASE("latest event wins when noteOff then noteOn in same block") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.001);
  env.setReleaseSeconds(0.001);

  env.noteOn();
  for (int i = 0; i < 200; ++i) env.tick();
  REQUIRE(env.stage() == moire::Envelope::Stage::Sustain);

  // 同一ブロック内で noteOff → noteOn を投げる。tick() 前に両方積む。
  env.noteOff();
  env.noteOn();  // 後勝ち: NoteOn のみ残る
  env.tick();
  CHECK(env.stage() == moire::Envelope::Stage::Attack);
}

TEST_CASE("latest event wins when noteOn then noteOff in same block") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.001);
  env.setReleaseSeconds(0.001);

  env.noteOn();
  for (int i = 0; i < 200; ++i) env.tick();

  env.noteOn();
  env.noteOff();  // 後勝ち: NoteOff のみ残る
  env.tick();
  CHECK(env.stage() == moire::Envelope::Stage::Release);
}
```

Run: `mise run test:dsp`
Expected: 新規 2 件 PASS（Step 1a で既に exchange ベースになっているので、新規テストは追加するだけで通る想定）。

- [ ] **Step 6: Sustain live-read を検証するテストを追加（Red）**

`test_envelope.cpp` 末尾に追加:

```cpp
TEST_CASE("sustain level changes while in Sustain stage are reflected live") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.001);
  env.setDecaySeconds(0.001);
  env.setSustainLevel(0.5);
  env.setReleaseSeconds(0.001);

  env.noteOn();
  for (int i = 0; i < 200; ++i) env.tick();
  REQUIRE(env.stage() == moire::Envelope::Stage::Sustain);
  CHECK(env.tick() == doctest::Approx(0.5).epsilon(1e-6));

  env.setSustainLevel(0.2);
  CHECK(env.tick() == doctest::Approx(0.2).epsilon(1e-6));
}
```

Run: `mise run test:dsp`
Expected: FAIL（現在の Sustain は `cached_sustain_` を返すため、0.5 のままになる）。

- [ ] **Step 7: `envelope.cpp` の Sustain ステージを live-read に変更**

`case Stage::Sustain:` を以下に置き換え:

```cpp
case Stage::Sustain:
  // sustain ステージ中はメインスレッドのスライダー変更を毎サンプル反映する
  cached_sustain_ = sustain_level_.load(std::memory_order_relaxed);
  level_ = cached_sustain_;
  break;
```

- [ ] **Step 8: 全テストを実行して green を確認**

Run: `mise run test:dsp`
Expected: 全テスト PASS（既存 5 件 + 新規 3 件 = 8 件）。

- [ ] **Step 9: Behavioral commit**

```bash
git add dsp/include/moire/envelope.hpp dsp/src/envelope.cpp dsp/tests/test_envelope.cpp
git ai-commit
```

Commit message hint: behavioral — apply last-wins semantics to envelope pending and live-read sustain during Sustain stage.

---

## Task 2: Synth の構造拡張（kNumVoices=24、cluster フィールド、forEachActiveByNote）

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

このタスクは Tidy First の structural のみ。既存テストが全 green のまま新フィールド / メソッドを追加する。

### 2a: kNumVoices を 24 に増量

- [ ] **Step 1: `synth.hpp` で定数を更新**

```cpp
static constexpr std::size_t kNumVoices = 24;
```

- [ ] **Step 2: 全 DSP テストが green であることを確認**

Run: `mise run test:dsp`
Expected: 全テスト PASS。既存テストが 8 voice にハードコードしていれば落ちる箇所が出る。落ちたテストは 25 voice 想定に書き換える（具体的には voice stealing 系のテストで 9 ノート流して 1 個盗ませているはず）。

- [ ] **Step 3: 25 voice まで割り当てた後で stealing が走るテストを追加**

`test_synth.cpp` 末尾に追加（既存の同種テストが kNumVoices に依存していれば、それを書き直しても可）:

```cpp
TEST_CASE("Synth steals oldest voice once all 24 voices are active") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  std::vector<float> table(2048, 0.0f);
  synth.loadWavetable(table, 1);

  for (int i = 0; i < 24; ++i) {
    synth.noteOn(40 + i, 100);
  }
  CHECK(synth.activeVoiceCount() == 24);

  synth.noteOn(80, 100);  // 25 個目: 最古を盗む
  CHECK(synth.activeVoiceCount() == 24);
}
```

Run: `mise run test:dsp`
Expected: 新規テスト PASS。

- [ ] **Step 4: Structural commit (kNumVoices bump)**

```bash
git add dsp/include/moire/synth.hpp dsp/tests/test_synth.cpp
git ai-commit
```

Commit message hint: structural — bump kNumVoices from 8 to 24 to accommodate unison clusters.

### 2b: `cluster_id` + `cluster_gain` を VoiceSlot に追加

- [ ] **Step 5: `synth.hpp` の `VoiceSlot` を拡張**

```cpp
struct VoiceSlot {
  WavetableVoice voice;
  Envelope envelope;
  std::atomic<bool> active{false};
  int midi_note = -1;        // main thread only。Release 中も保持。
  std::uint64_t start_tick = 0;
  std::uint32_t cluster_id = 0;  // 0 = no cluster (default / legacy mono path)
  float cluster_gain = 1.0f;     // 1/sqrt(N) を precompute。M5d 前は常に 1.0。
};
```

`Synth` クラス private に追加:

```cpp
std::uint32_t next_cluster_id_ = 1;  // main thread only
```

- [ ] **Step 6: 全テスト green 確認（フィールドはまだ参照されない）**

Run: `mise run test:dsp`
Expected: 全テスト PASS。

- [ ] **Step 7: Structural commit (cluster fields)**

```bash
git add dsp/include/moire/synth.hpp
git ai-commit
```

Commit message hint: structural — add cluster_id and cluster_gain fields to VoiceSlot.

### 2c: `forEachActiveByNote` を追加し、noteOff を経由させる

- [ ] **Step 8: `synth.hpp` に `forEachActiveByNote` を宣言・定義**

private に追加（template のためヘッダ内 inline）:

```cpp
template <typename F>
void forEachActiveByNote(int midi, F&& fn) noexcept {
  for (auto& slot : voices_) {
    if (slot.active.load(std::memory_order_acquire) && slot.midi_note == midi) {
      fn(slot);
    }
  }
}
```

- [ ] **Step 9: `synth.cpp` の `noteOff` を書き換え**

```cpp
void Synth::noteOff(int midi) noexcept {
  forEachActiveByNote(midi, [](VoiceSlot& slot) {
    slot.envelope.noteOff();
  });
}
```

- [ ] **Step 10: 全テスト green 確認**

Run: `mise run test:dsp`
Expected: 全テスト PASS。

- [ ] **Step 11: Structural commit (forEachActiveByNote)**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp
git ai-commit
```

Commit message hint: structural — introduce forEachActiveByNote template helper and route noteOff through it.

---

## Task 3: Unison パラメータの追加（count, detune cents）

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

- [ ] **Step 1: setter テストを追加（Red）**

`test_synth.cpp` 末尾に追加:

```cpp
TEST_CASE("Synth accepts unison count and detune setters") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setUnisonCount(5);
  synth.setUnisonDetuneCents(15.0);
  synth.setUnisonCount(0);   // 1 にクランプ
  synth.setUnisonCount(100); // kMaxUnison にクランプ
  synth.setUnisonDetuneCents(-50.0);  // 0 にクランプ
  synth.setUnisonDetuneCents(1000.0); // 100 にクランプ
  CHECK(synth.activeVoiceCount() == 0);
}
```

Run: `mise run test:dsp`
Expected: FAIL（setter が存在しない）。

- [ ] **Step 2: `synth.hpp` に定数と atomic と setter を追加**

`kNumVoices` の隣に:

```cpp
static constexpr std::size_t kMaxUnison = 7;  // SwiftUI スライダー範囲と合わせる
```

public メソッド追加:

```cpp
void setUnisonCount(int count) noexcept;
void setUnisonDetuneCents(double cents) noexcept;
```

private に atomic 追加:

```cpp
std::atomic<int> unison_count_{1};
std::atomic<double> unison_detune_cents_{0.0};
```

- [ ] **Step 3: `synth.cpp` に setter を実装**

`#include <algorithm>` が無ければ追加。

```cpp
void Synth::setUnisonCount(int count) noexcept {
  const int clamped = std::clamp(count, 1, static_cast<int>(kMaxUnison));
  unison_count_.store(clamped, std::memory_order_relaxed);
}

void Synth::setUnisonDetuneCents(double cents) noexcept {
  unison_detune_cents_.store(std::clamp(cents, 0.0, 100.0), std::memory_order_relaxed);
}
```

- [ ] **Step 4: 全テスト green 確認**

Run: `mise run test:dsp`
Expected: 全テスト PASS。

- [ ] **Step 5: Behavioral commit (unison params)**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Commit message hint: behavioral — add unison count and detune setters with clamping.

---

## Task 4: Unison クラスタの publish と per-voice gain

**Files:**
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### 4a: noteOn でクラスタを一括 publish

- [ ] **Step 1: クラスタ生成のテストを追加（Red）**

`test_synth.cpp` 末尾に追加:

```cpp
TEST_CASE("noteOn with unison count 3 activates 3 voices for one note") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  std::vector<float> table(2048, 0.0f);
  synth.loadWavetable(table, 1);
  synth.setUnisonCount(3);

  synth.noteOn(60, 100);
  CHECK(synth.activeVoiceCount() == 3);
}

TEST_CASE("noteOff releases all voices in a unison cluster") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setRelease(0.0001);
  std::vector<float> table(2048, 0.0f);
  synth.loadWavetable(table, 1);
  synth.setUnisonCount(5);

  synth.noteOn(72, 100);
  CHECK(synth.activeVoiceCount() == 5);

  synth.noteOff(72);
  std::vector<float> out(64);
  for (int i = 0; i < 100; ++i) {
    synth.renderFrames(64, out.data());
  }
  CHECK(synth.activeVoiceCount() == 0);
}
```

Run: `mise run test:dsp`
Expected: FAIL（unison=3 でも 1 voice しか活性化しない）。

- [ ] **Step 2: `synth.cpp` の `noteOn` を書き換え**

```cpp
void Synth::noteOn(int midi, int velocity) noexcept {
  (void)velocity;
  if (midi < 0 || midi > 127) return;

  const int n = unison_count_.load(std::memory_order_relaxed);
  const double detune_cents = unison_detune_cents_.load(std::memory_order_relaxed);

  // 既に同じ note のクラスタがあれば全 voice を retrigger
  bool retriggered = false;
  forEachActiveByNote(midi, [&](VoiceSlot& slot) {
    slot.start_tick = ++tick_counter_;
    slot.envelope.noteOn();
    retriggered = true;
  });
  if (retriggered) return;

  const std::uint32_t cluster_id = next_cluster_id_++;
  const float cluster_gain = 1.0f / std::sqrt(static_cast<float>(n));
  const double base_hz = midi_to_hz(midi);

  for (int i = 0; i < n; ++i) {
    double cents_offset = 0.0;
    if (n > 1) {
      cents_offset = detune_cents * (2.0 * static_cast<double>(i) / static_cast<double>(n - 1) - 1.0);
    }
    const double hz = base_hz * std::pow(2.0, cents_offset / 1200.0);

    VoiceSlot& slot = allocateVoice();
    slot.active.store(false, std::memory_order_release);
    slot.midi_note = midi;
    slot.start_tick = ++tick_counter_;
    slot.cluster_id = cluster_id;
    slot.cluster_gain = cluster_gain;
    slot.voice.setFrequency(hz);
    slot.envelope.noteOn();
    slot.active.store(true, std::memory_order_release);
  }
}
```

- [ ] **Step 3: テストを再実行**

Run: `mise run test:dsp`
Expected: 新規 2 件 PASS。既存テストも全 green。

### 4b: renderFrames で per-voice cluster_gain を掛ける

- [ ] **Step 4: cluster_gain の効果を検証するテストを追加（Red）**

`test_synth.cpp` 末尾に追加:

```cpp
TEST_CASE("unison cluster output is scaled by 1/sqrt(N) with zero detune") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  std::vector<float> table(2048);
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = std::sin(2.0 * M_PI * i / table.size());
  }
  synth.loadWavetable(table, 1);
  synth.setUnisonDetuneCents(0.0);
  synth.setAttack(0.0001);
  synth.setRelease(0.0001);

  synth.setUnisonCount(1);
  synth.noteOn(69, 100);
  std::vector<float> out1(4800);
  synth.renderFrames(4800, out1.data());
  float peak1 = 0.0f;
  for (float s : out1) peak1 = std::max(peak1, std::abs(s));
  synth.allNotesOff();
  for (int i = 0; i < 200; ++i) synth.renderFrames(out1.size(), out1.data());

  synth.setUnisonCount(4);
  synth.noteOn(69, 100);
  std::vector<float> out4(4800);
  synth.renderFrames(4800, out4.data());
  float peak4 = 0.0f;
  for (float s : out4) peak4 = std::max(peak4, std::abs(s));

  // 4 voice 同位相 × 1/sqrt(4) = 2 倍。soft_clip 適用前なので線形に効く。
  CHECK(peak4 == doctest::Approx(peak1 * 2.0f).epsilon(0.05));
}
```

Run: `mise run test:dsp`
Expected: FAIL（現状 cluster_gain は使われていないので peak4 ≈ peak1 * 4）。

- [ ] **Step 5: `synth.cpp` の `renderFrames` を書き換え**

```cpp
void Synth::renderFrames(std::uint32_t frameCount, float* out) noexcept {
  for (std::uint32_t i = 0; i < frameCount; ++i) {
    float sum = 0.0f;
    for (auto& slot : voices_) {
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float env_level = slot.envelope.tick();
      sum += slot.voice.processSample(store_) * env_level * slot.cluster_gain;
      if (slot.envelope.isIdle()) {
        slot.active.store(false, std::memory_order_release);
      }
    }
    out[i] = sum;
  }
}
```

- [ ] **Step 6: テスト再実行**

Run: `mise run test:dsp`
Expected: 全テスト PASS。

- [ ] **Step 7: Behavioral commit**

```bash
git add dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Commit message hint: behavioral — publish unison clusters in noteOn and apply per-voice 1/sqrt(N) gain in renderFrames.

---

## Task 5: Soft clipper モジュール + Synth への組み込み

**Files:**
- Create: `dsp/include/moire/soft_clip.hpp`
- Create: `dsp/tests/test_soft_clip.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### 5a: `soft_clip.hpp` を作成

- [ ] **Step 1: テストファイルを作成（Red）**

`dsp/tests/test_soft_clip.cpp`:

```cpp
#include <doctest/doctest.h>
#include "moire/soft_clip.hpp"

TEST_CASE("soft_clip passes small inputs nearly unchanged") {
  CHECK(moire::soft_clip(0.0f) == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(moire::soft_clip(0.1f) == doctest::Approx(0.1f).epsilon(0.01f));
  CHECK(moire::soft_clip(-0.1f) == doctest::Approx(-0.1f).epsilon(0.01f));
}

TEST_CASE("soft_clip saturates large inputs below 1.0") {
  CHECK(moire::soft_clip(10.0f) < 1.0f);
  CHECK(moire::soft_clip(10.0f) > 0.95f);
  CHECK(moire::soft_clip(-10.0f) > -1.0f);
  CHECK(moire::soft_clip(-10.0f) < -0.95f);
}

TEST_CASE("soft_clip is monotonic and odd") {
  CHECK(moire::soft_clip(0.5f) > moire::soft_clip(0.3f));
  CHECK(moire::soft_clip(-0.5f) < moire::soft_clip(-0.3f));
  CHECK(moire::soft_clip(0.4f) == doctest::Approx(-moire::soft_clip(-0.4f)).epsilon(1e-6));
}
```

- [ ] **Step 2: `dsp/CMakeLists.txt` で `test_soft_clip.cpp` をテストターゲットに追加**

既存のテスト一覧（`test_envelope.cpp` などが列挙されているはず）に `tests/test_soft_clip.cpp` を追加。具体的な行は `dsp/CMakeLists.txt` を読んで決定する。

Run: `mise run test:dsp`
Expected: FAIL（`soft_clip.hpp` が存在しない）。

- [ ] **Step 3: `dsp/include/moire/soft_clip.hpp` を作成**

```cpp
#pragma once

#include <cmath>

namespace moire {

// tanh-based soft clipper. 小信号はほぼ素通し、|x| が大きいと ±1 に漸近する。
inline float soft_clip(float x) noexcept {
  return std::tanh(x);
}

}  // namespace moire
```

Run: `mise run test:dsp`
Expected: 全テスト PASS。

- [ ] **Step 4: Soft clipper モジュール commit**

```bash
git add dsp/include/moire/soft_clip.hpp dsp/tests/test_soft_clip.cpp dsp/CMakeLists.txt
git ai-commit
```

Commit message hint: behavioral — add tanh-based soft clipper module with monotonicity tests.

### 5b: `Synth::renderFrames` で soft_clip を適用

- [ ] **Step 5: renderFrames 出力にクリッパが効くテストを追加（Red）**

`test_synth.cpp` 末尾に追加:

```cpp
TEST_CASE("renderFrames output stays within [-1, 1] even with high voice count") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  std::vector<float> table(2048);
  for (size_t i = 0; i < table.size(); ++i) {
    table[i] = std::sin(2.0 * M_PI * i / table.size());
  }
  synth.loadWavetable(table, 1);
  synth.setUnisonCount(7);
  synth.setUnisonDetuneCents(0.0);
  synth.setAttack(0.0001);
  for (int n = 0; n < 3; ++n) {
    synth.noteOn(60 + n * 4, 100);  // 3 ノート × Unison 7 = 21 voice
  }
  std::vector<float> out(4800);
  synth.renderFrames(4800, out.data());

  float peak = 0.0f;
  for (float s : out) peak = std::max(peak, std::abs(s));
  CHECK(peak <= 1.0f);
}
```

Run: `mise run test:dsp`
Expected: FAIL（クリッパなしだと 1.0 を超える）。

- [ ] **Step 6: `synth.cpp` の `renderFrames` 末尾を書き換え**

冒頭に追加:

```cpp
#include "moire/soft_clip.hpp"
```

`out[i] = sum;` を以下に置き換え:

```cpp
out[i] = soft_clip(sum);
```

- [ ] **Step 7: 全テスト再実行**

Run: `mise run test:dsp`
Expected: 全テスト PASS。Task 4b の振幅テストは soft_clip の影響で誤差が増える可能性あり。落ちたら `peak4 ≈ peak1 * 2` の epsilon を 0.1 程度に緩めるか、振幅テスト側で十分小さい信号を使うよう調整する。

- [ ] **Step 8: Behavioral commit**

```bash
git add dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Commit message hint: behavioral — apply soft_clip at the end of renderFrames for headroom safety.

---

## Task 6: iOS ブリッジ + UI スライダー

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/Moire/AudioEngine.swift`
- Modify: `ios/Moire/ContentView.swift`

- [ ] **Step 1: `MoireDSPKernel.h` に setter を宣言**

既存の `setAttack:` などに並べて追加:

```objective-c
- (void)setUnisonCount:(int)count;
- (void)setUnisonDetuneCents:(double)cents;
```

- [ ] **Step 2: `MoireDSPKernel.mm` に実装を追加**

```objective-c
- (void)setUnisonCount:(int)count {
  _synth.setUnisonCount(count);
}

- (void)setUnisonDetuneCents:(double)cents {
  _synth.setUnisonDetuneCents(cents);
}
```

- [ ] **Step 3: `AudioEngine.swift` に Swift wrapper を追加**

既存の `setAttack` 等に並べて:

```swift
func setUnisonCount(_ count: Int) {
  kernel.setUnisonCount(Int32(count))
}

func setUnisonDetuneCents(_ cents: Double) {
  kernel.setUnisonDetuneCents(cents)
}
```

初期値設定の箇所（`init` または `setup` 内、ADSR の default が並んでいる場所）に追加:

```swift
setUnisonCount(1)
setUnisonDetuneCents(0.0)
```

- [ ] **Step 4: `ContentView.swift` にスライダーを追加**

既存の ADSR GroupBox の下に Unison GroupBox を追加。

```swift
@State private var unisonCount: Int = 1
@State private var unisonDetune: Double = 0
```

```swift
GroupBox("Unison") {
  VStack {
    HStack {
      Text("Count")
      Slider(value: Binding(
        get: { Double(unisonCount) },
        set: { unisonCount = Int($0) }
      ), in: 1...7, step: 1)
      .onChange(of: unisonCount) { _, newValue in
        audioEngine.setUnisonCount(newValue)
      }
      Text("\(unisonCount)")
    }
    HStack {
      Text("Detune")
      Slider(value: $unisonDetune, in: 0...100)
        .onChange(of: unisonDetune) { _, newValue in
          audioEngine.setUnisonDetuneCents(newValue)
        }
      Text("\(Int(unisonDetune)) ¢")
    }
  }
}
```

- [ ] **Step 5: iOS ビルドを確認**

Xcode から build。または `mise run build:ios` 相当があればそれを使う。
Expected: ビルド成功、警告なし。

- [ ] **Step 6: iOS bridge + UI commit**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm ios/Moire/AudioEngine.swift ios/Moire/ContentView.swift
git ai-commit
```

Commit message hint: behavioral — wire unison count and detune parameters from SwiftUI through to the DSP kernel.

---

## Task 7: 実機検証 + ドキュメント

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: 実機にビルド・デプロイして動作確認**

確認項目:
- Unison count = 1 で単音が鳴る（既存挙動を壊していない）
- Unison count を 3-5 に上げると音が太くなる
- Detune を 20-50 cents 程度で音が広がる
- 和音 3 音 × Unison 3 = 9 voice 同時で破綻しない
- 急激なスライダー操作でプチノイズが出ないこと（後勝ち pending が効いているはず）
- Sustain 中に Sustain スライダーを動かすと音量が live で変わること
- noteOff → 即 noteOn の連打でクリックが出ないこと

- [ ] **Step 2: README.md の Status セクションを M5d 完了に更新**

該当箇所を見つけて、M5c 完了表記の隣 / 下に M5d (Unison + soft clipper) を追加。

- [ ] **Step 3: CHANGE.md に entry を追加**

ファイル先頭に追加（既存の M5c entry の上）:

```markdown
## M5d - Unison + Soft clipper

- ユニゾンクラスタを 1 〜 7 voice まで設定可能。デチューンは 0 〜 100 cents
- kNumVoices を 8 → 24 に拡張
- per-voice 1/√N gain + Synth::renderFrames 出力に tanh ソフトクリッパー
- Envelope の pending を atomic enum に集約して後勝ち化、sustain 中のスライダー変更を live で反映
```

- [ ] **Step 4: Docs commit**

```bash
git add README.md CHANGE.md
git ai-commit
```

Commit message hint: docs — record M5d unison and soft clipper milestone in README and CHANGE.

---

## Self-Review

**1. Spec coverage:**
- Q1 envelope race resolution → Task 1
- Q2 cluster_id → Task 2b
- Q3 kNumVoices 24 → Task 2a
- Q4 soft clipper → Task 5
- Q5 mono confirmation → Plan header
- forEachActiveByNote 拡張 → Task 2c
- Sustain live-read → Task 1b

**2. Type consistency:**
- `kMaxUnison` は Task 3 で導入、Task 6 のスライダー範囲 (1...7) と一致
- `cluster_gain` は float、`unison_count_` は int、`unison_detune_cents_` は double で一貫
- `forEachActiveByNote` は template、ヘッダ inline 定義

**3. Order of Tidy First:**
- Task 1: 構造（1a）→ 振る舞い（1b）
- Task 2: 全 structural
- Task 3-7: behavioral

**4. Known risk:**
- Task 4b の振幅テストは soft_clip 適用後（Task 5b）に誤差が増える可能性あり。Task 5b 内で epsilon 緩和または信号レベル調整を許容する旨を明記済み。
- `next_cluster_id_` は単調増加で wrap-around は 2^32 イベントまで起きない（実用上問題なし）。
