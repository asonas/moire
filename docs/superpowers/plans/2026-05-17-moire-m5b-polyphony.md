# M5b: Polyphony (Voice Manager) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 8 ボイスのポリフォニーをサポートし、複数 MIDI ノートを同時発音できるようにする。共有 wavetable storage で voice 間の mipmap 重複コピーを避ける。

**Architecture:**
- DSP 側: `WavetableOscillator` 内部の状態を 2 つのレイヤーに分解する。`WavetableStore` (snapshot 二面 + `std::atomic<active_index>`、共有可能) と `WavetableVoice` (phase / phase_increment / frame_position / sample_rate)。`processSample` は `const WavetableStore&` を引数に取る。`WavetableOscillator` は両者を内蔵する薄いラッパーとして残し既存 API/テストを温存する。
- 新規 `Synth` クラス: 8 個の `VoiceState { WavetableVoice voice; std::atomic<bool> active; int midi_note; std::uint64_t start_tick; }` と 1 つの `WavetableStore` を持つ。`noteOn(midi, velocity)` でアイドル voice を探し (なければ最古 `start_tick` を盗む)、`midi_note` と frequency を設定してから `active.store(true, release)` で公開する。`noteOff(midi)` で対応 voice を `active.store(false, release)`。`renderFrames` は active voice を `acquire` で確認して和算する。Voice 停止時の click は M5c で ADSR を入れるまでの既知トレードオフ。
- iOS 側: `MoireDSPKernel` が `WavetableOscillator` の代わりに `moire::Synth` を保持。`setFrequency` / `resetPhase` を廃止し `noteOn:velocity:` / `noteOff:` / `allNotesOff` を追加 (setGain はマスター gain として残存)。`AudioEngine` は `HeldNotes` 経由の last-note 振り分けをやめて、`noteOn` / `noteOff` をそのまま kernel に渡す。`MoireTests/HeldNotesTests` は polyphony モードで意味が変わるため削除 (MIDINote は freq 変換用に残す)。

**Tech Stack:** C++20 / doctest / `std::atomic` / Swift 5.10 / XCTest

---

## File Structure

**DSP (C++):**
- Create: `dsp/include/moire/wavetable_store.hpp` — `TableSnapshot` 定義 + `WavetableStore` クラス (loadWavetable + activeIndex + snapshot accessor)
- Create: `dsp/src/wavetable_store.cpp` — 実装
- Create: `dsp/tests/test_wavetable_store.cpp` — load + active swap + concurrent load テスト
- Create: `dsp/include/moire/wavetable_voice.hpp` — `WavetableVoice` クラス (phase / setFrequency / setFramePosition / resetPhase / processSample(const WavetableStore&))
- Create: `dsp/src/wavetable_voice.cpp`
- Create: `dsp/tests/test_wavetable_voice.cpp` — sine RMS, frame blend, etc. を新 API で再現
- Create: `dsp/include/moire/synth.hpp` — `Synth` クラス (8 voices, noteOn/noteOff/allNotesOff/renderFrames)
- Create: `dsp/src/synth.cpp`
- Create: `dsp/tests/test_synth.cpp` — 単音、複音、voice stealing、same-note retrigger、allNotesOff、wavetable load 反映、concurrent renderFrames vs noteOn
- Modify: `dsp/include/moire/oscillator.hpp` — `WavetableOscillator` を `WavetableStore` + `WavetableVoice` の薄いラッパーに置換 (API 不変)
- Modify: `dsp/src/oscillator.cpp` — 委譲のみ
- Modify: `dsp/CMakeLists.txt` — `src/wavetable_store.cpp` `src/wavetable_voice.cpp` `src/synth.cpp` を追加
- Modify: `dsp/tests/CMakeLists.txt` — 新 test ソース 3 件を追加

**iOS:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h` — `setFrequency` / `resetPhase` を削除、`noteOn:velocity:` / `noteOff:` / `allNotesOff` を追加
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm` — `moire::Synth` に切り替え
- Modify: `ios/Moire/AudioEngine.swift` — `HeldNotes` を経由しなくする (kernel に直接渡す)、初期 gain=1.0、`currentNote` プロパティ削除 (用途消失)
- Modify: `ios/MoireTests/MoireDSPKernelTests.swift` — setFrequency 系テストを noteOn/noteOff/poly 系に書き換え
- Delete: `ios/MoireTests/HeldNotesTests.swift` — last-note priority 仕様が無くなったため
- Modify (optional): `ios/Moire/HeldNotes.swift` — 不要になれば削除 (MainActor からの使用元が消える)
- Modify: `ios/Moire/ContentView.swift` — 既存ピアノキー UI はそのまま `audioEngine.noteOn/noteOff` を叩く。`currentNote` 表示があれば削除

**Docs:**
- Modify: `README.md` — Status M5b を `[x]` に
- Modify: `CHANGE.md` — M5b エントリ追加

---

### Task 1: WavetableStore extraction (structural)

**Goal:** `TableSnapshot` 定義と `loadWavetable` / `active_index_` / `numFrames` を `WavetableStore` クラスに切り出す。`WavetableOscillator` は内部に `WavetableStore store_` を持ち既存 API は全部委譲する。既存テスト 25 件は変更不要で通る。

**Files:**
- Create: `dsp/include/moire/wavetable_store.hpp`
- Create: `dsp/src/wavetable_store.cpp`
- Create: `dsp/tests/test_wavetable_store.cpp`
- Modify: `dsp/include/moire/oscillator.hpp`
- Modify: `dsp/src/oscillator.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: Create wavetable_store.hpp**

```cpp
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

#include "moire/frame_constants.hpp"
#include "moire/mipmap.hpp"

namespace moire {

struct TableSnapshot {
  std::vector<FrameMipmap> frames;
  std::size_t num_frames = 0;
};

// 共有可能な wavetable storage。
// 1 つの main thread (writer) と複数の RT thread (reader) を想定する。
// release/acquire で 2 面スナップショットを安全に切り替える。
class WavetableStore {
public:
  WavetableStore() = default;
  WavetableStore(const WavetableStore&) = delete;
  WavetableStore& operator=(const WavetableStore&) = delete;
  WavetableStore(WavetableStore&&) = delete;
  WavetableStore& operator=(WavetableStore&&) = delete;

  // main thread のみ。num_frames が無効なら active snapshot を空にする。
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;

