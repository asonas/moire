# M5e Filter (TPT SVF) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Per-voice state-variable filter (Zavalishin TPT/ZDF) with LPF / HPF / BPF modes、static cutoff (20 Hz–20 kHz、log) と resonance (0.5–20) と type を SwiftUI スライダー / Picker から制御できる状態にする。Envelope → cutoff のモジュレーションは M5f 以降。

**Architecture:** 新規 `moire::Filter` クラス (state-variable filter、TPT 形式)。`VoiceSlot` に `Filter filter` を追加。`Synth::renderFrames` のサミング前に各 voice の出力を `filter.process(...)` に通す。パラメータは atomic で main thread から書き、RT thread が毎サンプル / 毎ブロック load する。`Synth` に `setFilterCutoff` / `setFilterResonance` / `setFilterType` を追加し、全 voice の filter にブロードキャストする。

**Tech Stack:** C++20 / CMake / Ninja / doctest、`std::atomic` (relaxed)、`std::tan`、SwiftUI Slider + Picker、Obj-C++ ブリッジ。

**Resolved Open Questions:**
- **Topology:** TPT/ZDF SVF (Zavalishin "Art of VA Filter Design" 形式)
- **Placement:** Per-voice (24 instances)。voice 自体の出力に envelope と cluster_gain を掛けた信号を filter に通す
- **Modes:** LPF + HPF + BPF (SVF の同一計算から取り出し)
- **Modulation:** 無し。M5e は静的パラメータのみ

**Reference:** Vadim Zavalishin "The Art of VA Filter Design" (2018) Section 5.5。式は以下の TPT form を採用する:

```
g  = tan(π * cutoff / sample_rate)
k  = 1 / Q
a1 = 1 / (1 + g * (g + k))
a2 = g * a1
a3 = g * a2

v3 = input - ic2eq
v1 = a1 * ic1eq + a2 * v3
v2 = ic2eq + a2 * ic1eq + a3 * v3
ic1eq = 2 * v1 - ic1eq
ic2eq = 2 * v2 - ic2eq

lpf = v2
bpf = v1
hpf = input - k * v1 - v2
```

---

## Task 1: `moire::Filter` モジュールを新設

**Files:**
- Create: `dsp/include/moire/filter.hpp`
- Create: `dsp/src/filter.cpp`
- Create: `dsp/tests/test_filter.cpp`
- Modify: `dsp/CMakeLists.txt` (filter.cpp / filter.hpp 登録)
- Modify: `dsp/tests/CMakeLists.txt` (test_filter.cpp 登録)

### 1a (Structural): ファイル骨格 + テスト failing

- [ ] **Step 1: `dsp/include/moire/filter.hpp` を作成**

```cpp
#pragma once

#include <atomic>
#include <cstdint>

namespace moire {

// Zavalishin TPT/ZDF State-variable filter。LPF / HPF / BPF を 1 つの構造から取り出す。
// Main thread は atomic param のみ書き換え、RT thread の process() が毎サンプル load する。
class Filter {
 public:
  enum class Type : std::uint8_t { LPF = 0, HPF = 1, BPF = 2 };

  Filter() = default;

  // Main thread
  void setSampleRate(double sr) noexcept;
  void setCutoffHz(double hz) noexcept;     // clamp [20, 20000]
  void setResonance(double q) noexcept;      // clamp [0.5, 20]
  void setType(Type type) noexcept;

  // Observation (test 用)
  double cutoffHz() const noexcept;
  double resonance() const noexcept;
  Type type() const noexcept;

  // RT thread。1 サンプル処理。
  float process(float input) noexcept;

  // RT thread。状態を 0 にリセット (loadWavetable 等で位相不連続が起きた時用)。
  void reset() noexcept;

 private:
  std::atomic<double> cutoff_hz_{20000.0};
  std::atomic<double> resonance_{0.707};
  std::atomic<Type> type_{Type::LPF};

  // RT thread exclusive
  double sample_rate_ = 48000.0;
  float ic1eq_ = 0.0f;
  float ic2eq_ = 0.0f;
};

}  // namespace moire
```

- [ ] **Step 2: `dsp/src/filter.cpp` を作成（最低限のスタブ）**

