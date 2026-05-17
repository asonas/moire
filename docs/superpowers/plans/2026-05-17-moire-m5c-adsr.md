# M5c: ADSR Envelope Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Per-voice ADSR (Attack / Decay / Sustain / Release) エンベロープを導入し、`noteOff` 時の即時カットによる click を解消する。voice の lifecycle は「note-on で Attack → Decay → Sustain → (noteOff) → Release → Idle」に変わり、Idle 到達で voice を自動解放する。ユニゾンは別マイルストーン (M5d) に分離。

**Architecture:**
- 新規 `moire::Envelope` クラス: 4 ステージ (Idle / Attack / Decay / Sustain / Release) を進める。線形エンベロープ。`tick()` がサンプル毎に level [0..1] を返す。UI スレッドからは `setAttackSeconds` / `setDecaySeconds` / `setSustainLevel` / `setReleaseSeconds` で atomic<double> パラメータを書き換える。`noteOn` / `noteOff` は atomic 「pending flag」を立てるだけで、実際の遷移は RT スレッド側の `tick()` が flag を消費して実施する (非アトミック内部状態を RT thread 専有にするため)。
- `Synth::VoiceSlot` に `Envelope envelope` を追加。`renderFrames` は acquire-load した active な voice について `envelope.tick()` を呼び、出力に level を乗算する。`envelope.isIdle()` になった瞬間に `active.store(false, release)` する (RT 側が voice を自動解放)。
- `Synth::noteOn` は新規 voice なら `envelope.noteOn()` を呼んで pending flag を立て、retrigger も同様。`Synth::noteOff` は対応 voice の `envelope.noteOff()` を呼ぶ。**`midi_note` は noteOff 時にクリアしない** (Release 中に同じ note を retrigger できるよう、`findActiveByNote` でヒットする状態を維持)。
- `Synth` に `setAttack` / `setDecay` / `setSustain` / `setRelease` API を追加。全 voice の envelope に伝搬する。
- iOS 側: `MoireDSPKernel` に同名 API、`ContentView` に 4 つのスライダー (A/D/S/R)。M5c では実 UI 操作で hands-on 検証する。

**Tech Stack:** C++20 / doctest / `std::atomic<double>` / Swift 5.10 / SwiftUI / XCTest

---

## File Structure

**DSP (C++):**
- Create: `dsp/include/moire/envelope.hpp` — `Envelope` クラス
- Create: `dsp/src/envelope.cpp` — 実装
- Create: `dsp/tests/test_envelope.cpp` — 5 件のテスト
- Modify: `dsp/include/moire/synth.hpp` — `Envelope envelope` を `VoiceSlot` に追加、`setAttack/Decay/Sustain/Release` API 追加
- Modify: `dsp/src/synth.cpp` — `renderFrames` で envelope tick + 乗算 + Idle 検知、`noteOn/noteOff` で envelope を駆動
- Modify: `dsp/tests/test_synth.cpp` — 既存 9 件に envelope 系 4 件追加
- Modify: `dsp/CMakeLists.txt` / `dsp/tests/CMakeLists.txt`

**iOS:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h` — `setAttack:` / `setDecay:` / `setSustain:` / `setRelease:` 追加
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm` — Synth API に委譲
- Modify: `ios/Moire/AudioEngine.swift` — `setEnvelope(attack:decay:sustain:release:)` ラッパー
- Modify: `ios/Moire/ContentView.swift` — 4 スライダー
- Modify: `ios/MoireTests/MoireDSPKernelTests.swift` — `testNoteOffStopsOutput` を Release 完了後のサイレント化に変更、新規 `testEnvelopeReleaseFadesOut` 追加

**Docs:**
- Modify: `README.md` — Status M5c [x]、M5d スタブ追加
- Modify: `CHANGE.md` — M5c エントリ追加

---

### Task 1: Envelope class + tests

**Goal:** 4 ステージの線形 ADSR を持つ `Envelope` クラスを単体テスト付きで導入する。Main thread からはパラメータ atomic 書き換えと `noteOn` / `noteOff` の pending flag セットのみ。RT thread の `tick()` が pending flag を消費しつつ stage を進める。

**Files:**
- Create: `dsp/include/moire/envelope.hpp`
- Create: `dsp/src/envelope.cpp`
- Create: `dsp/tests/test_envelope.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: Add CMakeLists entries**

`dsp/CMakeLists.txt` の `moire_dsp` に `src/envelope.cpp`、HEADER_FILE_ONLY ブロックに `envelope.hpp` を追加。
`dsp/tests/CMakeLists.txt` の `moire_tests` に `test_envelope.cpp` を追加。

- [ ] **Step 2: Write the failing tests**

`dsp/tests/test_envelope.cpp` を新規作成:

```cpp
#include <doctest/doctest.h>
#include <moire/envelope.hpp>