  // RT thread から呼ぶ。最新公開済みスナップショットへの参照を返す。
  std::size_t activeIndex() const noexcept {
    return active_index_.load(std::memory_order_acquire);
  }
  const TableSnapshot& snapshot(std::size_t i) const noexcept { return tables_[i]; }
  std::size_t numFrames() const noexcept {
    return snapshot(activeIndex()).num_frames;
  }

private:
  std::array<TableSnapshot, 2> tables_;
  std::atomic<std::size_t> active_index_{0};
};

}  // namespace moire
```

- [ ] **Step 2: Create wavetable_store.cpp**

```cpp
#include "moire/wavetable_store.hpp"

#include <span>

namespace moire {

void WavetableStore::loadWavetable(std::span<const float> data,
                                   std::size_t num_frames) noexcept {
  constexpr std::size_t N = kFrameSize;
  const std::size_t expected = num_frames * N;
  const std::size_t active = active_index_.load(std::memory_order_relaxed);
  const std::size_t inactive = 1 - active;
  TableSnapshot& dst = tables_[inactive];

  if (num_frames == 0 || num_frames > kMaxFrames || data.size() < expected) {
    dst.frames.clear();
    dst.num_frames = 0;
  } else {
    dst.frames.resize(num_frames);
    for (std::size_t f = 0; f < num_frames; ++f) {
      std::span<const float> frame_in{data.data() + f * N, N};
      build_band_limited_frame(frame_in, dst.frames[f]);
    }
    dst.num_frames = num_frames;
  }

  active_index_.store(inactive, std::memory_order_release);
}

}  // namespace moire
```

- [ ] **Step 3: Refactor oscillator.hpp**

```cpp
#pragma once

#include <atomic>
#include <cstddef>
#include <span>

#include "moire/frame_constants.hpp"
#include "moire/wavetable_store.hpp"

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = moire::kFrameSize;
  static constexpr std::size_t kMaxFrames = moire::kMaxFrames;

  WavetableOscillator();

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  void setFramePosition(double position) noexcept;

  float processSample() noexcept;
  void resetPhase() noexcept;

  std::size_t numFrames() const noexcept { return store_.numFrames(); }

private:
  WavetableStore store_;
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};

}  // namespace moire
```

- [ ] **Step 4: Refactor oscillator.cpp**

```cpp
#include "moire/oscillator.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "moire/mipmap.hpp"

namespace moire {

WavetableOscillator::WavetableOscillator() = default;

void WavetableOscillator::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableOscillator::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

void WavetableOscillator::loadWavetable(std::span<const float> data,
                                        std::size_t num_frames) noexcept {
  store_.loadWavetable(data, num_frames);
  frame_position_.store(0.0, std::memory_order_relaxed);
}

void WavetableOscillator::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableOscillator::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableOscillator::processSample() noexcept {
  const std::size_t i = store_.activeIndex();
  const TableSnapshot& snap = store_.snapshot(i);
  if (snap.num_frames == 0) return 0.0f;

  const double phi_inc = phase_increment_.load(std::memory_order_relaxed);
  const double phi_abs = std::abs(phi_inc);
  double level_f = 0.0;
  if (phi_abs > 0.0) {
    level_f = std::log2(static_cast<double>(kFrameSize) * phi_abs);
  }
  level_f = std::clamp(level_f, 0.0, static_cast<double>(kNumMipLevels - 1));
  const std::size_t l0 = static_cast<std::size_t>(level_f);
  const std::size_t l1 = std::min(l0 + 1, kNumMipLevels - 1);
  const float lblend = static_cast<float>(level_f - static_cast<double>(l0));

  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  auto lerp_phase = [&](const std::array<float, kFrameSize>& lvl) noexcept {
    return lvl[i0] * (1.0f - frac) + lvl[i1] * frac;
  };

  const float f0l0 = lerp_phase(snap.frames[f0].levels[l0]);
  const float f1l0 = lerp_phase(snap.frames[f1].levels[l0]);
  const float f0l1 = lerp_phase(snap.frames[f0].levels[l1]);
  const float f1l1 = lerp_phase(snap.frames[f1].levels[l1]);
  const float frame_blend_l0 = f0l0 * (1.0f - fblend) + f1l0 * fblend;
  const float frame_blend_l1 = f0l1 * (1.0f - fblend) + f1l1 * fblend;
  const float out = frame_blend_l0 * (1.0f - lblend) + frame_blend_l1 * lblend;

  phase_ += phi_inc;
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
```

- [ ] **Step 5: Add WavetableStore tests**

`dsp/tests/test_wavetable_store.cpp`:

```cpp
#include <doctest/doctest.h>
#include <moire/sine_table.hpp>
#include <moire/wavetable_store.hpp>

#include <atomic>
#include <thread>
#include <vector>

TEST_CASE("WavetableStore: default has zero frames") {
  moire::WavetableStore store;
  CHECK(store.numFrames() == 0);
}

TEST_CASE("WavetableStore: loadWavetable publishes the new snapshot") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);
  CHECK(store.numFrames() == 1);
  const auto i = store.activeIndex();
  CHECK(store.snapshot(i).num_frames == 1);
  CHECK(store.snapshot(i).frames.size() == 1);
}

TEST_CASE("WavetableStore: invalid load empties snapshot") {
  moire::WavetableStore store;
  std::vector<float> tiny(10, 0.0f);
  store.loadWavetable(tiny, 1);  // データが足りない
  CHECK(store.numFrames() == 0);
}

TEST_CASE("WavetableStore: concurrent loadWavetable vs reader stays consistent") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  std::vector<float> two(2 * moire::kFrameSize);
  for (std::size_t i = 0; i < moire::kFrameSize; ++i) {
    two[i] = 0.5f;
    two[moire::kFrameSize + i] = -0.5f;
  }
  store.loadWavetable(sine, 1);

  std::atomic<bool> stop{false};
  std::thread loader([&] {
    int i = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      if (i % 2 == 0) store.loadWavetable(sine, 1);
      else store.loadWavetable(two, 2);
      ++i;
    }
  });

  bool ok = true;
  for (int i = 0; i < 100000; ++i) {
    const auto idx = store.activeIndex();
    const auto& snap = store.snapshot(idx);
    if (snap.num_frames != 0 && snap.frames.size() != snap.num_frames) {
      ok = false;
      break;
    }
  }
  stop.store(true, std::memory_order_relaxed);
  loader.join();
  CHECK(ok);
}
```

- [ ] **Step 6: Wire CMake**

`dsp/CMakeLists.txt` の `moire_dsp` ターゲットに `src/wavetable_store.cpp` を追加、HEADER_FILE_ONLY ブロックに `wavetable_store.hpp` を追加。
`dsp/tests/CMakeLists.txt` の `moire_tests` に `test_wavetable_store.cpp` を追加。

- [ ] **Step 7: Run and commit**

```
mise run build && mise run test
```
Expected: 25 + 4 = 29 test cases、すべて PASS、`-Werror` clean。

```
git add dsp/include/moire/wavetable_store.hpp dsp/src/wavetable_store.cpp \
        dsp/tests/test_wavetable_store.cpp dsp/include/moire/oscillator.hpp \
        dsp/src/oscillator.cpp dsp/CMakeLists.txt dsp/tests/CMakeLists.txt