```cpp
#include "moire/filter.hpp"

#include <algorithm>
#include <cmath>

namespace moire {

void Filter::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
}

void Filter::setCutoffHz(double hz) noexcept {
  cutoff_hz_.store(std::clamp(hz, 20.0, 20000.0), std::memory_order_relaxed);
}

void Filter::setResonance(double q) noexcept {
  resonance_.store(std::clamp(q, 0.5, 20.0), std::memory_order_relaxed);
}

void Filter::setType(Type type) noexcept {
  type_.store(type, std::memory_order_relaxed);
}

double Filter::cutoffHz() const noexcept {
  return cutoff_hz_.load(std::memory_order_relaxed);
}

double Filter::resonance() const noexcept {
  return resonance_.load(std::memory_order_relaxed);
}

Filter::Type Filter::type() const noexcept {
  return type_.load(std::memory_order_relaxed);
}

void Filter::reset() noexcept {
  ic1eq_ = 0.0f;
  ic2eq_ = 0.0f;
}

float Filter::process(float input) noexcept {
  return input;  // placeholder。Task 1b で TPT SVF を実装。
}

}  // namespace moire
```

- [ ] **Step 3: `dsp/CMakeLists.txt` に登録**

`target_sources(moire_dsp PRIVATE ...)` 最初のブロックに `src/filter.cpp` を追加。2 番目のブロックに `include/moire/filter.hpp` を追加。

```cmake
target_sources(moire_dsp
  PRIVATE
    src/wav_io.cpp
    src/oscillator.cpp
    src/fft.cpp
    src/mipmap.cpp
    src/wavetable_store.cpp
    src/wavetable_voice.cpp
    src/synth.cpp
    src/envelope.cpp
    src/filter.cpp
)
target_sources(moire_dsp PRIVATE
  include/moire/version.hpp
  include/moire/wav_io.hpp
  include/moire/sine_table.hpp
  include/moire/frame_constants.hpp
  include/moire/oscillator.hpp
  include/moire/fft.hpp
  include/moire/mipmap.hpp
  include/moire/wavetable_store.hpp
  include/moire/wavetable_voice.hpp
  include/moire/synth.hpp
  include/moire/envelope.hpp
  include/moire/filter.hpp
)
```

- [ ] **Step 4: `dsp/tests/CMakeLists.txt` に登録**

`add_executable(moire_tests ...)` の一覧に `test_filter.cpp` を追加。

- [ ] **Step 5: `dsp/tests/test_filter.cpp` を作成（最低限）**

```cpp
#include <doctest/doctest.h>
#include "moire/filter.hpp"

TEST_CASE("Filter default params") {
  moire::Filter f;
  CHECK(f.cutoffHz() == doctest::Approx(20000.0));
  CHECK(f.resonance() == doctest::Approx(0.707).epsilon(0.01));
  CHECK(f.type() == moire::Filter::Type::LPF);
}

TEST_CASE("Filter clamps setter inputs") {
  moire::Filter f;
  f.setCutoffHz(0.0);
  CHECK(f.cutoffHz() == doctest::Approx(20.0));
  f.setCutoffHz(100000.0);
  CHECK(f.cutoffHz() == doctest::Approx(20000.0));
  f.setResonance(0.0);
  CHECK(f.resonance() == doctest::Approx(0.5));
  f.setResonance(100.0);
  CHECK(f.resonance() == doctest::Approx(20.0));
}

TEST_CASE("Filter passes input unchanged with placeholder process") {
  moire::Filter f;
  CHECK(f.process(0.5f) == doctest::Approx(0.5f));
  CHECK(f.process(-0.3f) == doctest::Approx(-0.3f));
}
```

- [ ] **Step 6: Build & test**

Run: `mise run test`
Expected: 全テスト PASS。filter テスト 3 件追加で 66 件に。

- [ ] **Step 7: Structural commit**

```bash
git add dsp/include/moire/filter.hpp dsp/src/filter.cpp dsp/tests/test_filter.cpp dsp/CMakeLists.txt dsp/tests/CMakeLists.txt
git ai-commit
```

Commit message hint: structural — scaffold Filter class with atomic params and placeholder process.

### 1b (Behavioral): TPT SVF を実装

- [ ] **Step 8: TPT SVF の動作を検証するテストを追加（Red）**

`test_filter.cpp` 末尾に追加:

```cpp
#include <cmath>
#include <vector>

namespace {
constexpr double kSampleRate = 48000.0;

double rms(const std::vector<float>& v) {
  double sum = 0.0;
  for (float x : v) sum += static_cast<double>(x) * x;
  return std::sqrt(sum / v.size());
}

std::vector<float> generate_sine(double freq, std::size_t n, double sr = kSampleRate) {
  std::vector<float> out(n);
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = static_cast<float>(std::sin(2.0 * M_PI * freq * i / sr));
  }
  return out;
}

std::vector<float> filter_signal(moire::Filter& f, const std::vector<float>& in) {
  std::vector<float> out(in.size());
  for (std::size_t i = 0; i < in.size(); ++i) out[i] = f.process(in[i]);
  return out;
}
}  // namespace

TEST_CASE("Filter LPF passes low frequencies and blocks high frequencies") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setCutoffHz(1000.0);
  f.setResonance(0.707);

  auto low = generate_sine(200.0, 4800);
  auto high = generate_sine(8000.0, 4800);

  // 初期の transient を捨てるため 2 周流す
  filter_signal(f, low);
  f.reset();
  auto low_out = filter_signal(f, low);

  f.reset();
  filter_signal(f, high);
  f.reset();
  auto high_out = filter_signal(f, high);

  CHECK(rms(low_out) > 0.5);   // 200Hz は概ね通る (RMS sine = 0.707、Butterworth で減衰若干)
  CHECK(rms(high_out) < 0.1);  // 8kHz は cutoff 1kHz の 8 倍上 → 二次 LPF で -36dB 以上
}

TEST_CASE("Filter HPF blocks low and passes high") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::HPF);
  f.setCutoffHz(1000.0);
  f.setResonance(0.707);

  auto low = generate_sine(200.0, 4800);
  auto high = generate_sine(8000.0, 4800);

  filter_signal(f, low); f.reset();
  auto low_out = filter_signal(f, low);
  f.reset();
  filter_signal(f, high); f.reset();
  auto high_out = filter_signal(f, high);

  CHECK(rms(low_out) < 0.1);
  CHECK(rms(high_out) > 0.5);
}

TEST_CASE("Filter BPF peaks near cutoff") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::BPF);
  f.setCutoffHz(1000.0);
  f.setResonance(2.0);

  auto on  = generate_sine(1000.0, 4800);
  auto off_low  = generate_sine(100.0, 4800);
  auto off_high = generate_sine(10000.0, 4800);

  filter_signal(f, on); f.reset();
  auto on_out = filter_signal(f, on);
  f.reset();
  filter_signal(f, off_low); f.reset();
  auto low_out = filter_signal(f, off_low);
  f.reset();
  filter_signal(f, off_high); f.reset();
  auto high_out = filter_signal(f, off_high);

  CHECK(rms(on_out) > rms(low_out) * 3.0);
  CHECK(rms(on_out) > rms(high_out) * 3.0);
}

TEST_CASE("Filter stays finite at extreme cutoff and resonance") {
  moire::Filter f;
  f.setSampleRate(kSampleRate);
  f.setType(moire::Filter::Type::LPF);
  f.setCutoffHz(20.0);
  f.setResonance(20.0);

  auto sweep = generate_sine(440.0, 4800);
  auto out = filter_signal(f, sweep);
  for (float s : out) CHECK(std::isfinite(s));

  f.setCutoffHz(19999.0);
  f.setResonance(20.0);
  f.reset();
  auto out2 = filter_signal(f, sweep);
  for (float s : out2) CHECK(std::isfinite(s));
}
```

Run: `mise run test`
Expected: FAIL（placeholder process がそのまま通すため LPF/HPF が機能しない）。

- [ ] **Step 9: `Filter::process` に TPT SVF を実装**

`filter.cpp` の placeholder を以下に置き換え:

```cpp
float Filter::process(float input) noexcept {
  const double cutoff = cutoff_hz_.load(std::memory_order_relaxed);
  const double q = resonance_.load(std::memory_order_relaxed);
  const Type type = type_.load(std::memory_order_relaxed);

  const double g = std::tan(M_PI * cutoff / sample_rate_);
  const double k = 1.0 / q;
  const double a1 = 1.0 / (1.0 + g * (g + k));
  const double a2 = g * a1;
  const double a3 = g * a2;

  const double in_d = static_cast<double>(input);
  const double v3 = in_d - static_cast<double>(ic2eq_);
  const double v1 = a1 * static_cast<double>(ic1eq_) + a2 * v3;
  const double v2 = static_cast<double>(ic2eq_) + a2 * static_cast<double>(ic1eq_) + a3 * v3;
  ic1eq_ = static_cast<float>(2.0 * v1 - static_cast<double>(ic1eq_));
  ic2eq_ = static_cast<float>(2.0 * v2 - static_cast<double>(ic2eq_));

  switch (type) {
    case Type::LPF: return static_cast<float>(v2);
    case Type::BPF: return static_cast<float>(v1);
    case Type::HPF: return static_cast<float>(in_d - k * v1 - v2);
  }
  return input;
}
```