#include <cmath>

namespace {

// `iterations` 回 tick して最後の level を返す。
float run(moire::Envelope& env, int iterations) {
  float last = 0.0f;
  for (int i = 0; i < iterations; ++i) last = env.tick();
  return last;
}

}  // namespace

TEST_CASE("Envelope: default state is Idle and outputs zero") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  for (int i = 0; i < 100; ++i) {
    CHECK(env.tick() == 0.0f);
  }
  CHECK(env.isIdle());
}

TEST_CASE("Envelope: noteOn reaches 1.0 after attack and decays to sustain") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.01);   // 480 samples
  env.setDecaySeconds(0.02);    // 960 samples
  env.setSustainLevel(0.5);
  env.setReleaseSeconds(0.01);
  env.noteOn();

  // 480 tick ぎりぎりで attack 終了、もう少し回せば確実に 1.0
  const float at_attack_end = run(env, 500);
  CHECK(at_attack_end >= 0.99f);

  // さらに 960 tick で decay → sustain (0.5)
  const float at_sustain = run(env, 1000);
  CHECK(at_sustain == doctest::Approx(0.5).epsilon(1e-2));
  CHECK(!env.isIdle());

  // hold at sustain
  const float still_sustain = run(env, 1000);
  CHECK(still_sustain == doctest::Approx(0.5).epsilon(1e-2));
}

TEST_CASE("Envelope: noteOff triggers release to zero") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.001);
  env.setDecaySeconds(0.001);
  env.setSustainLevel(1.0);
  env.setReleaseSeconds(0.01);  // 480 samples
  env.noteOn();
  // sustain に到達するまで進める
  run(env, 200);

  env.noteOff();
  const float after_release = run(env, 600);
  CHECK(after_release == doctest::Approx(0.0f).epsilon(1e-3));
  CHECK(env.isIdle());
}

TEST_CASE("Envelope: noteOn during Release re-triggers Attack") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.01);
  env.setDecaySeconds(0.001);
  env.setSustainLevel(1.0);
  env.setReleaseSeconds(0.5);   // ゆっくり release
  env.noteOn();
  run(env, 500);                // sustain 到達

  env.noteOff();
  const float mid_release = run(env, 100);
  REQUIRE(mid_release < 1.0f);  // release 中

  env.noteOn();
  const float after_retrigger = run(env, 500);
  CHECK(after_retrigger >= 0.99f);  // Attack を経て再び 1.0 付近
  CHECK(!env.isIdle());
}

TEST_CASE("Envelope: noteOff while still in Attack still reaches Idle eventually") {
  moire::Envelope env;
  env.setSampleRate(48000.0);
  env.setAttackSeconds(0.5);   // 長い attack
  env.setDecaySeconds(0.01);
  env.setSustainLevel(0.5);
  env.setReleaseSeconds(0.01); // 短い release
  env.noteOn();
  run(env, 100);  // Attack の途中
  env.noteOff();

  const float after = run(env, 600);
  CHECK(after == doctest::Approx(0.0f).epsilon(1e-3));
  CHECK(env.isIdle());
}
```

- [ ] **Step 3: Verify build fails (envelope.hpp not present)**

Run: `mise run build`
Expected: `envelope.hpp not found` 系のビルドエラー。

- [ ] **Step 4: Create envelope.hpp**

`dsp/include/moire/envelope.hpp` を新規作成:

```cpp
#pragma once

#include <atomic>

namespace moire {

// 線形 ADSR エンベロープ。main thread は atomic param + pending flag のみを書き換え、
// 内部 stage / level は RT thread の tick() が専有する。
class Envelope {
 public:
  enum class Stage { Idle, Attack, Decay, Sustain, Release };

  Envelope() = default;

  // Main thread。
  void setSampleRate(double sr) noexcept;
  void setAttackSeconds(double s) noexcept;
  void setDecaySeconds(double s) noexcept;
  void setSustainLevel(double v) noexcept;  // clamp [0, 1]
  void setReleaseSeconds(double s) noexcept;

  // Main thread。pending flag を立てるだけ。次の tick() で消費される。
  void noteOn() noexcept;
  void noteOff() noexcept;

  // RT thread。1 サンプル進めて現在の level [0..1] を返す。
  float tick() noexcept;

  // RT thread が見るための観測用。
  bool isIdle() const noexcept { return stage_ == Stage::Idle; }
  Stage stage() const noexcept { return stage_; }