git ai-commit
```

期待例: `Extract WavetableStore from oscillator for shared snapshot ownership`

---

### Task 2: WavetableVoice extraction (structural)

**Goal:** WavetableOscillator から phase / sample_rate / phase_increment / frame_position / processSample / resetPhase / setFrequency / setFramePosition / setSampleRate を抽出して `WavetableVoice` クラスにする。processSample は `const WavetableStore&` を引数にとる。WavetableOscillator は WavetableStore + WavetableVoice を内蔵してすべて委譲する (API 不変)。

**Files:**
- Create: `dsp/include/moire/wavetable_voice.hpp`
- Create: `dsp/src/wavetable_voice.cpp`
- Create: `dsp/tests/test_wavetable_voice.cpp`
- Modify: `dsp/include/moire/oscillator.hpp`
- Modify: `dsp/src/oscillator.cpp`
- Modify: `dsp/CMakeLists.txt`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: Create wavetable_voice.hpp**

```cpp
#pragma once

#include <atomic>
#include <cstddef>

#include "moire/frame_constants.hpp"
#include "moire/wavetable_store.hpp"

namespace moire {

class WavetableVoice {
public:
  WavetableVoice() = default;

  void setSampleRate(double sr) noexcept;
  void setFrequency(double hz) noexcept;
  void setFramePosition(double position) noexcept;
  void resetPhase() noexcept;

  // RT thread から呼ぶ。store の active snapshot を tri-linear で参照する。
  float processSample(const WavetableStore& store) noexcept;

private:
  double sample_rate_ = 48000.0;
  double phase_ = 0.0;
  std::atomic<double> phase_increment_{0.0};
  std::atomic<double> frame_position_{0.0};
};

}  // namespace moire
```

- [ ] **Step 2: Create wavetable_voice.cpp**

`dsp/src/oscillator.cpp` 内の processSample 本体ロジックを丸ごとここに移し、`const WavetableStore&` 経由で snapshot を読む形に置き換える:

```cpp
#include "moire/wavetable_voice.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "moire/mipmap.hpp"

namespace moire {

void WavetableVoice::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void WavetableVoice::setFrequency(double hz) noexcept {
  if (hz < 0.0) hz = 0.0;
  phase_increment_.store(hz / sample_rate_, std::memory_order_relaxed);
}

void WavetableVoice::setFramePosition(double position) noexcept {
  frame_position_.store(position, std::memory_order_relaxed);
}

void WavetableVoice::resetPhase() noexcept {
  phase_ = 0.0;
}

float WavetableVoice::processSample(const WavetableStore& store) noexcept {
  const std::size_t i = store.activeIndex();
  const TableSnapshot& snap = store.snapshot(i);
  if (snap.num_frames == 0) return 0.0f;

  const double phi_inc = phase_increment_.load(std::memory_order_relaxed);
  const double phi_abs = std::abs(phi_inc);
  double level_f = 0.0;
  if (phi_abs > 0.0) {
    level_f = std::log2(static_cast<double>(kFrameSize) * phi_abs);
  }
  level_f = std::clamp(level_f, 0.0, static_cast<double>(kNumMipLevels - 1));
  const std::size_t l0 = static_cast<std::size_t>(level_f);
  const std::size_t l1 = std::min(l0 + 1, kNumMipLevels - 1);
  const float lblend = static_cast<float>(level_f - static_cast<double>(l0));

  const double max_pos = static_cast<double>(snap.num_frames - 1);
  double pos = frame_position_.load(std::memory_order_relaxed);
  pos = std::clamp(pos, 0.0, max_pos);
  const std::size_t f0 = static_cast<std::size_t>(pos);
  const std::size_t f1 = std::min(f0 + 1, snap.num_frames - 1);
  const float fblend = static_cast<float>(pos - static_cast<double>(f0));

  const double idx_f = phase_ * static_cast<double>(kFrameSize);
  const std::size_t i0 = static_cast<std::size_t>(idx_f) % kFrameSize;
  const std::size_t i1 = (i0 + 1) % kFrameSize;
  const float frac = static_cast<float>(idx_f - static_cast<double>(i0));

  auto lerp_phase = [&](const std::array<float, kFrameSize>& lvl) noexcept {
    return lvl[i0] * (1.0f - frac) + lvl[i1] * frac;
  };

  const float f0l0 = lerp_phase(snap.frames[f0].levels[l0]);
  const float f1l0 = lerp_phase(snap.frames[f1].levels[l0]);
  const float f0l1 = lerp_phase(snap.frames[f0].levels[l1]);
  const float f1l1 = lerp_phase(snap.frames[f1].levels[l1]);
  const float frame_blend_l0 = f0l0 * (1.0f - fblend) + f1l0 * fblend;
  const float frame_blend_l1 = f0l1 * (1.0f - fblend) + f1l1 * fblend;
  const float out = frame_blend_l0 * (1.0f - lblend) + frame_blend_l1 * lblend;

  phase_ += phi_inc;
  while (phase_ >= 1.0) phase_ -= 1.0;
  while (phase_ < 0.0) phase_ += 1.0;
  return out;
}

}  // namespace moire
```

- [ ] **Step 3: WavetableOscillator を WavetableStore + WavetableVoice の委譲に置換**

`dsp/include/moire/oscillator.hpp`:

```cpp
#pragma once

#include <cstddef>
#include <span>

#include "moire/frame_constants.hpp"
#include "moire/wavetable_store.hpp"
#include "moire/wavetable_voice.hpp"

namespace moire {

class WavetableOscillator {
public:
  static constexpr std::size_t kFrameSize = moire::kFrameSize;
  static constexpr std::size_t kMaxFrames = moire::kMaxFrames;

  WavetableOscillator() = default;

  void setSampleRate(double sr) noexcept { voice_.setSampleRate(sr); }
  void setFrequency(double hz) noexcept { voice_.setFrequency(hz); }
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept {
    store_.loadWavetable(data, num_frames);
    voice_.setFramePosition(0.0);
  }
  void setFramePosition(double position) noexcept { voice_.setFramePosition(position); }
  void resetPhase() noexcept { voice_.resetPhase(); }