`<cmath>` は既に include 済み。`M_PI` は POSIX 互換だが、必要なら `static constexpr double kPi = 3.14159265358979323846;` をファイル内に定義しても可。

なお、placeholder process 確認用に追加した「passes input unchanged」テストは、本タスクで挙動が変わる。テストを削除してから Step 9 をコミットする (placeholder テストは Step 1b の出発点としてのみ意味があった)。

- [ ] **Step 10: placeholder テストの削除**

`test_filter.cpp` の `TEST_CASE("Filter passes input unchanged with placeholder process")` を削除。

- [ ] **Step 11: テスト再実行**

Run: `mise run test`
Expected: 全テスト PASS (filter 関連テスト 6 件: defaults, clamps, LPF, HPF, BPF, finite range)。

- [ ] **Step 12: Behavioral commit**

```bash
git add dsp/src/filter.cpp dsp/tests/test_filter.cpp
git ai-commit
```

Commit message hint: behavioral — implement TPT SVF process with LPF/HPF/BPF modes.

---

## Task 2: Synth に per-voice Filter を統合

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

このタスクは structural prep（VoiceSlot に Filter 追加）と behavioral（renderFrames に filter.process を挟む + setter 公開）の 2 コミットに分ける。

### 2a (Structural): VoiceSlot に Filter を追加し、サンプルレートを伝搬

- [ ] **Step 1: `synth.hpp` を編集**

`#include "moire/envelope.hpp"` の隣に `#include "moire/filter.hpp"` を追加。

`VoiceSlot` に Filter メンバを追加:

```cpp
struct VoiceSlot {
  WavetableVoice voice;
  Envelope envelope;
  Filter filter;
  std::atomic<bool> active{false};
  int midi_note = -1;
  std::uint64_t start_tick = 0;
  std::uint32_t cluster_id = 0;
  float cluster_gain = 1.0f;
};
```

public に setter 宣言を追加:

```cpp
// Filter (main thread)。全 voice に同じ値を伝搬する。
void setFilterCutoff(double hz) noexcept;
void setFilterResonance(double q) noexcept;
void setFilterType(int type) noexcept;  // 0=LPF, 1=HPF, 2=BPF
```

- [ ] **Step 2: `synth.cpp` を編集**

`Synth::Synth()` と `Synth::setSampleRate(double sr)` の voice 初期化ループに `slot.filter.setSampleRate(sample_rate_);` を追加:

```cpp
Synth::Synth() {
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
    slot.envelope.setSampleRate(sample_rate_);
    slot.filter.setSampleRate(sample_rate_);
  }
}

void Synth::setSampleRate(double sr) noexcept {
  sample_rate_ = sr > 0.0 ? sr : 48000.0;
  for (auto& slot : voices_) {
    slot.voice.setSampleRate(sample_rate_);
    slot.envelope.setSampleRate(sample_rate_);
    slot.filter.setSampleRate(sample_rate_);
  }
}
```

`setAttack` 等の隣に setter を実装:

```cpp
void Synth::setFilterCutoff(double hz) noexcept {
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
```

- [ ] **Step 3: ビルド & テスト**

Run: `mise run test`
Expected: 全テスト PASS。filter はまだ renderFrames で使われていないので既存挙動に変化なし。

- [ ] **Step 4: Structural commit**

```bash
git add dsp/include/moire/synth.hpp dsp/src/synth.cpp
git ai-commit
```

Commit message hint: structural — add per-voice Filter member and Synth-level setters.

### 2b (Behavioral): renderFrames で filter.process を通す

- [ ] **Step 5: filter が音を変えるテストを追加（Red）**

`test_synth.cpp` 末尾に追加:

```cpp
TEST_CASE("Synth filter LPF at low cutoff attenuates high pitch") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  synth.setAttack(0.0001);
  synth.setRelease(1.0);
  auto sine = moire::generate_sine_table(moire::kFrameSize);
  synth.loadWavetable(sine, 1);

  // 高い音
  synth.noteOn(96, 100);  // C7 ≈ 2093 Hz

  // Filter OFF (cutoff 20kHz)
  synth.setFilterCutoff(20000.0);
  std::vector<float> open(4800);
  synth.renderFrames(4800, open.data());
  double open_rms = 0.0;
  for (float s : open) open_rms += static_cast<double>(s) * s;
  open_rms = std::sqrt(open_rms / open.size());

  synth.allNotesOff();
  for (int i = 0; i < 200; ++i) synth.renderFrames(open.size(), open.data());

  // Filter ON (cutoff 200Hz、強く減衰)
  synth.setFilterCutoff(200.0);
  synth.noteOn(96, 100);
  std::vector<float> filtered(4800);
  synth.renderFrames(4800, filtered.data());
  double filt_rms = 0.0;
  for (float s : filtered) filt_rms += static_cast<double>(s) * s;
  filt_rms = std::sqrt(filt_rms / filtered.size());

  CHECK(filt_rms < open_rms * 0.3);  // cutoff の 10 倍上の信号は -36dB 以上削れる想定
}
```

Run: `mise run test`
Expected: FAIL（renderFrames は filter を呼んでいないため filt_rms ≈ open_rms）。

- [ ] **Step 6: `synth.cpp` の `renderFrames` を書き換え**

各 voice の出力を filter.process に通す:

```cpp
void Synth::renderFrames(std::uint32_t frameCount, float* out) noexcept {
  for (std::uint32_t i = 0; i < frameCount; ++i) {
    float sum = 0.0f;
    for (auto& slot : voices_) {
      if (!slot.active.load(std::memory_order_acquire)) continue;
      const float env_level = slot.envelope.tick();
      const float raw = slot.voice.processSample(store_) * env_level * slot.cluster_gain;
      sum += slot.filter.process(raw);
      if (slot.envelope.isIdle()) {
        slot.active.store(false, std::memory_order_release);
      }
    }
    out[i] = soft_clip(sum);
  }
}
```

- [ ] **Step 7: テスト再実行**

Run: `mise run test`
Expected: 新規テスト PASS。既存テストは cutoff デフォルト 20kHz でほぼ pass-through なので影響しないはずだが、もし `polyphonic multi-note playback sums voices` 等が cutoff の影響で僅かに振幅が変わって落ちる場合は cutoff 20kHz の挙動を確認する (TPT は cutoff=20kHz で僅かな位相回転は起きるが振幅はほぼ素通し)。落ちたら閾値を緩める。

- [ ] **Step 8: Filter 状態を voice allocation で reset するか確認**

新しい voice が allocate されるたびに古い filter state を引きずらないように、`Synth::noteOn` の各 slot 割り当てで `slot.filter.reset();` を呼ぶ。`slot.active.store(false)` の直後、`slot.midi_note = midi;` の前に挟む。retrigger 経路では state を残す（連続性のため）。

```cpp
VoiceSlot& slot = allocateVoice();
slot.active.store(false, std::memory_order_release);
slot.filter.reset();
slot.midi_note = midi;
// ... 以降は既存
```

Run: `mise run test` — 全テスト PASS。

- [ ] **Step 9: Behavioral commit**

```bash
git add dsp/src/synth.cpp dsp/tests/test_synth.cpp
git ai-commit
```

Commit message hint: behavioral — route each voice through its per-voice filter in renderFrames.

---

## Task 3: iOS ブリッジ + UI

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/Moire/AudioEngine.swift`
- Modify: `ios/Moire/ContentView.swift`

- [ ] **Step 1: `MoireDSPKernel.h` に setter 宣言を追加**

既存の Unison setter に並べて:

```objective-c
// Filter。cutoff Hz [20, 20000]、resonance [0.5, 20]、type は 0=LPF / 1=HPF / 2=BPF。
- (void)setFilterCutoff:(double)hz NS_SWIFT_NAME(setFilterCutoff(_:));
- (void)setFilterResonance:(double)q NS_SWIFT_NAME(setFilterResonance(_:));
- (void)setFilterType:(int)type NS_SWIFT_NAME(setFilterType(_:));
```

- [ ] **Step 2: `MoireDSPKernel.mm` に実装を追加**

```objective-c
- (void)setFilterCutoff:(double)hz { _synth->setFilterCutoff(hz); }
- (void)setFilterResonance:(double)q { _synth->setFilterResonance(q); }
- (void)setFilterType:(int)type { _synth->setFilterType(type); }
```

- [ ] **Step 3: `AudioEngine.swift` に Swift wrapper を追加**

```swift
func setFilterCutoff(_ hz: Double) {
    kernel.setFilterCutoff(hz)
}