 private:
  // UI thread parameters
  std::atomic<double> attack_sec_{0.005};
  std::atomic<double> decay_sec_{0.1};
  std::atomic<double> sustain_level_{0.7};
  std::atomic<double> release_sec_{0.2};

  // UI → RT 一方向トリガ
  std::atomic<bool> note_on_pending_{false};
  std::atomic<bool> note_off_pending_{false};

  // RT thread exclusive
  double sample_rate_ = 48000.0;
  Stage stage_ = Stage::Idle;
  double level_ = 0.0;
  double attack_slope_ = 0.0;
  double decay_slope_ = 0.0;
  double cached_sustain_ = 0.7;
  double release_slope_ = 0.0;
};

}  // namespace moire
```

- [ ] **Step 5: Create envelope.cpp**

`dsp/src/envelope.cpp` を新規作成:

```cpp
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
  note_on_pending_.store(true, std::memory_order_relaxed);
}

void Envelope::noteOff() noexcept {
  note_off_pending_.store(true, std::memory_order_relaxed);
}

float Envelope::tick() noexcept {
  // consume pending flags
  if (note_on_pending_.exchange(false, std::memory_order_relaxed)) {
    stage_ = Stage::Attack;
    level_ = 0.0;
    const double attack_sec = attack_sec_.load(std::memory_order_relaxed);
    attack_slope_ = 1.0 / (attack_sec * sample_rate_);
  }
  if (note_off_pending_.exchange(false, std::memory_order_relaxed)) {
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
      // hold cached_sustain_; param 変更は次の Attack→Decay 遷移で反映する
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
```

- [ ] **Step 6: Build + run tests**

Run: `mise run build && mise run test`
Expected: 既存 40 + envelope 5 = 45 cases、`-Werror` clean。

- [ ] **Step 7: Commit**

```bash
git add dsp/include/moire/envelope.hpp dsp/src/envelope.cpp dsp/tests/test_envelope.cpp \
        dsp/CMakeLists.txt dsp/tests/CMakeLists.txt
git ai-commit
```

期待例: `Add linear ADSR envelope with command-flag triggering`

---

### Task 2: Synth に Envelope を統合

**Goal:** `VoiceSlot` に `Envelope envelope` を追加。`renderFrames` で envelope を tick して voice 出力に乗算し、`envelope.isIdle()` になった voice の `active` を RT 側で release-store false にする。`noteOn` は voice 周波数設定 + `envelope.noteOn()`、`noteOff` は対応 voice の `envelope.noteOff()` を呼ぶ。`midi_note` は noteOff で **クリアしない** (Release 中の retrigger を `findActiveByNote` で拾えるようにするため)。新規 voice 割り当て時にのみ `midi_note` をセットし直す。allNotesOff は env.noteOff を全 voice に。

Synth に `setAttack/setDecay/setSustain/setRelease` API を追加し、全 voice の envelope に伝搬する。

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`

- [ ] **Step 1: Update synth.hpp**

`dsp/include/moire/synth.hpp` を以下に置換:

```cpp
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

#include "moire/envelope.hpp"
#include "moire/wavetable_store.hpp"
#include "moire/wavetable_voice.hpp"

namespace moire {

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

  // ADSR (main thread)。値は全 voice の envelope に同じ値を伝搬する。
  void setAttack(double seconds) noexcept;
  void setDecay(double seconds) noexcept;
  void setSustain(double level) noexcept;
  void setRelease(double seconds) noexcept;

  void noteOn(int midi, int velocity) noexcept;
  void noteOff(int midi) noexcept;
  void allNotesOff() noexcept;

  std::size_t activeVoiceCount() const noexcept;

  void renderFrames(std::uint32_t frameCount, float* out) noexcept;

 private:
  struct VoiceSlot {
    WavetableVoice voice;
    Envelope envelope;
    std::atomic<bool> active{false};
    int midi_note = -1;        // main thread only。Release 中も保持。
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
```

- [ ] **Step 2: Update synth.cpp**

`dsp/src/synth.cpp` を以下に置換:

```cpp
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
    slot.envelope.setSampleRate(sample_rate_);
  }
}

void Synth::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
    slot.envelope.setSampleRate(sample_rate_);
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

Synth::VoiceSlot* Synth::findActiveByNote(int midi) noexcept {
  for (auto& slot : voices_) {
    if (slot.active.load(std::memory_order_acquire) && slot.midi_note == midi) {
      return &slot;
    }
  }
  return nullptr;
}

void Synth::noteOn(int midi, int velocity) noexcept {
  (void)velocity;
  if (midi < 0 || midi > 127) return;

  // 既に同じ note の voice があれば retrigger (Release 中も含む)。
  if (auto* existing = findActiveByNote(midi)) {
    existing->start_tick = ++tick_counter_;
    existing->voice.setFrequency(midi_to_hz(midi));
    existing->envelope.noteOn();  // pending flag、RT が Attack へ遷移
    return;
  }

  VoiceSlot& slot = allocateVoice();
  slot.active.store(false, std::memory_order_release);
  slot.midi_note = midi;
  slot.start_tick = ++tick_counter_;
  slot.voice.setFrequency(midi_to_hz(midi));
  slot.envelope.noteOn();
  slot.active.store(true, std::memory_order_release);
}

void Synth::noteOff(int midi) noexcept {
  // active かつ midi 一致の voice に noteOff を送る。
  // midi_note は **クリアしない**: Release 完了は RT 側が active=false で示す。
  for (auto& slot : voices_) {
    if (slot.active.load(std::memory_order_acquire) && slot.midi_note == midi) {
      slot.envelope.noteOff();
    }
  }
}

void Synth::allNotesOff() noexcept {
  for (auto& slot : voices_) {
    if (slot.active.load(std::memory_order_acquire)) {
      slot.envelope.noteOff();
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

void Synth::renderFrames(std::uint32_t frameCount, float* out) noexcept {
  for (std::uint32_t i = 0; i < frameCount; ++i) {
    float sum = 0.0f;
    for (auto& slot : voices_) {
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float env_level = slot.envelope.tick();
      sum += slot.voice.processSample(store_) * env_level;
      if (slot.envelope.isIdle()) {
        // Release 完了。voice を解放。next allocateVoice がここを拾う。
        slot.active.store(false, std::memory_order_release);
      }
    }
    out[i] = sum;
  }
}

}  // namespace moire
```

- [ ] **Step 3: Run existing tests**

Run: `mise run build && mise run test`
Expected: 既存 test_synth.cpp の 9 件は **挙動が変わる** ため一部 FAIL する可能性が高い。例: `Synth: noteOff stops the corresponding voice` は noteOff 後すぐ無音にならず Release を経るため、現行の "noteOff 直後に samples == 0" は失敗する。Task 3 で test を envelope-aware に書き換えるので、ここでは failures が出ること自体を確認。

具体的に予想される FAIL:
- `Synth: noteOff stops the corresponding voice`: 256 sample 後に s == 0 を期待しているが、release 0.2s = 9600 sample 続くため、最初の 256 sample では release の途中で非ゼロ。
- `Synth: 9th note steals the oldest voice`: noteOff(60) が no-op になる動作は今回も維持されるが、active count の遷移を確認している部分が release 経由で変わる可能性。
- `Synth: allNotesOff silences all voices`: 即時 silence ではなく release を経るため失敗。

Task 3 でこれらを envelope-aware に書き換える。本 Step では failures を確認しておけば OK。

- [ ] **Step 4: Commit (with failing legacy tests)**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp
git ai-commit
```

期待例: `Multiply voice output by ADSR envelope and auto-release on Idle`

Note: 既存テストが一時的に red になるが、Task 3 で再 green にする。Task 2 単独でコミットを切るのは「振る舞いの変更」だけを孤立させ、Task 3 のテスト書き換えと混ぜないため。

---

### Task 3: Synth テストを envelope-aware に書き換え + 追加

**Goal:** Task 2 で red になった既存 test_synth.cpp を envelope を考慮した assertion に書き換える。さらに envelope 固有の挙動 (release fade、auto-deallocation、retrigger 中 noteOff の動作、ADSR param 反映) を 4 件追加する。

**Files:**
- Modify: `dsp/tests/test_synth.cpp`

- [ ] **Step 1: Adjust existing tests for envelope behavior**

`dsp/tests/test_synth.cpp` の以下のケースを書き換え。**まず全体方針**: テスト先頭で `synth.setAttack(0.0001)` / `setDecay(0.0001)` / `setSustain(1.0)` / `setRelease(0.0001)` を呼んで envelope を「ほぼ瞬時」にし、既存テストのタイミング前提を維持する。Release を経るが 5 sample 程度で 0 に達する。

例: `Synth: noteOff stops the corresponding voice` を以下に書き換え:

```cpp
TEST_CASE("Synth: noteOff stops the corresponding voice after release") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setDecay(0.0001);
  synth.setSustain(1.0);
  synth.setRelease(0.0001);  // ~5 samples で 0 に
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);
  synth.noteOff(69);

  std::vector<float> buf(512, 1.0f);
  synth.renderFrames(512, buf.data());
  // 最初の数 sample は release 中だが、後半は完全に 0 のはず。
  // また voice は active.store(false) で自動解放されているはずなので
  // activeVoiceCount() == 0 になる (release 完了が renderFrames 中に起きるため)。
  CHECK(synth.activeVoiceCount() == 0);
  // 末尾 256 sample は完全に 0。
  for (int i = 256; i < 512; ++i) CHECK(buf[i] == 0.0f);
}
```

`Synth: 9th note steals the oldest voice`、`Synth: same-note retrigger reuses the existing voice`、`Synth: allNotesOff silences all voices` も同様に「ADSR を ~0 に設定」した上で、`renderFrames` で Release 完了させてから activeVoiceCount を確認する形に書き換える。

`Synth: polyphonic multi-note playback sums voices` は新規に `setSustain(1.0)` を呼んで実質ゲートを外せば従来通り peak > 1.0。

`Synth: loadWavetable propagates to all voices via shared store` も同様に setAttack=setDecay=setRelease=0.0001、setSustain=1.0 にしてから render。

`Synth: concurrent renderFrames vs noteOn stays finite` は ADSR デフォルトのまま (短時間で複数 voice が release 中になる状況を作るので、より race window が広い)。

具体的なケース別の修正は実装者判断でよいが、**「テスト名は変えない」** または「`after release` を末尾に足す」程度に抑える。Test names を大きく変えるとレビュー時の diff が読みにくくなる。

- [ ] **Step 2: Add 4 envelope-specific tests**

末尾に追加:

```cpp
TEST_CASE("Synth: envelope release leaves voice active during fade then auto-deallocates") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.001);
  synth.setDecay(0.001);
  synth.setSustain(0.8);
  synth.setRelease(0.05);  // 2400 sample fade
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  std::vector<float> warm(512);
  synth.renderFrames(512, warm.data());  // attack/decay 終了、sustain に到達
  CHECK(synth.activeVoiceCount() == 1);

  synth.noteOff(69);
  // Release 中は active が維持される。
  std::vector<float> mid(1024);
  synth.renderFrames(1024, mid.data());
  CHECK(synth.activeVoiceCount() == 1);

  // Release 完了 (>2400 sample) を待つ
  std::vector<float> tail(3000);
  synth.renderFrames(3000, tail.data());
  CHECK(synth.activeVoiceCount() == 0);
}