  float processSample() noexcept { return voice_.processSample(store_); }
  std::size_t numFrames() const noexcept { return store_.numFrames(); }

private:
  WavetableStore store_;
  WavetableVoice voice_;
};

}  // namespace moire
```

`dsp/src/oscillator.cpp` は実装不要 (全部 inline 委譲)。空ファイルを削除するか、`#include "moire/oscillator.hpp"` のみ残してビルド対象に保持する。安全策: ファイルは残して `#include "moire/oscillator.hpp"` 1 行に。CMake の `moire_dsp` から削除しても良い (好みで)。本タスクでは「ファイルを残し中身を 1 行に」。

- [ ] **Step 4: Add WavetableVoice tests**

`dsp/tests/test_wavetable_voice.cpp` を新規作成:

```cpp
#include <doctest/doctest.h>
#include <moire/sine_table.hpp>
#include <moire/wavetable_store.hpp>
#include <moire/wavetable_voice.hpp>

#include <cmath>

TEST_CASE("WavetableVoice: default outputs zero with empty store") {
  moire::WavetableStore store;
  moire::WavetableVoice v;
  for (int i = 0; i < 100; ++i) {
    CHECK(v.processSample(store) == 0.0f);
  }
}

TEST_CASE("WavetableVoice: 440Hz sine RMS ≈ 0.707") {
  moire::WavetableStore store;
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  store.loadWavetable(sine, 1);

  moire::WavetableVoice v;
  v.setSampleRate(48000.0);
  v.setFrequency(440.0);

  constexpr int n = 48000;
  double sum_sq = 0.0;
  for (int i = 0; i < n; ++i) {
    const float s = v.processSample(store);
    sum_sq += static_cast<double>(s) * s;
  }
  const double rms = std::sqrt(sum_sq / n);
  CHECK(rms == doctest::Approx(0.7071).epsilon(1e-3));
}
```

- [ ] **Step 5: Wire CMake**

`dsp/CMakeLists.txt` に `src/wavetable_voice.cpp` を追加 (`src/oscillator.cpp` は残して空のままでも、削除しても良い — ここでは「残す」)。HEADER_FILE_ONLY ブロックに `wavetable_voice.hpp` を追加。
`dsp/tests/CMakeLists.txt` に `test_wavetable_voice.cpp` を追加。

- [ ] **Step 6: Run and commit**

```
mise run build && mise run test
```
Expected: 29 + 2 = 31 test cases、`-Werror` clean。既存 oscillator テスト・antialias テスト・mipmap テストは API 不変なので通る。

```
git ai-commit
```

期待例: `Extract WavetableVoice for per-voice phase state`

---

### Task 3: Synth class (behavioral, polyphony)

**Goal:** 8 voice の Synth クラスを追加する。`noteOn(midi, velocity)` は対応する周波数を計算してアイドル voice に割り当て、満杯なら最古 voice を盗む。`noteOff(midi)` は対応 voice を `active=false` に、`allNotesOff` は全 voice を deactivate する。`renderFrames` は active voice を和算する。Wavetable は 1 つの shared store にロードされ全 voice が参照する。

**Files:**
- Create: `dsp/include/moire/synth.hpp`
- Create: `dsp/src/synth.cpp`
- Modify: `dsp/CMakeLists.txt`

- [ ] **Step 1: Create synth.hpp**

```cpp
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

#include "moire/wavetable_store.hpp"
#include "moire/wavetable_voice.hpp"

namespace moire {

class Synth {
public:
  static constexpr std::size_t kNumVoices = 8;

  Synth();

  // Main thread から呼ぶ。
  void setSampleRate(double sr) noexcept;
  void loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept;
  void setFramePosition(double position) noexcept;
  std::size_t numFrames() const noexcept { return store_.numFrames(); }

  // MIDI イベント (main thread)
  // midi: 0..127 ノート番号。velocity: 0..127、M5b では未使用 (M5c で ADSR に渡す)。
  void noteOn(int midi, int velocity) noexcept;
  void noteOff(int midi) noexcept;
  void allNotesOff() noexcept;

  // 現在 active なボイス数 (テスト/UI 用)
  std::size_t activeVoiceCount() const noexcept;

  // RT thread。frameCount サンプル分を out[] に和算で書き出す。
  void renderFrames(std::uint32_t frameCount, float* out) noexcept;

private:
  struct VoiceSlot {
    WavetableVoice voice;
    std::atomic<bool> active{false};
    int midi_note = -1;        // main thread only
    std::uint64_t start_tick = 0;  // main thread only
  };

  // アイドル voice を返す。なければ最古 start_tick の voice を返す。
  VoiceSlot& allocateVoice() noexcept;
  // 指定 midi で active な voice を探す (なければ nullptr)
  VoiceSlot* findActiveByNote(int midi) noexcept;

  WavetableStore store_;
  double sample_rate_ = 48000.0;
  std::array<VoiceSlot, kNumVoices> voices_;
  std::uint64_t tick_counter_ = 0;  // main thread only
};

}  // namespace moire
```

- [ ] **Step 2: Create synth.cpp**