func setFilterResonance(_ q: Double) {
    kernel.setFilterResonance(q)
}

func setFilterType(_ type: Int) {
    kernel.setFilterType(Int32(type))
}
```

init で defaults:

```swift
self.kernel.setFilterCutoff(20000.0)
self.kernel.setFilterResonance(0.707)
self.kernel.setFilterType(0)  // LPF
```

- [ ] **Step 4: `ContentView.swift` に Filter GroupBox を追加**

`@State` 群に追加:

```swift
@State private var filterCutoff: Double = 20000.0
@State private var filterResonance: Double = 0.707
@State private var filterType: Int = 0  // 0=LPF, 1=HPF, 2=BPF
```

Cutoff スライダーは log scale で見せるため、UI 上の値 [0, 1] を内部の Hz にマップ:

```swift
private func cutoffSliderToHz(_ v: Double) -> Double {
    // 20 Hz → 20000 Hz の log map
    return 20.0 * pow(1000.0, v)  // pow(1000, 0)=1, pow(1000,1)=1000、20*1=20, 20*1000=20000
}

private func cutoffHzToSlider(_ hz: Double) -> Double {
    return log(hz / 20.0) / log(1000.0)
}
```

Unison GroupBox の後に追加:

```swift
GroupBox(label: Text("Filter")) {
    VStack {
        Picker("Type", selection: $filterType) {
            Text("LPF").tag(0)
            Text("HPF").tag(1)
            Text("BPF").tag(2)
        }
        .pickerStyle(.segmented)
        .onChange(of: filterType) { _, newValue in
            engine.setFilterType(newValue)
        }

        HStack {
            Text("Cutoff")
            Slider(value: Binding(
                get: { cutoffHzToSlider(filterCutoff) },
                set: { filterCutoff = cutoffSliderToHz($0) }
            ), in: 0...1)
            Text(filterCutoff >= 1000 ? "\(Int(filterCutoff/1000)) kHz" : "\(Int(filterCutoff)) Hz")
        }
        .onChange(of: filterCutoff) { _, newValue in
            engine.setFilterCutoff(newValue)
        }

        HStack {
            Text("Resonance")
            Slider(value: $filterResonance, in: 0.5...20)
            Text(String(format: "%.1f", filterResonance))
        }
        .onChange(of: filterResonance) { _, newValue in
            engine.setFilterResonance(newValue)
        }
    }
}
```

ADSR / Unison GroupBox のスタイル（font / frame width 等）に揃える。

- [ ] **Step 5: iOS ビルド**

Run: `mise run ios-build`
Expected: ビルド成功、warning なし。

- [ ] **Step 6: Commit**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm ios/Moire/AudioEngine.swift ios/Moire/ContentView.swift
git ai-commit
```

Commit message hint: behavioral — wire filter cutoff/resonance/type from SwiftUI through to the DSP kernel.

---

## Task 4: 実機検証 + docs

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: 実機検証**

確認項目:
- Filter Type = LPF / cutoff 20kHz：従来通り音が鳴る
- LPF cutoff を 500Hz 程度に下げると高域が削れて篭った音になる
- Resonance を上げると cutoff 付近にピークが立ち、シャープな鳴り方になる
- HPF / BPF に切り替えると音色が変わる
- 急激な cutoff スイープでクリック / プチノイズが出ないこと
- 和音 + Unison + Filter の同時負荷で破綻しない

- [ ] **Step 2: README.md の Status に M5e を追記**

```diff
- [x] M5d: ユニゾン (per-note voice cluster + detune、24 voice、tanh ソフトクリッパー) (`docs/superpowers/plans/2026-05-18-moire-m5d-unison.md`)
+ [x] M5d: ユニゾン (per-note voice cluster + detune、24 voice、tanh ソフトクリッパー) (`docs/superpowers/plans/2026-05-18-moire-m5d-unison.md`)
+ [x] M5e: per-voice Filter (TPT SVF、LPF / HPF / BPF) (`docs/superpowers/plans/2026-05-18-moire-m5e-filter.md`)
```