TEST_CASE("Synth: retrigger during release re-attacks") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.001);
  synth.setDecay(0.001);
  synth.setSustain(1.0);
  synth.setRelease(0.5);   // 長い release
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.noteOn(69, 100);
  std::vector<float> a(512);
  synth.renderFrames(512, a.data());  // sustain
  synth.noteOff(69);
  std::vector<float> b(2000);
  synth.renderFrames(2000, b.data());  // release 中
  REQUIRE(synth.activeVoiceCount() == 1);

  synth.noteOn(69, 100);  // 同 note を release 中に再トリガ
  CHECK(synth.activeVoiceCount() == 1);  // voice 数は変わらず
  std::vector<float> c(2000);
  synth.renderFrames(2000, c.data());
  // 単純な assertion ではないが、retrigger 後の任意のサンプルが sustain 付近 (>0.5) に
  // 戻っていれば Attack を経たと判断できる。
  float peak = 0.0f;
  for (float s : c) peak = std::max(peak, std::abs(s));
  CHECK(peak > 0.5f);
}

TEST_CASE("Synth: setAttack longer attack delays peak amplitude") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.05);    // 2400 sample で 0 → 1
  synth.setDecay(0.001);
  synth.setSustain(1.0);
  synth.setRelease(0.001);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);

  // 最初の 256 sample のピーク振幅は attack の途中なので小さい
  std::vector<float> early(256);
  synth.renderFrames(256, early.data());
  float early_peak = 0.0f;
  for (float s : early) early_peak = std::max(early_peak, std::abs(s));
  CHECK(early_peak < 0.5f);

  // 4800 sample 進めて attack 完了後の sustain
  std::vector<float> late(4800);
  synth.renderFrames(4800, late.data());
  float late_peak = 0.0f;
  for (float s : late) late_peak = std::max(late_peak, std::abs(s));
  CHECK(late_peak > 0.9f);
}