```cpp
#include "moire/synth.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace moire {

namespace {

double midi_to_hz(int midi) noexcept {
  // 12-TET, A4 = 69 = 440 Hz
  return 440.0 * std::pow(2.0, (static_cast<double>(midi) - 69.0) / 12.0);
}

}  // namespace

Synth::Synth() {
  for (auto& v : voices_) {
    v.voice.setSampleRate(sample_rate_);
  }
}

void Synth::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
  for (auto& v : voices_) v.voice.setSampleRate(sample_rate_);
}

void Synth::loadWavetable(std::span<const float> data, std::size_t num_frames) noexcept {
  store_.loadWavetable(data, num_frames);
  for (auto& v : voices_) v.voice.setFramePosition(0.0);
}

void Synth::setFramePosition(double position) noexcept {
  for (auto& v : voices_) v.voice.setFramePosition(position);
}

Synth::VoiceSlot& Synth::allocateVoice() noexcept {
  // 1) 完全アイドル (active=false かつ midi_note==-1) を優先
  // 2) 次に active=false かつ midi が残っているもの (= note-off 済み)
  // 3) 最後に active=true の最古 start_tick を盗む
  VoiceSlot* idle = nullptr;
  VoiceSlot* released = nullptr;
  VoiceSlot* oldest = &voices_[0];
  for (auto& v : voices_) {
    const bool a = v.active.load(std::memory_order_relaxed);
    if (!a && v.midi_note == -1) {
      idle = &v;
      break;
    }
    if (!a && released == nullptr) released = &v;
    if (a && v.start_tick < oldest->start_tick) oldest = &v;
  }
  if (idle) return *idle;
  if (released) return *released;
  return *oldest;
}

Synth::VoiceSlot* Synth::findActiveByNote(int midi) noexcept {
  for (auto& v : voices_) {
    if (v.midi_note == midi && v.active.load(std::memory_order_relaxed)) return &v;
  }
  return nullptr;
}

void Synth::noteOn(int midi, int /*velocity*/) noexcept {
  if (midi < 0 || midi > 127) return;
  // 同じ note が既に鳴っている場合は voice を再利用 (再トリガ)。
  if (VoiceSlot* existing = findActiveByNote(midi)) {
    existing->voice.setFrequency(midi_to_hz(midi));
    existing->start_tick = ++tick_counter_;
    return;
  }
  VoiceSlot& slot = allocateVoice();
  // active=false の状態で全パラメータをセットしてから release で公開する。
  slot.active.store(false, std::memory_order_relaxed);
  slot.midi_note = midi;
  slot.start_tick = ++tick_counter_;
  slot.voice.setFrequency(midi_to_hz(midi));
  slot.active.store(true, std::memory_order_release);
}

void Synth::noteOff(int midi) noexcept {
  for (auto& v : voices_) {
    if (v.midi_note == midi && v.active.load(std::memory_order_relaxed)) {
      v.active.store(false, std::memory_order_release);
      v.midi_note = -1;  // M5c で ADSR release を入れるまでは即座に解放
    }
  }
}

void Synth::allNotesOff() noexcept {
  for (auto& v : voices_) {
    v.active.store(false, std::memory_order_release);
    v.midi_note = -1;
  }
}

std::size_t Synth::activeVoiceCount() const noexcept {
  std::size_t count = 0;
  for (const auto& v : voices_) {
    if (v.active.load(std::memory_order_relaxed)) ++count;
  }
  return count;
}

void Synth::renderFrames(std::uint32_t frameCount, float* out) noexcept {
  for (std::uint32_t i = 0; i < frameCount; ++i) {
    float sum = 0.0f;
    for (auto& v : voices_) {
      if (v.active.load(std::memory_order_acquire)) {
        sum += v.voice.processSample(store_);
      }
    }
    out[i] = sum;
  }
}

}  // namespace moire
```

- [ ] **Step 3: Wire CMake**

`dsp/CMakeLists.txt` に `src/synth.cpp` 追加、`synth.hpp` を HEADER_FILE_ONLY ブロックに追加。

- [ ] **Step 4: Run build (tests not yet, Task 4 adds them)**

```
mise run build
```
Expected: ビルド clean、既存 31 テストは引き続き PASS。

- [ ] **Step 5: Commit**

```
git ai-commit
```

期待例: `Add polyphonic Synth with 8 voices and oldest-first stealing`

---

### Task 4: Synth tests

**Goal:** Synth の挙動を網羅的にテストする。単音、複音、voice stealing、same-note 再トリガ、allNotesOff、wavetable load の voice 反映、concurrent renderFrames vs noteOn。

**Files:**
- Create: `dsp/tests/test_synth.cpp`
- Modify: `dsp/tests/CMakeLists.txt`

- [ ] **Step 1: Add to CMakeLists**

`dsp/tests/CMakeLists.txt` の `moire_tests` に `test_synth.cpp` を追加。

- [ ] **Step 2: Write tests**

```cpp
#include <doctest/doctest.h>
#include <moire/sine_table.hpp>
#include <moire/synth.hpp>

#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

TEST_CASE("Synth: default has no active voice and outputs silence") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  CHECK(synth.activeVoiceCount() == 0);
  std::vector<float> buf(256, 1.0f);
  synth.renderFrames(256, buf.data());
  for (float s : buf) CHECK(s == 0.0f);
}

TEST_CASE("Synth: noteOn produces non-zero output once a wavetable is loaded") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);  // A4 = 440 Hz
  CHECK(synth.activeVoiceCount() == 1);

  std::vector<float> buf(1024, 0.0f);
  synth.renderFrames(1024, buf.data());
  double sum_sq = 0.0;
  for (float s : buf) sum_sq += static_cast<double>(s) * s;
  CHECK(sum_sq > 0.0);
}

TEST_CASE("Synth: noteOff stops the corresponding voice") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  synth.noteOn(69, 100);
  synth.noteOff(69);
  CHECK(synth.activeVoiceCount() == 0);

  std::vector<float> buf(256, 1.0f);
  synth.renderFrames(256, buf.data());
  for (float s : buf) CHECK(s == 0.0f);
}

TEST_CASE("Synth: polyphonic multi-note playback sums voices") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  // C major triad
  synth.noteOn(60, 100);
  synth.noteOn(64, 100);
  synth.noteOn(67, 100);
  CHECK(synth.activeVoiceCount() == 3);

  std::vector<float> buf(2048, 0.0f);
  synth.renderFrames(2048, buf.data());
  // 単音のときより和音のほうがピーク振幅が大きい (ほとんどの位相で和)
  float peak = 0.0f;
  for (float s : buf) peak = std::max(peak, std::abs(s));
  CHECK(peak > 1.0f);  // 単音 sine は ±1、3 音和なら 1 を超える瞬間が必ずある
}

TEST_CASE("Synth: 9th note steals the oldest voice") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  for (int midi = 60; midi < 60 + 8; ++midi) synth.noteOn(midi, 100);
  CHECK(synth.activeVoiceCount() == 8);

  synth.noteOn(80, 100);  // 9 個目: 最古 (midi=60) が盗まれる
  CHECK(synth.activeVoiceCount() == 8);

  // 最古ノート 60 の noteOff は何もしない (もう active でない)
  synth.noteOff(60);
  CHECK(synth.activeVoiceCount() == 8);
  // 80 の noteOff で voice が 1 つ消える
  synth.noteOff(80);
  CHECK(synth.activeVoiceCount() == 7);
}

TEST_CASE("Synth: same-note retrigger reuses the existing voice") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  synth.noteOn(60, 100);
  CHECK(synth.activeVoiceCount() == 1);
  synth.noteOn(60, 120);  // 再トリガ
  CHECK(synth.activeVoiceCount() == 1);

  synth.noteOff(60);
  CHECK(synth.activeVoiceCount() == 0);
}

TEST_CASE("Synth: allNotesOff silences all voices") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  for (int midi = 60; midi < 60 + 5; ++midi) synth.noteOn(midi, 100);
  CHECK(synth.activeVoiceCount() == 5);
  synth.allNotesOff();
  CHECK(synth.activeVoiceCount() == 0);

  std::vector<float> buf(256, 1.0f);
  synth.renderFrames(256, buf.data());
  for (float s : buf) CHECK(s == 0.0f);
}

TEST_CASE("Synth: loadWavetable propagates to all voices via shared store") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  // 最初は空テーブル -> 鳴らしても無音
  synth.noteOn(60, 100);
  std::vector<float> buf(256, 1.0f);
  synth.renderFrames(256, buf.data());
  for (float s : buf) CHECK(s == 0.0f);

  // wavetable load 後は鳴る
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);
  for (float& s : buf) s = 0.0f;
  synth.renderFrames(256, buf.data());
  double sum_sq = 0.0;
  for (float s : buf) sum_sq += static_cast<double>(s) * s;
  CHECK(sum_sq > 0.0);
}

TEST_CASE("Synth: concurrent renderFrames vs noteOn stays finite") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  std::atomic<bool> stop{false};
  std::thread mutator([&] {
    int i = 0;
    while (!stop.load(std::memory_order_relaxed)) {
      const int midi = 60 + (i % 12);
      if (i % 2 == 0) synth.noteOn(midi, 100);
      else synth.noteOff(midi);
      ++i;
    }
  });

  bool ok = true;
  std::vector<float> buf(256, 0.0f);
  for (int iter = 0; iter < 5000; ++iter) {
    synth.renderFrames(256, buf.data());
    for (float s : buf) {
      if (!std::isfinite(s)) { ok = false; break; }
    }
    if (!ok) break;
  }
  stop.store(true, std::memory_order_relaxed);
  mutator.join();
  CHECK(ok);
}
```