- [ ] **Step 3: CHANGE.md に entry を追加**

ファイル先頭に追加（既存 M5d の上）:

```markdown
## M5e: per-voice Filter (TPT SVF、LPF / HPF / BPF)

- 2026-05-18 merged from `feature/m5e-filter`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5e-filter.md](docs/superpowers/plans/2026-05-18-moire-m5e-filter.md)

変更点:

- 新規 `moire::Filter` クラス (Zavalishin TPT/ZDF state-variable filter) を `dsp/include/moire/filter.hpp` + `dsp/src/filter.cpp` に追加
- LPF / HPF / BPF の 3 mode を 1 つの SVF 計算から取り出す。cutoff [20Hz, 20kHz]、resonance [0.5, 20] で clamp
- パラメータは `std::atomic<double>` / `std::atomic<Type>` で main thread から書き、RT thread の `process()` が毎サンプル load (relaxed)。状態 (ic1eq / ic2eq) は RT thread 専有
- `Synth::VoiceSlot` に `Filter filter` を追加し、`renderFrames` 内で各 voice の出力 (envelope * cluster_gain 後) を filter.process に通す。soft_clip は filter 後に適用
- `Synth` に `setFilterCutoff` / `setFilterResonance` / `setFilterType` setter を追加 (全 voice にブロードキャスト)
- `noteOn` でクラスタ新規割り当て時に filter.reset() を呼び、前の音の filter state を引きずらないようにする (retrigger 時は連続性のため reset しない)
- iOS: `MoireDSPKernel` に setFilterCutoff/Resonance/Type を追加、AudioEngine に Swift ラッパー、ContentView に Filter GroupBox (Type: segmented LPF/HPF/BPF、Cutoff: log scale 20Hz-20kHz、Resonance: 0.5-20) を追加
- DSP テスト 63 → 69 件 (+6: defaults, clamps, LPF, HPF, BPF, finite-at-extremes、Synth 統合テスト)
- iOS ビルド成功、warning なし
- Envelope → cutoff のモジュレーションは M5f 以降に持ち越し
```

- [ ] **Step 4: Docs commit**

```bash
git add README.md CHANGE.md
git ai-commit
```

Commit message hint: docs — record M5e filter milestone in README and CHANGE.

---

## Self-Review

**1. Spec coverage:**
- TPT SVF topology → Task 1b (Zavalishin formulas in process())
- Per-voice placement → Task 2a (VoiceSlot.filter)
- LPF + HPF + BPF → Task 1b (switch on Type)
- No modulation routing in M5e → 確認済み (filter 用 envelope や routing depth 追加なし)
- Sample rate propagation → Task 2a (Synth ctor / setSampleRate ループに追加)
- Filter reset on new voice → Task 2b Step 8

**2. Type consistency:**
- Filter::Type 列挙は `enum class Type : std::uint8_t { LPF=0, HPF=1, BPF=2 }`、Synth::setFilterType は int 引数を受けて変換
- atomic 型: cutoff_hz_ / resonance_ は double、type_ は Type enum、process 内 load は relaxed
- 状態 (ic1eq_, ic2eq_) は float、内部演算は double で精度確保

**3. Order of Tidy First:**
- Task 1a (scaffold) → Task 1b (TPT SVF 実装) は structural → behavioral
- Task 2a (Filter メンバ追加 + sample rate 伝搬) → Task 2b (renderFrames で使う) は structural → behavioral
- Task 3-4 は behavioral / docs

**4. Known risks:**
- `M_PI` は POSIX 拡張。`<cmath>` で定義される処理系が多いが、Linux/macOS のクロスプラットフォーム性は確認済み (Apple clang は default で定義)。問題が出たら `static constexpr double kPi = 3.14159265358979323846;` をローカル定義
- cutoff 20Hz のとき g = tan(π * 20/48000) ≈ 0.00131、ic2eq の更新誤差が累積する可能性。テスト Step 8 で finite チェックを入れている
- 既存テストの一部が cutoff=20kHz の僅かな位相回転で振幅閾値を割る可能性 (特に `polyphonic multi-note playback sums voices`)。Task 2b で確認し、必要なら閾値緩和