TEST_CASE("Synth: allNotesOff triggers release on all active voices") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.001);
  synth.setDecay(0.001);
  synth.setSustain(1.0);
  synth.setRelease(0.01);  // 480 sample fade
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  for (int midi = 60; midi < 64; ++midi) synth.noteOn(midi, 100);
  std::vector<float> warm(512);
  synth.renderFrames(512, warm.data());
  CHECK(synth.activeVoiceCount() == 4);

  synth.allNotesOff();
  std::vector<float> tail(2000);
  synth.renderFrames(2000, tail.data());
  CHECK(synth.activeVoiceCount() == 0);
}
```

- [ ] **Step 3: Build + run**

Run: `mise run build && mise run test`
Expected: 既存 + envelope = 45 + 4 = 49 cases、すべて PASS。`-Werror` clean。

- [ ] **Step 4: Commit**

```bash
git add dsp/tests/test_synth.cpp
git ai-commit
```

期待例: `Update Synth tests for ADSR envelope lifecycle`

---

### Task 4: iOS kernel ADSR API

**Goal:** `MoireDSPKernel` に `setAttack:` / `setDecay:` / `setSustain:` / `setRelease:` を追加し、内部の `moire::Synth` に委譲する。XCTest で 1 件追加して click 除去の挙動を確認する。

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/MoireTests/MoireDSPKernelTests.swift`