- [ ] **Step 3: Run and commit**

```
mise run build && mise run test
```
Expected: 31 + 9 = 40 test cases、`-Werror` clean。

```
git ai-commit
```

期待例: `Add Synth tests for polyphony, voice stealing, and concurrent safety`

---

### Task 5: iOS kernel polyphonic API

**Goal:** `MoireDSPKernel` を `moire::Synth` ベースに切り替え、`setFrequency` / `resetPhase` を削除して `noteOn:velocity:` / `noteOff:` / `allNotesOff` を追加する。setGain と loadWavetable / setFramePosition / numFrames / renderFrames は据え置き。XCTest の setFrequency を使っていたケースを note-based に書き換える。

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/MoireTests/MoireDSPKernelTests.swift`

- [ ] **Step 1: Update MoireDSPKernel.h**

```objc
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// moire::Synth を内包する Obj-C++ ブリッジ。
/// Swift から見える API: init / setGain / loadWavetableFromFile / setFramePosition /
///   numFrames / noteOn:velocity: / noteOff: / allNotesOff / renderFrames:into:。
@interface MoireDSPKernel : NSObject

- (instancetype)initWithSampleRate:(double)sampleRate NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)setGain:(float)gain;

- (BOOL)loadWavetableFromFile:(NSString *)path NS_SWIFT_NAME(loadWavetable(fromFile:));

- (void)setFramePosition:(double)position;

@property (nonatomic, readonly) NSUInteger numFrames;

// MIDI 入力。midi: 0..127、velocity: 0..127 (M5b では未使用)。
- (void)noteOn:(uint8_t)midi velocity:(uint8_t)velocity NS_SWIFT_NAME(noteOn(midi:velocity:));
- (void)noteOff:(uint8_t)midi NS_SWIFT_NAME(noteOff(midi:));
- (void)allNotesOff;

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer NS_SWIFT_NAME(renderFrames(_:into:));

@end

NS_ASSUME_NONNULL_END
```

- [ ] **Step 2: Update MoireDSPKernel.mm**

```objc
#import "MoireDSPKernel.h"

#include <moire/sine_table.hpp>
#include <moire/synth.hpp>
#include <moire/wav_io.hpp>

#include <atomic>
#include <memory>
#include <string_view>
#include <vector>

@implementation MoireDSPKernel {
    std::unique_ptr<moire::Synth> _synth;
    double _sampleRate;
    std::atomic<float> _gain;
}

- (instancetype)initWithSampleRate:(double)sampleRate {
    self = [super init];
    if (self) {
        _sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
        _synth = std::make_unique<moire::Synth>();
        _synth->setSampleRate(_sampleRate);
        const auto table = moire::generate_sine_table(moire::kFrameSize);
        _synth->loadWavetable(table, 1);
        _gain.store(1.0f, std::memory_order_relaxed);
    }
    return self;
}

- (void)setGain:(float)gain {
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    _gain.store(gain, std::memory_order_relaxed);
}

- (BOOL)loadWavetableFromFile:(NSString *)path {
    const moire::WavetableData wt =
        moire::read_wavetable(std::string_view([path fileSystemRepresentation]));
    if (wt.samples.empty() || wt.channels == 0) return NO;

    std::vector<float> mono;
    if (wt.channels == 1) {
        mono = wt.samples;
    } else {
        const std::size_t frames = wt.samples.size() / wt.channels;
        mono.resize(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            float sum = 0.0f;
            for (std::uint16_t c = 0; c < wt.channels; ++c) {
                sum += wt.samples[i * wt.channels + c];
            }
            mono[i] = sum / static_cast<float>(wt.channels);
        }
    }

    std::size_t frame_size = wt.frame_size_hint > 0 ? wt.frame_size_hint
                                                    : moire::kFrameSize;
    if (frame_size == 0 || mono.size() % frame_size != 0) return NO;
    if (frame_size != moire::kFrameSize) return NO;
    const std::size_t num_frames = mono.size() / frame_size;
    if (num_frames == 0 || num_frames > moire::kMaxFrames) return NO;

    _synth->loadWavetable(mono, num_frames);
    return YES;
}

- (void)setFramePosition:(double)position {
    _synth->setFramePosition(position);
}

- (NSUInteger)numFrames {
    return static_cast<NSUInteger>(_synth->numFrames());
}

- (void)noteOn:(uint8_t)midi velocity:(uint8_t)velocity {
    _synth->noteOn(static_cast<int>(midi), static_cast<int>(velocity));
}

- (void)noteOff:(uint8_t)midi {
    _synth->noteOff(static_cast<int>(midi));
}

- (void)allNotesOff {
    _synth->allNotesOff();
}

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer {
    _synth->renderFrames(frameCount, buffer);
    const float gain = _gain.load(std::memory_order_relaxed);
    for (uint32_t i = 0; i < frameCount; ++i) buffer[i] *= gain;
}