- [ ] **Step 1: Update MoireDSPKernel.h**

既存の API 群の下に以下を追加:

```objc
// ADSR (秒、sustain は 0..1)。値はすべての voice の envelope に伝搬する。
- (void)setAttack:(double)seconds NS_SWIFT_NAME(setAttack(seconds:));
- (void)setDecay:(double)seconds NS_SWIFT_NAME(setDecay(seconds:));
- (void)setSustain:(double)level NS_SWIFT_NAME(setSustain(level:));
- (void)setRelease:(double)seconds NS_SWIFT_NAME(setRelease(seconds:));
```

- [ ] **Step 2: Update MoireDSPKernel.mm**

`@implementation` の末尾近くに追加:

```objc
- (void)setAttack:(double)seconds { _synth->setAttack(seconds); }
- (void)setDecay:(double)seconds { _synth->setDecay(seconds); }
- (void)setSustain:(double)level { _synth->setSustain(level); }
- (void)setRelease:(double)seconds { _synth->setRelease(seconds); }
```

- [ ] **Step 3: Update `testNoteOffStopsOutput` to wait for release**

既存テストは noteOff 直後の 256 sample で `≈ 0` を期待しているが、デフォルト ADSR (release=0.2s = 9600 sample) ではこれが破れる。テストの先頭で `kernel.setRelease(seconds: 0.0001)` を呼んで release を「ほぼ瞬時」にする:

```swift
func testNoteOffStopsOutput() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(1.0)
    kernel.setAttack(seconds: 0.0001)
    kernel.setDecay(seconds: 0.0001)
    kernel.setSustain(level: 1.0)
    kernel.setRelease(seconds: 0.0001)
    kernel.noteOn(midi: 69, velocity: 100)
    kernel.noteOff(midi: 69)

    var buf = [Float](repeating: 1, count: 1024)
    buf.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(1024, into: ptr.baseAddress!)
    }
    // 後半 512 sample は完全に 0 のはず。
    for i in 512..<1024 { XCTAssertEqual(buf[i], 0.0, accuracy: 1e-6) }
}
```

`testAllNotesOff` も同様に release を 0.0001s にしてから検証 (512..1024 が 0)。

その他の既存テストは sustain=デフォルト 0.7 のままだと RMS テストが値ずれるので、`testNoteOn69ProducesUnitAmplitudeSineRMSOver1Second` と `testGainHalfHalvesAmplitudeSampleBySample` と `testPolyphonicMultiNote` は冒頭で `setAttack(0.0001)` / `setDecay(0.0001)` / `setSustain(1.0)` / `setRelease(0.0001)` を呼んで「envelope を実質オフ」にする。

`testNoteOnProducesNonZeroOutput` は energy > 0 だけなので、envelope が attack を経ても十分エネルギーが出る (1024 sample = 21ms、デフォルト attack 5ms は通過済み)。変更不要。

`testGainZeroProducesSilenceEvenWithNoteOn` も envelope 通過後 0 倍されるので変更不要。

- [ ] **Step 4: Add envelope-specific XCTest**