@end
```

- [ ] **Step 3: Update MoireDSPKernelTests.swift**

`ios/MoireTests/MoireDSPKernelTests.swift` の setFrequency 系テストを書き換える。具体的には:

- `testInitProducesSilence` (init 直後 + 全 voice idle): 維持 (renderFrames で全 0 を assert)
- `testNumFramesIsOneAfterInit`: 維持
- `testLoadWavetableFromMissingFileReturnsFalse`: 維持
- `testSetFramePositionDoesNotCrashOnSingleFrameKernel`: 維持 (現状は frame_position の確認だけ)
- `testSetFrequencyChangesOutput` を以下に置換 (note 系):

```swift
func testNoteOnProducesNonZeroOutput() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(1.0)
    kernel.noteOn(midi: 69, velocity: 100)  // A4

    var buf = [Float](repeating: 0, count: 1024)
    buf.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(1024, into: ptr.baseAddress!)
    }
    let energy = buf.reduce(0.0) { $0 + Double($1) * Double($1) }
    XCTAssertGreaterThan(energy, 0.0)
}

func testNoteOffStopsOutput() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(1.0)
    kernel.noteOn(midi: 69, velocity: 100)
    kernel.noteOff(midi: 69)
    var buf = [Float](repeating: 1, count: 256)
    buf.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(256, into: ptr.baseAddress!)
    }
    for s in buf { XCTAssertEqual(s, 0.0, accuracy: 1e-6) }
}

func testPolyphonicMultiNote() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(1.0)
    kernel.noteOn(midi: 60, velocity: 100)
    kernel.noteOn(midi: 64, velocity: 100)
    kernel.noteOn(midi: 67, velocity: 100)

    var buf = [Float](repeating: 0, count: 2048)
    buf.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(2048, into: ptr.baseAddress!)
    }
    let peak = buf.reduce(0.0) { max($0, abs($1)) }
    XCTAssertGreaterThan(peak, 1.0)  // 単音 sine は ±1、3 和音なら 1 を超える
}

func testAllNotesOff() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(1.0)
    kernel.noteOn(midi: 60, velocity: 100)
    kernel.noteOn(midi: 64, velocity: 100)
    kernel.allNotesOff()
    var buf = [Float](repeating: 1, count: 256)
    buf.withUnsafeMutableBufferPointer { ptr in
        kernel.renderFrames(256, into: ptr.baseAddress!)
    }
    for s in buf { XCTAssertEqual(s, 0.0, accuracy: 1e-6) }
}
```

`testSetFrequencyChangesOutput` を削除し上の 4 ケースを追加する。`testInitProducesSilence` という名前のテストが既にある場合はそのまま維持。

- [ ] **Step 4: Build + iOS test**

```
mise run ios-gen && mise run ios-build
mise run ios-test
```
Expected: kernel テストが新規 4 + 既存 5 で 9 件 (+ 別 suite)。HeldNotesTests は Task 6 で削除予定なので一旦エラー: `setFrequency` を参照している箇所があれば、それは Task 6 で消す `HeldNotesTests` 側だけのはず。HeldNotes の使用は AudioEngine.swift から消えるのも Task 6。本 Task では `ios-test` を走らせず、kernel のビルドが通る (`mise run ios-build`) ところまで確認する。

- [ ] **Step 5: Commit**

```
git ai-commit
```

期待例: `Make MoireDSPKernel polyphonic via moire::Synth`

---

### Task 6: AudioEngine + ContentView + HeldNotes 整理

**Goal:** `AudioEngine` から `HeldNotes` 使用を消して、`noteOn` / `noteOff` をそのまま kernel に渡す。`currentNote` プロパティを削除。`HeldNotes.swift` と `HeldNotesTests.swift` を削除する (MIDINote は freq lookup 用に残す)。ContentView の参照を更新する。

**Files:**
- Modify: `ios/Moire/AudioEngine.swift`
- Modify: `ios/Moire/ContentView.swift` (currentNote 参照があれば削除)
- Delete: `ios/Moire/HeldNotes.swift`
- Delete: `ios/MoireTests/HeldNotesTests.swift`
- Modify: `ios/project.yml` (もし sources で個別指定があれば、ただし folder type なら不要)

- [ ] **Step 1: Rewrite AudioEngine.swift**

```swift
import AVFoundation
import Foundation

@MainActor
final class AudioEngine {
    private let engine = AVAudioEngine()
    private let sampleRate: Double = 48000
    private var sourceNode: AVAudioSourceNode?
    private let kernel: MoireDSPKernel

    var isRunning: Bool { engine.isRunning }

    init() {
        self.kernel = MoireDSPKernel(sampleRate: 48000)
        self.kernel.setGain(1.0)
    }

    func start() throws {
        guard !engine.isRunning else { return }

        let session = AVAudioSession.sharedInstance()
        try session.setCategory(.playback, mode: .default, options: [])
        try session.setActive(true)

        let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1)!

        if sourceNode == nil {
            let node = AVAudioSourceNode(format: format) { [unowned self] _, _, frameCount, audioBufferList in
                let abl = UnsafeMutableAudioBufferListPointer(audioBufferList)
                guard let buf = abl.first, let raw = buf.mData else { return noErr }
                let ptr = raw.assumingMemoryBound(to: Float.self)
                self.kernel.renderFrames(frameCount, into: ptr)
                // -6 dB ヘッドルーム + voice 数を見越した余裕。
                // M5b は voice 上限 8 を想定。出力レベルは noteOn 数で線形に増えるので
                // ユーザ側でも音量に注意。
                for i in 0..<Int(frameCount) {
                    ptr[i] *= 0.25
                }
                return noErr
            }
            engine.attach(node)
            engine.connect(node, to: engine.mainMixerNode, format: format)
            sourceNode = node
        }