```swift
func testReleaseFadesOutGradually() {
    // release を 50ms = 2400 sample に設定。noteOff 直後の数 sample は非ゼロ、
    // release 完了後 (~3000 sample 後) は完全に 0 のはず。
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(1.0)
    kernel.setAttack(seconds: 0.001)
    kernel.setDecay(seconds: 0.001)
    kernel.setSustain(level: 1.0)
    kernel.setRelease(seconds: 0.05)
    kernel.noteOn(midi: 69, velocity: 100)

    var warm = [Float](repeating: 0, count: 512)
    warm.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(512, into: ptr.baseAddress!)
    }
    kernel.noteOff(midi: 69)

    var mid = [Float](repeating: 0, count: 1024)
    mid.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(1024, into: ptr.baseAddress!)
    }
    let mid_peak = mid.reduce(Float(0)) { max($0, abs($1)) }
    XCTAssertGreaterThan(mid_peak, 0.01)  // release 中はまだ鳴っている

    var tail = [Float](repeating: 1, count: 3000)
    tail.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(3000, into: ptr.baseAddress!)
    }
    // tail 末尾 512 sample は完全 0
    for i in 2488..<3000 { XCTAssertEqual(tail[i], 0.0, accuracy: 1e-6) }
}
```

- [ ] **Step 5: ios-gen + ios-build + ios-test**

```
mise run ios-gen && mise run ios-build && mise run ios-test
```
Expected: 既存 14 + 1 = 15 件、すべて PASS。

- [ ] **Step 6: Commit**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm \
        ios/MoireTests/MoireDSPKernelTests.swift
git ai-commit
```

期待例: `Expose ADSR parameters through MoireDSPKernel`

---

### Task 5: iOS UI + AudioEngine

**Goal:** `AudioEngine` に `setAttack/setDecay/setSustain/setRelease` (Swift) ラッパーを追加し、ContentView に 4 つのスライダーを置く。ADSR は AudioEngine の起動時にデフォルト値で初期化される。

**Files:**
- Modify: `ios/Moire/AudioEngine.swift`
- Modify: `ios/Moire/ContentView.swift`

- [ ] **Step 1: AudioEngine.swift に ADSR API を追加**

`AudioEngine` クラス内に以下を追加 (`setFramePosition` の近く):

```swift
func setAttack(seconds: Double) { kernel.setAttack(seconds: seconds) }
func setDecay(seconds: Double) { kernel.setDecay(seconds: seconds) }
func setSustain(level: Double) { kernel.setSustain(level: level) }
func setRelease(seconds: Double) { kernel.setRelease(seconds: seconds) }
```

`init` の中で kernel ローカル値を一度伝搬する (任意。明示的に初期化を見せるために):

```swift
self.kernel = MoireDSPKernel(sampleRate: 48000)
self.kernel.setAttack(seconds: 0.005)
self.kernel.setDecay(seconds: 0.1)
self.kernel.setSustain(level: 0.7)
self.kernel.setRelease(seconds: 0.2)
```

- [ ] **Step 2: ContentView.swift にスライダーを追加**

ContentView の中で ADSR の 4 つの @State を持ち、スライダー UI を Wavetable Picker と鍵盤の間に配置する。値は `.onChange` で AudioEngine に伝搬。範囲は:
- Attack: 0.001...2.0 (linear)
- Decay: 0.001...2.0
- Sustain: 0.0...1.0
- Release: 0.001...3.0

UI スケッチ:

```swift
@State private var attack: Double = 0.005
@State private var decay: Double = 0.1
@State private var sustain: Double = 0.7
@State private var release: Double = 0.2

// VStack 内
GroupBox(label: Text("ADSR")) {
    VStack(alignment: .leading) {
        HStack { Text("A").frame(width: 16); Slider(value: $attack, in: 0.001...2.0); Text(String(format: "%.3fs", attack)).frame(width: 70, alignment: .trailing) }
        HStack { Text("D").frame(width: 16); Slider(value: $decay, in: 0.001...2.0); Text(String(format: "%.3fs", decay)).frame(width: 70, alignment: .trailing) }
        HStack { Text("S").frame(width: 16); Slider(value: $sustain, in: 0.0...1.0); Text(String(format: "%.2f", sustain)).frame(width: 70, alignment: .trailing) }
        HStack { Text("R").frame(width: 16); Slider(value: $release, in: 0.001...3.0); Text(String(format: "%.3fs", release)).frame(width: 70, alignment: .trailing) }
    }
}
.onChange(of: attack) { _, newValue in audioEngine.setAttack(seconds: newValue) }
.onChange(of: decay) { _, newValue in audioEngine.setDecay(seconds: newValue) }
.onChange(of: sustain) { _, newValue in audioEngine.setSustain(level: newValue) }
.onChange(of: release) { _, newValue in audioEngine.setRelease(seconds: newValue) }
```

`.onChange` の上記は Slider 単位ではなく外側に 4 つまとめて配置することで、構造を見やすくする。

`SWIFT_TREAT_WARNINGS_AS_ERRORS` 下で trailing closure が問題になる場合は M4 と同じく `.onChange` を明示的なクロージャ引数 (`_ in`) で書く。

- [ ] **Step 3: ios-gen + ios-build + ios-test**

```
mise run ios-gen && mise run ios-build && mise run ios-test
```
Expected: 既存 15 件すべて PASS、ビルド warnings なし。

- [ ] **Step 4: Commit**

```bash
git add ios/Moire/AudioEngine.swift ios/Moire/ContentView.swift
git ai-commit
```

期待例: `Add ADSR sliders to ContentView`

---

### Task 6: Final smoke + README + CHANGE

**Goal:** すべてのテストを走らせて green を確認、README と CHANGE.md に M5c 完了を反映する。

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: Final sweep**

```
mise run build && mise run test && mise run ios-test
```
Expected: DSP 49 件、iOS 15 件、すべて PASS。

- [ ] **Step 2: Update README Status**

```markdown
- [x] M5a: アンチエイリアシング (バンドリミット mipmap + tri-linear) + loadWavetable RT-race 修正 (`docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md`)
- [x] M5b: ポリフォニー (8 voice voice manager、oldest-first voice stealing) (`docs/superpowers/plans/2026-05-17-moire-m5b-polyphony.md`)
- [x] M5c: ADSR エンベロープ (linear 4 stage、note-off click 除去) (`docs/superpowers/plans/2026-05-17-moire-m5c-adsr.md`)
- [ ] M5d: ユニゾン (per-note voice cluster + detune)
```

- [ ] **Step 3: Prepend CHANGE.md entry**

```markdown
## M5c: ADSR エンベロープ (linear 4 stage、note-off click 除去)

- 2026-05-17 merged from `feature/m5c-adsr`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m5c-adsr.md](docs/superpowers/plans/2026-05-17-moire-m5c-adsr.md)

変更点:

- 新規 `moire::Envelope` クラスを追加。線形 4 stage (Attack / Decay / Sustain / Release) を `tick()` で進める。Main thread は atomic param + pending flag のみを書き換え、RT thread の `tick()` が flag を消費しながら stage を遷移する設計で、非アトミック内部状態 (stage_/level_) を RT thread 専有に保つ
- `Synth::VoiceSlot` に `Envelope envelope` を追加。`renderFrames` は voice 出力に envelope level を乗算し、`envelope.isIdle()` 到達で `active=false` を RT 側から release-store する
- `Synth::noteOff` は即時 active=false ではなく `envelope.noteOff()` で Release stage に遷移させ、`midi_note` は Release 中も保持する。これにより note-off 時の click が消え、Release 中の retrigger も自然な再アタックになる
- `Synth` / `MoireDSPKernel` に `setAttack:` / `setDecay:` / `setSustain:` / `setRelease:` API を追加。AudioEngine の Swift ラッパー経由で ContentView の 4 スライダーから操作できる
- 既存 `test_synth.cpp` を envelope-aware に書き換え (release を 0.0001s に設定して即時 silence をテスト)、envelope 固有の挙動 (release fade、retrigger、attack ramp、allNotesOff broadcast) のテストを 4 件追加
- DSP 49 件 + iOS 15 件すべて PASS、`-Werror` clean
- 既知トレードオフ: Sustain 中に setSustain 値を変えても、現在の note の sustain level には反映されず、次の Attack→Decay 遷移で初めて反映される (cached_sustain は Decay 開始時にキャプチャする実装のため)

```

- [ ] **Step 4: Commit**

```bash
git add README.md CHANGE.md docs/superpowers/plans/2026-05-17-moire-m5c-adsr.md
git ai-commit
```

期待例: `Document M5c ADSR envelope completion`

---

## Notes / Out of Scope

- 指数 (exponential) エンベロープは見送り、線形のみ。聴感上、A/R はやや「直線的」に感じるが、最初は単純さを優先
- Velocity → envelope amplitude scaling も見送り。`noteOn(midi, velocity)` の velocity は引き続き未使用
- LFO による envelope param モジュレーションも見送り
- Sustain level の動的反映 (Sustain 中に slider を動かすとリアルタイムで level が変わる、というのは UX 的には欲しいが、現実装の `cached_sustain` パターンでは next Attack→Decay まで反映されない。実装難度は低いが M5c の hands-on 体験に直接効かないので保留)
- ユニゾン (per-note voice cluster + detune + stereo spread) は **M5d** に分離
- Soft clipper、AUv3 化、フィルター、モジュレーションルーティングはより先の milestone