        try engine.start()
    }

    func stop() {
        if engine.isRunning {
            engine.stop()
        }
        try? AVAudioSession.sharedInstance().setActive(false, options: [.notifyOthersOnDeactivation])
    }

    func noteOn(midi: UInt8, velocity: UInt8 = 100) {
        kernel.noteOn(midi: midi, velocity: velocity)
    }

    func noteOff(midi: UInt8) {
        kernel.noteOff(midi: midi)
    }

    func allNotesOff() {
        kernel.allNotesOff()
    }

    @discardableResult
    func loadWavetable(named name: String) -> Bool {
        guard let url = Bundle.main.url(
                forResource: name,
                withExtension: "wav",
                subdirectory: "wavetables")
        else { return false }
        return kernel.loadWavetable(fromFile: url.path)
    }

    func setFramePosition(_ position: Double) {
        kernel.setFramePosition(position)
    }

    var numFrames: Int { Int(kernel.numFrames) }
}
```

`currentNote` プロパティを削除。`HeldNotes` 参照も削除。-6dB → -12dB に変更 (8 voice 想定で headroom 確保)。

- [ ] **Step 2: Update ContentView.swift**

`audioEngine.currentNote` を参照している箇所があれば削除する。ContentView のピアノキー UI は既に `audioEngine.noteOn(midi:velocity:)` / `noteOff(midi:)` を呼ぶ前提なので、ボタン側のロジックは変更不要のはず。表示行に "Now Playing: <note>" のような currentNote 由来の表示があれば削除するか、自前で `@State` で押下中のキー集合を管理する形に切り替える (シンプルに削除推奨)。

- [ ] **Step 3: Delete HeldNotes / HeldNotesTests**

```
rm ios/Moire/HeldNotes.swift
rm ios/MoireTests/HeldNotesTests.swift
```

`ios/project.yml` の sources は folder type なので個別指定なし。XcodeGen の再生成 (`mise run ios-gen`) で自動的に取り込まれる/外れる。

- [ ] **Step 4: Run ios-gen + ios-build + ios-test**

```
mise run ios-gen
mise run ios-build
mise run ios-test
```
Expected: kernel 9 件 + MIDINote テスト (HeldNotes 抜き) で合計 ≤19 件、ただし HeldNotes が消えるので減少する。減少後の正確な数を確認して報告。

- [ ] **Step 5: Commit**

```
git ai-commit
```

期待例: `Wire AudioEngine polyphony and remove HeldNotes`

---

### Task 7: Final smoke + README + CHANGE

**Goal:** すべてのテストを走らせて green を確認、README と CHANGE.md に M5b 完了を反映する。

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: Final sweep**

```
mise run build && mise run test && mise run ios-test
```
Expected: DSP 40 件、iOS は HeldNotesTests 削除分を反映した件数 (kernel 9 件 + MIDINote 数 — 正確値は実測)。

- [ ] **Step 2: Update README Status**

```markdown
## Status

- [x] M0: 純粋C++ DSPコア + CLI (`docs/superpowers/plans/2026-05-16-moire-m0-dsp-core.md`)
- [x] M1: iOSアプリ骨格 (AVAudioEngineでサイン波) (`docs/superpowers/plans/2026-05-16-moire-m1-ios-app-skeleton.md`)
- [x] M2: C++コアを iOS から呼ぶ (Obj-C++ ブリッジ) (`docs/superpowers/plans/2026-05-17-moire-m2-cpp-bridge.md`)
- [x] Hardening: データレース解消 / mise タスク堅牢化 / xcbeautify / xcode-build-server (`docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md`)
- [x] M3: CoreMIDI 入力 (モノフォニック + 最後のノート優先) (`docs/superpowers/plans/2026-05-17-moire-m3-coremidi-input.md`)
- [x] M4: Wavetable `.wav` 読み込み (Serum/Vital 互換、Frame Position スライダー) (`docs/superpowers/plans/2026-05-17-moire-m4-wavetable-loading.md`)
- [x] M5a: アンチエイリアシング (バンドリミット mipmap + tri-linear) + loadWavetable RT-race 修正 (`docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md`)
- [x] M5b: ポリフォニー (8 voice voice manager、oldest-first voice stealing) (`docs/superpowers/plans/2026-05-17-moire-m5b-polyphony.md`)
- [ ] M5c: ユニゾン + ADSR
```

- [ ] **Step 3: Prepend CHANGE.md entry**

```markdown
## M5b: ポリフォニー (8 voice voice manager)

- 2026-05-17 merged from `feature/m5b-polyphony`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m5b-polyphony.md](docs/superpowers/plans/2026-05-17-moire-m5b-polyphony.md)

変更点:

- `moire::WavetableOscillator` から `WavetableStore` (snapshot ペア + atomic active_index) と `WavetableVoice` (phase / frequency / frame_position) を抽出。`WavetableOscillator` は両者を内蔵する薄いラッパーとして API 互換のまま残す
- 新規 `moire::Synth` クラスを追加。8 voice を保持し、`noteOn` / `noteOff` / `allNotesOff` で MIDI を受け取る。アイドル voice 優先、満杯時は最古 `start_tick` を盗む。同一 note の再トリガは既存 voice を再利用 (click 回避)
- `WavetableStore` は 1 つの Synth に対し共有され、wavetable 切替時の mipmap 再構築は voice 数によらず 1 回で済む
- M5c で ADSR を入れるまでは voice on/off は瞬時 (note-off 時の click は既知)
- iOS 側 `MoireDSPKernel` を `moire::Synth` ベースに切り替え。`setFrequency` / `resetPhase` を廃止し `noteOn:velocity:` / `noteOff:` / `allNotesOff` を追加。`AudioEngine` の `HeldNotes` 経路を廃止しキーボード/MIDI 入力をそのまま kernel に流す
- AudioEngine の出力 gain を 0.5 (-6dB) → 0.25 (-12dB) に変更し、最大 8 voice 想定の headroom を確保
- 既存 `HeldNotes.swift` / `HeldNotesTests.swift` を削除 (last-note priority 仕様終了)
- DSP 40 テスト + iOS テスト (件数は実測値) すべて PASS、`-Werror` clean

```

- [ ] **Step 4: Commit and final verification**

```
git ai-commit
```

期待例: `Document M5b polyphony milestone in README and CHANGE`

---

## Notes / Out of Scope

- ADSR / envelope は M5c。M5b の voice on/off は瞬時のため short note-off click が出る (典型的な未エンベロープ synth の挙動)
- Unison / detune は M5c
- 出力 mixing は単純和。同時 N voice で振幅は最大 N 倍に達するため、kernel の master gain と AudioEngine の出力スケール (0.25) で対応。soft clipper 等は M5c 以降で検討
- `Synth` の voice 数 (`kNumVoices = 8`) は固定。動的化は将来必要なら別途
- velocity (`noteOn` の 2 引数目) は M5b では未使用。`int` で受け取って捨てるだけ。M5c で ADSR amplitude scaling に使う想定
- `WavetableOscillator` は API 互換ラッパーとして残す。新規コードは Synth または WavetableStore + WavetableVoice を直接使うことを推奨。将来 (M5c 以降) で削除可能性あり
- 同一 wavetable に対し複数 Synth インスタンスを作る場合は WavetableStore を外部所有させる設計が必要。M5b では Synth は WavetableStore を内蔵
