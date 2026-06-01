# Custom Curve Editor + Loopback Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** LFO1 に点ベースの手描きカーブエディタと loopback（Envelope モード / グローバル再トリガ）を DSP・ブリッジ・UI の全層に通し、WUB パッチを 9 点カーブ + loop へ更新する。

**Architecture:** DSP の `LFO` に loopback 状態と RT 安全な retrigger を追加し、`tick()` で区間折返しと位相リセットを行う。`Synth` が点列 setter / loopback setter を公開し、`noteOn` で loopback 有効時のみ再トリガする。ObjC++ ブリッジと `AudioEngine` が薄く中継。SwiftUI 側は純構造体 `CurveEditorModel` に点操作ロジックを集約し、`CurveEditorView` が描画とジェスチャのみを担う。

**Tech Stack:** C++20 (doctest, ctest 経由 `mise run test`), Objective-C++ ブリッジ, Swift 5.10 / SwiftUI (XcodeGen + `mise run ios-test`)。

**Worktree:** `/Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor`（ブランチ `feature/custom-curve-editor`）。以降のコマンドはこの worktree 内で実行する（`git -C` か worktree 内 cwd）。

---

## File Structure

- `dsp/include/moire/lfo.hpp` — LFO に loopback 状態・`setLoopback`・`retrigger` を追加（Modify）
- `dsp/src/lfo.cpp` — `tick()` の位相リセットと区間折返し（Modify）
- `dsp/tests/test_lfo.cpp` — loopback / retrigger の単体テスト（Modify）
- `dsp/include/moire/synth.hpp` — `setLfoCustomCurvePoints` / `setLfoLoopback` 宣言 + loopback フラグ保持（Modify）
- `dsp/src/synth.cpp` — 上記実装 + `noteOn` 再トリガ配線（Modify）
- `dsp/tests/test_synth.cpp` — Synth レベルの再トリガ / 統合テスト（Modify）
- `ios/Moire/Bridging/MoireDSPKernel.h` / `.mm` — ブリッジ API（Modify）
- `ios/Moire/AudioEngine.swift` — Swift ラッパ + 状態保持（Modify）
- `ios/Moire/CurveEditorModel.swift` — 点操作の純ロジック（Create）
- `ios/MoireTests/CurveEditorModelTests.swift` — 純ロジックの単体テスト（Create）
- `ios/Moire/CurveEditorView.swift` — SwiftUI 描画 + ジェスチャ（Create）
- `ios/Moire/ModulationPanel.swift` — LFO1 Custom 時にエディタ表示（Modify）
- `ios/Moire/SynthPanel.swift` / `ContentView.swift` — バインディング配線 + WUB パッチ更新（Modify）

---

## Task 1: LFO loopback 状態と setLoopback / retrigger

**Files:**
- Modify: `dsp/include/moire/lfo.hpp`
- Modify: `dsp/src/lfo.cpp`
- Test: `dsp/tests/test_lfo.cpp`

- [ ] **Step 1: loopback 無効時に挙動が変わらないことを保すテストを書く（Red）**

`dsp/tests/test_lfo.cpp` の末尾（最終行 `}` の前ではなくファイル末尾）に追記:

```cpp
TEST_CASE("LFO loopback disabled matches legacy wrap") {
  auto run = [](bool callSetLoopbackFalse) {
    moire::LFO a;
    a.setSampleRate(kSampleRate);
    a.setRateHz(7.0);
    a.setWaveform(moire::LFO::Waveform::Saw);
    if (callSetLoopbackFalse) a.setLoopback(false, 0.0, 1.0);
    return render(a, 4800);
  };
  const auto legacy = run(false);
  const auto withCall = run(true);
  for (std::size_t i = 0; i < legacy.size(); ++i) {
    CHECK(withCall[i] == doctest::Approx(legacy[i]));
  }
}
```

- [ ] **Step 2: テストが失敗（ビルドエラー）することを確認**

Run: `mise run test 2>&1 | grep -i "setLoopback\|error" | head`
Expected: コンパイルエラー（`setLoopback` 未宣言）。

- [ ] **Step 3: ヘッダに loopback 状態とメソッドを追加（最小実装）**

`dsp/include/moire/lfo.hpp` の public メソッド群（`void reset()` の直後）に追加:

```cpp
  // loopback (Envelope モード)。enabled 時、tick の位相は note-on で 0 にリセットされ、
  // [start, end] 区間を繰り返す。start/end は [0,1] のカーブ x 位置。
  void setLoopback(bool enabled, double start, double end) noexcept;

  // note-on 起点の再トリガを予約する (RT 安全。実際の位相リセットは次の tick で行う)。
  void retrigger() noexcept;
```

`private:` の `std::atomic<std::uint32_t> curve_index_{0};` の直後に追加:

```cpp
  std::atomic<bool> loop_enabled_{false};
  std::atomic<double> loop_start_{0.0};
  std::atomic<double> loop_end_{1.0};
  std::atomic<bool> retrigger_pending_{false};
```

`dsp/src/lfo.cpp` の `void LFO::reset()` 実装の直後に追加:

```cpp
void LFO::setLoopback(bool enabled, double start, double end) noexcept {
  loop_enabled_.store(enabled, std::memory_order_relaxed);
  loop_start_.store(std::clamp(start, 0.0, 1.0), std::memory_order_relaxed);
  loop_end_.store(std::clamp(end, 0.0, 1.0), std::memory_order_relaxed);
}

void LFO::retrigger() noexcept {
  retrigger_pending_.store(true, std::memory_order_relaxed);
}
```

- [ ] **Step 4: テストが通ることを確認（Green）**

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS（`setLoopback` を呼んでも tick が legacy と一致）。

- [ ] **Step 5: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add dsp/include/moire/lfo.hpp dsp/src/lfo.cpp dsp/tests/test_lfo.cpp
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Add LFO loopback state and retrigger (no-op until tick wired)"
```

- [ ] **Step 6: retrigger が位相を 0 に戻すテストを書く（Red）**

`dsp/tests/test_lfo.cpp` 末尾に追記:

```cpp
TEST_CASE("LFO retrigger resets phase on next tick") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(7.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);  // 位相に線形 (2*phase-1)
  render(lfo, 1234);  // 位相を進める
  lfo.retrigger();
  const float first = lfo.tick();  // 位相 0 → Saw = -1
  CHECK(first == doctest::Approx(-1.0f).epsilon(0.001));
}
```

- [ ] **Step 7: テストが失敗することを確認（Red）**

Run: `mise run test 2>&1 | grep -i "retrigger resets\|FAILED\|assertion" | head`
Expected: FAIL（retrigger を tick が消費していないため first は -1 にならない）。

- [ ] **Step 8: tick の先頭で retrigger を消費する**

`dsp/src/lfo.cpp` の `float LFO::tick()` 関数の先頭（`const double rate = ...` の直前）に追加:

```cpp
  if (retrigger_pending_.exchange(false, std::memory_order_relaxed)) {
    phase_ = 0.0;
  }
```

- [ ] **Step 9: テストが通ることを確認（Green）**

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS。

- [ ] **Step 10: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add dsp/src/lfo.cpp dsp/tests/test_lfo.cpp
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Reset LFO phase on retrigger in tick"
```

- [ ] **Step 11: loop 区間で位相が折り返るテストを書く（Red）**

`dsp/tests/test_lfo.cpp` 末尾に追記。Saw 波形は出力 = 2*phase-1 なので、出力から位相を逆算して区間内に留まることを検証する:

```cpp
TEST_CASE("LFO loopback keeps phase within loop region after intro") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);
  lfo.setLoopback(true, 0.5, 0.75);  // intro 0->0.75 を一度、以降 [0.5,0.75]
  lfo.retrigger();
  // intro を十分に通過するまで進める (rate 1Hz, 48k sr → 0.75 周到達まで 36000 サンプル)
  render(lfo, 40000);
  // 以降は phase ∈ [0.5, 0.75) に留まる → Saw 出力 ∈ [0.0, 0.5)
  auto out = render(lfo, 4800);
  for (float s : out) {
    const float phase = (s + 1.0f) * 0.5f;
    CHECK(phase >= 0.5f - 0.01f);
    CHECK(phase < 0.75f + 0.01f);
  }
}
```

- [ ] **Step 12: テストが失敗することを確認（Red）**

Run: `mise run test 2>&1 | grep -i "loop region\|FAILED\|assertion" | head`
Expected: FAIL（loop 折返し未実装で位相が 1.0 まで進む）。

- [ ] **Step 13: tick の wrap を loop 対応にする**

`dsp/src/lfo.cpp` の `tick()` 末尾、`phase_ += rate / sample_rate_;` の直後にある `if (phase_ >= 1.0) phase_ -= 1.0;` を次に置き換える:

```cpp
  if (loop_enabled_.load(std::memory_order_relaxed)) {
    const double ls = loop_start_.load(std::memory_order_relaxed);
    const double le = loop_end_.load(std::memory_order_relaxed);
    const double span = le - ls;
    if (span > 0.0) {
      while (phase_ >= le) phase_ -= span;
    } else if (phase_ >= 1.0) {
      phase_ -= 1.0;
    }
  } else if (phase_ >= 1.0) {
    phase_ -= 1.0;
  }
```

- [ ] **Step 14: テストが通ることを確認（Green）**

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS。

- [ ] **Step 15: intro を一度だけ通ることを保証するテストを書く（Red→Green 確認）**

`dsp/tests/test_lfo.cpp` 末尾に追記:

```cpp
TEST_CASE("LFO loopback plays intro once then loops") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(1.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);
  lfo.setLoopback(true, 0.5, 0.75);
  lfo.retrigger();
  // 最初の数百サンプルは intro (phase < 0.5) に居る → Saw 出力 < 0
  const float early = lfo.tick();
  CHECK(early < 0.0f);  // phase ~0 → -1 付近
}
```

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS（既存実装で通る）。

- [ ] **Step 16: start>=end のガードを検証するテストを書く（Red→Green 確認）**

`dsp/tests/test_lfo.cpp` 末尾に追記:

```cpp
TEST_CASE("LFO loopback with start>=end falls back to full wrap") {
  moire::LFO lfo;
  lfo.setSampleRate(kSampleRate);
  lfo.setRateHz(7.0);
  lfo.setWaveform(moire::LFO::Waveform::Saw);
  lfo.setLoopback(true, 0.8, 0.2);  // span <= 0
  auto out = render(lfo, 4800);
  float min_v = 1.0f, max_v = -1.0f;
  for (float s : out) { min_v = std::min(min_v, s); max_v = std::max(max_v, s); }
  CHECK(min_v < -0.8f);  // 全域を走査している
  CHECK(max_v > 0.8f);
}
```

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS（span<=0 で 1.0 wrap にフォールバック）。

- [ ] **Step 17: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add dsp/src/lfo.cpp dsp/tests/test_lfo.cpp
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Wrap LFO phase within loop region when loopback enabled"
```

---

## Task 2: Synth の点列 setter / loopback setter / noteOn 再トリガ

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Test: `dsp/tests/test_synth.cpp`

- [ ] **Step 1: loopback 有効時に noteOn が LFO を再トリガするテストを書く（Red）**

`dsp/tests/test_synth.cpp` 末尾に追記。プリロール（無音中も LFO は進む）後に noteOn し、loopback 有効/無効で開始トランジェントが変わることを検証する:

```cpp
TEST_CASE("Synth: noteOn retriggers LFO when loopback enabled") {
  auto renderAfterPreroll = [](bool loopback) {
    moire::Synth synth;
    synth.setSampleRate(48000.0);
    const float xs[] = {0.0f, 1.0f};
    const float ys[] = {0.0f, 1.0f};  // ramp: 位相に依存
    synth.setLfoCustomCurvePoints(xs, ys, 2);
    synth.setLfoRate(7.0);          // フリーラン
    synth.setLfoDepth(1.0);
    synth.setLfoDestination(2);     // Cutoff
    synth.setLfoLoopback(loopback, 0.0, 1.0);
    std::vector<float> jl(20000), jr(20000);
    synth.renderFrames(20000, jl.data(), jr.data());  // 無音中に LFO 位相を進める
    synth.noteOn(69, 100);
    std::vector<float> l(256), r(256);
    synth.renderFrames(256, l.data(), r.data());
    return l;
  };
  const auto off = renderAfterPreroll(false);
  const auto on = renderAfterPreroll(true);
  double diff = 0.0;
  for (std::size_t i = 0; i < off.size(); ++i) diff += std::abs(off[i] - on[i]);
  CHECK(diff > 1e-3);  // 再トリガで cutoff 軌道が変わり開始音が変わる
}
```

ファイル先頭の include に `#include <cmath>` と `#include <vector>` が無ければ追加する（既存を確認）。

- [ ] **Step 2: テストが失敗（ビルドエラー）することを確認**

Run: `mise run test 2>&1 | grep -i "setLfoCustomCurvePoints\|setLfoLoopback\|error" | head`
Expected: コンパイルエラー（メソッド未宣言）。

- [ ] **Step 3: synth.hpp にメソッド宣言とフラグを追加**

`dsp/include/moire/synth.hpp` の `void setLfoCurvePreset(int preset) noexcept;`（87 行付近）の直後に追加:

```cpp
  // 任意点列でカスタムカーブを設定し、波形を Custom にする (main thread)。
  void setLfoCustomCurvePoints(const float* xs, const float* ys, std::size_t count) noexcept;
  // loopback (Envelope モード)。有効時、noteOn で LFO を位相 0 に再トリガする。
  void setLfoLoopback(bool enabled, double start, double end) noexcept;
```

`dsp/include/moire/synth.hpp` の `std::atomic<int> lfo_polarity_{0};`（229 行付近）の直後に追加:

```cpp
  std::atomic<bool> lfo_loopback_enabled_{false};
```

ヘッダ先頭に `#include <cstddef>` が無ければ追加する（`std::size_t` のため。既存を確認）。

- [ ] **Step 4: synth.cpp に実装を追加**

`dsp/src/synth.cpp` の `void Synth::setLfoCurvePreset(int preset)` 実装（345 行付近）の直後に追加:

```cpp
void Synth::setLfoCustomCurvePoints(const float* xs, const float* ys, std::size_t count) noexcept {
  lfo_.setWaveform(LFO::Waveform::Custom);
  lfo_.setCustomCurve(xs, ys, count);
}

void Synth::setLfoLoopback(bool enabled, double start, double end) noexcept {
  lfo_loopback_enabled_.store(enabled, std::memory_order_relaxed);
  lfo_.setLoopback(enabled, start, end);
}
```

- [ ] **Step 5: noteOn で再トリガを配線**

`dsp/src/synth.cpp` の `void Synth::noteOn(int midi, int velocity)` 関数の先頭（`if (midi < 0 || midi > 127) return;` の直後）に追加:

```cpp
  if (lfo_loopback_enabled_.load(std::memory_order_relaxed)) {
    lfo_.retrigger();
  }
```

- [ ] **Step 6: テストが通ることを確認（Green）**

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS。

- [ ] **Step 7: WUB 風 loopback パッチが 2 秒レンダリングで有限・非無音のテストを書く（Red→Green 確認）**

`dsp/tests/test_synth.cpp` 末尾に追記:

```cpp
TEST_CASE("Synth: loopback custom curve renders finite non-silent audio") {
  moire::Synth synth;
  synth.setSampleRate(48000.0);
  const float xs[] = {0.0f, 0.12f, 0.25f, 0.38f, 0.5f, 0.62f, 0.75f, 0.88f, 1.0f};
  const float ys[] = {0.0f, 1.0f, 0.3f, 0.9f, 0.2f, 0.85f, 0.15f, 0.8f, 0.1f};
  synth.setLfoCustomCurvePoints(xs, ys, 9);
  synth.setLfoLoopback(true, 0.75, 1.0);
  synth.setLfoDepth(0.6);
  synth.setLfoDestination(2);  // Cutoff
  synth.setFilterCutoff(500.0);
  synth.noteOn(45, 110);
  const std::size_t n = 96000;  // 2 秒
  std::vector<float> l(n), r(n);
  synth.renderFrames(static_cast<std::uint32_t>(n), l.data(), r.data());
  double energy = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    CHECK(std::isfinite(l[i]));
    energy += static_cast<double>(l[i]) * l[i];
  }
  CHECK(energy > 0.0);  // 非無音
}
```

Run: `mise run test 2>&1 | tail -5`
Expected: 全テスト PASS。

- [ ] **Step 8: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add dsp/include/moire/synth.hpp dsp/src/synth.cpp dsp/tests/test_synth.cpp
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Add Synth custom curve points and loopback with noteOn retrigger"
```

---

## Task 3: ObjC++ ブリッジ

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`

このタスクは C++ 単体テストの対象外（Swift 側 Task 5/6 で利用）。ビルドが通ることを確認する。

- [ ] **Step 1: ヘッダに宣言を追加**

`ios/Moire/Bridging/MoireDSPKernel.h` の `- (void)setLfoCurvePreset:(int)preset NS_SWIFT_NAME(setLfoCurvePreset(_:));`（108 行付近）の直後に追加:

```objc
// LFO カスタムカーブを任意点列で設定し、波形を Custom にする (main thread)。
- (void)setLfoCurvePoints:(const float *)xs ys:(const float *)ys count:(int)count
    NS_SWIFT_NAME(setLfoCurvePoints(_:ys:count:));
// LFO loopback (Envelope モード)。enabled 時、noteOn で位相 0 に再トリガする。
- (void)setLfoLoopback:(BOOL)enabled start:(float)start end:(float)end
    NS_SWIFT_NAME(setLfoLoopback(_:start:end:));
```

- [ ] **Step 2: 実装を追加**

`ios/Moire/Bridging/MoireDSPKernel.mm` の `- (void)setLfoCurvePreset:(int)preset { _synth->setLfoCurvePreset(preset); }`（145 行付近）の直後に追加:

```objc
- (void)setLfoCurvePoints:(const float *)xs ys:(const float *)ys count:(int)count {
  _synth->setLfoCustomCurvePoints(xs, ys, static_cast<std::size_t>(count));
}

- (void)setLfoLoopback:(BOOL)enabled start:(float)start end:(float)end {
  _synth->setLfoLoopback(enabled, start, end);
}
```

- [ ] **Step 3: iOS プロジェクトを再生成してビルド確認**

Run: `mise run ios-build 2>&1 | tail -15`
Expected: ビルド成功（`** BUILD SUCCEEDED **`）。

- [ ] **Step 4: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Bridge LFO custom curve points and loopback to Synth"
```

---

## Task 4: AudioEngine ラッパ + 状態保持

**Files:**
- Modify: `ios/Moire/AudioEngine.swift`

- [ ] **Step 1: ラッパメソッドと状態保持プロパティを追加**

`ios/Moire/AudioEngine.swift` の `func setLfoCurvePreset(_ preset: Int) { kernel.setLfoCurvePreset(Int32(preset)) }`（235 行付近）の直後に追加:

```swift
    /// LFO カスタムカーブ点列 (将来の preset save / WUB パッチ供給用に保持)。
    private(set) var lfoCurveXs: [Float] = []
    private(set) var lfoCurveYs: [Float] = []
    private(set) var lfoLoopbackEnabled: Bool = false
    private(set) var lfoLoopStartX: Float = 0.0
    private(set) var lfoLoopEndX: Float = 1.0

    func setLfoCurvePoints(_ xs: [Float], _ ys: [Float]) {
        precondition(xs.count == ys.count, "xs/ys count mismatch")
        lfoCurveXs = xs
        lfoCurveYs = ys
        xs.withUnsafeBufferPointer { xp in
            ys.withUnsafeBufferPointer { yp in
                kernel.setLfoCurvePoints(xp.baseAddress!, ys: yp.baseAddress!, count: Int32(xs.count))
            }
        }
    }

    func setLfoLoopback(enabled: Bool, start: Float, end: Float) {
        lfoLoopbackEnabled = enabled
        lfoLoopStartX = start
        lfoLoopEndX = end
        kernel.setLfoLoopback(enabled, start: start, end: end)
    }
```

- [ ] **Step 2: ビルド確認**

Run: `mise run ios-build 2>&1 | tail -15`
Expected: ビルド成功。

- [ ] **Step 3: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add ios/Moire/AudioEngine.swift
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Add AudioEngine wrappers and state for LFO curve points and loopback"
```

---

## Task 5: CurveEditorModel（点操作の純ロジック）

**Files:**
- Create: `ios/Moire/CurveEditorModel.swift`
- Test: `ios/MoireTests/CurveEditorModelTests.swift`

- [ ] **Step 1: 失敗するテストを書く（Red）— 初期化と xs/ys**

`ios/MoireTests/CurveEditorModelTests.swift` を新規作成:

```swift
import XCTest
@testable import Moire

final class CurveEditorModelTests: XCTestCase {
    func testInitNormalizesEndpoints() {
        let m = CurveEditorModel(points: [CurvePoint(x: 0.3, y: 0.5), CurvePoint(x: 0.7, y: 0.2)])
        XCTAssertEqual(m.points.first?.x, 0.0)
        XCTAssertEqual(m.points.last?.x, 1.0)
        XCTAssertEqual(m.points.count, 2)
    }
}
```

- [ ] **Step 2: テストが失敗（ビルドエラー）することを確認**

Run: `mise run ios-gen && mise run ios-test 2>&1 | grep -i "CurveEditorModel\|error:" | head`
Expected: `CurveEditorModel` 未定義のコンパイルエラー。

- [ ] **Step 3: CurveEditorModel の骨格を実装（Green）**

`ios/Moire/CurveEditorModel.swift` を新規作成:

```swift
import Foundation

/// 正規化座標 (x,y ∈ [0,1]) の制御点。
struct CurvePoint: Equatable {
    var x: Float
    var y: Float
}

/// カスタムカーブの点操作を担う純ロジック。SwiftUI に依存しない。
struct CurveEditorModel: Equatable {
    private(set) var points: [CurvePoint]
    let maxPoints: Int
    var loopEnabled: Bool
    private(set) var loopStartIndex: Int
    private(set) var loopEndIndex: Int

    init(points: [CurvePoint], maxPoints: Int = 16,
         loopEnabled: Bool = false, loopStartIndex: Int = 0, loopEndIndex: Int = 1) {
        var pts = points.sorted { $0.x < $1.x }
        if pts.count < 2 {
            pts = [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 0)]
        }
        pts[0].x = 0.0
        pts[pts.count - 1].x = 1.0
        self.points = pts
        self.maxPoints = max(2, maxPoints)
        self.loopEnabled = loopEnabled
        let last = pts.count - 1
        let s = min(max(0, loopStartIndex), last - 1)
        self.loopStartIndex = s
        self.loopEndIndex = min(max(s + 1, loopEndIndex), last)
    }

    var xs: [Float] { points.map { $0.x } }
    var ys: [Float] { points.map { $0.y } }
    var loopStartX: Float { points[loopStartIndex].x }
    var loopEndX: Float { points[loopEndIndex].x }
}
```

- [ ] **Step 4: テストが通ることを確認（Green）**

Run: `mise run ios-test 2>&1 | grep -i "CurveEditorModelTests\|Test Suite.*passed\|failed" | head`
Expected: testInitNormalizesEndpoints PASS。

- [ ] **Step 5: addPoint のテストを書く（Red）**

`CurveEditorModelTests` に追加:

```swift
    func testAddPointInsertsInXOrder() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 1)])
        let idx = m.addPoint(x: 0.5, y: 0.4)
        XCTAssertEqual(idx, 1)
        XCTAssertEqual(m.points.map { $0.x }, [0.0, 0.5, 1.0])
    }

    func testAddPointStopsAtMax() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 1)], maxPoints: 2)
        XCTAssertNil(m.addPoint(x: 0.5, y: 0.5))
        XCTAssertEqual(m.points.count, 2)
    }
```

- [ ] **Step 6: テストが失敗することを確認（Red）**

Run: `mise run ios-test 2>&1 | grep -i "addPoint\|error:" | head`
Expected: `addPoint` 未定義のコンパイルエラー。

- [ ] **Step 7: addPoint を実装（Green）**

`CurveEditorModel` の `loopEndX` 算出プロパティの直後（struct 内）に追加:

```swift
    /// x 昇順を保って点を挿入する。最大点数に達していれば nil。
    @discardableResult
    mutating func addPoint(x: Float, y: Float) -> Int? {
        guard points.count < maxPoints else { return nil }
        let cx = min(max(x, 0.0), 1.0)
        let cy = min(max(y, 0.0), 1.0)
        var insertAt = points.count - 1
        for i in 1..<points.count where points[i].x >= cx {
            insertAt = i
            break
        }
        points.insert(CurvePoint(x: cx, y: cy), at: insertAt)
        if insertAt <= loopStartIndex { loopStartIndex += 1 }
        if insertAt <= loopEndIndex { loopEndIndex += 1 }
        return insertAt
    }
```

- [ ] **Step 8: テストが通ることを確認（Green）**

Run: `mise run ios-test 2>&1 | grep -i "Test Suite.*Moire.*passed\|failed" | head`
Expected: PASS。

- [ ] **Step 9: deletePoint のテストを書く（Red）**

`CurveEditorModelTests` に追加:

```swift
    func testDeletePointRefusesEndpoints() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)])
        XCTAssertFalse(m.deletePoint(at: 0))
        XCTAssertFalse(m.deletePoint(at: 2))
        XCTAssertEqual(m.points.count, 3)
    }

    func testDeletePointRemovesInterior() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)])
        XCTAssertTrue(m.deletePoint(at: 1))
        XCTAssertEqual(m.points.map { $0.x }, [0.0, 1.0])
    }
```

- [ ] **Step 10: テストが失敗することを確認（Red）**

Run: `mise run ios-test 2>&1 | grep -i "deletePoint\|error:" | head`
Expected: `deletePoint` 未定義のコンパイルエラー。

- [ ] **Step 11: deletePoint を実装（Green）**

`addPoint` の直後に追加:

```swift
    /// 中間点のみ削除する。両端 (index 0 / 末尾) は削除不可。
    @discardableResult
    mutating func deletePoint(at index: Int) -> Bool {
        guard index > 0, index < points.count - 1 else { return false }
        points.remove(at: index)
        let last = points.count - 1
        if loopEndIndex >= index { loopEndIndex = max(1, loopEndIndex - 1) }
        if loopStartIndex >= index { loopStartIndex = max(0, loopStartIndex - 1) }
        loopEndIndex = min(loopEndIndex, last)
        loopStartIndex = min(loopStartIndex, loopEndIndex - 1)
        return true
    }
```

- [ ] **Step 12: テストが通ることを確認（Green）**

Run: `mise run ios-test 2>&1 | grep -i "Test Suite.*Moire.*passed\|failed" | head`
Expected: PASS。

- [ ] **Step 13: movePoint のテストを書く（Red）**

`CurveEditorModelTests` に追加:

```swift
    func testMovePointLocksEndpointX() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 1)])
        m.movePoint(at: 0, toX: 0.4, y: 0.7)
        XCTAssertEqual(m.points[0].x, 0.0)
        XCTAssertEqual(m.points[0].y, 0.7, accuracy: 1e-6)
        m.movePoint(at: 1, toX: 0.4, y: 0.2)
        XCTAssertEqual(m.points[1].x, 1.0)
    }

    func testMovePointClampsInteriorBetweenNeighbors() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 0.5), CurvePoint(x: 1, y: 1)])
        m.movePoint(at: 1, toX: 2.0, y: 0.3)  // 右隣 1.0 を越えない
        XCTAssertLessThan(m.points[1].x, 1.0)
        XCTAssertGreaterThan(m.points[1].x, 0.0)
    }
```

- [ ] **Step 14: テストが失敗することを確認（Red）**

Run: `mise run ios-test 2>&1 | grep -i "movePoint\|error:" | head`
Expected: `movePoint` 未定義のコンパイルエラー。

- [ ] **Step 15: movePoint を実装（Green）**

`deletePoint` の直後に追加:

```swift
    /// 点を移動する。両端は x 固定 (y のみ)、中間点は隣接点間に x をクランプする。
    mutating func movePoint(at index: Int, toX x: Float, y: Float) {
        guard index >= 0, index < points.count else { return }
        let cy = min(max(y, 0.0), 1.0)
        if index == 0 || index == points.count - 1 {
            points[index].y = cy
            return
        }
        let eps: Float = 0.001
        let lo = points[index - 1].x + eps
        let hi = points[index + 1].x - eps
        points[index].x = min(max(x, lo), hi)
        points[index].y = cy
    }
```

- [ ] **Step 16: テストが通ることを確認（Green）**

Run: `mise run ios-test 2>&1 | grep -i "Test Suite.*Moire.*passed\|failed" | head`
Expected: PASS。

- [ ] **Step 17: loop スナップのテストを書く（Red）**

`CurveEditorModelTests` に追加:

```swift
    func testNearestPointIndex() {
        let m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)])
        XCTAssertEqual(m.nearestPointIndex(toX: 0.45), 1)
        XCTAssertEqual(m.nearestPointIndex(toX: 0.95), 2)
    }

    func testSetLoopSnapsAndKeepsOrder() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)])
        m.setLoopEnd(toNearestX: 0.95)
        m.setLoopStart(toNearestX: 0.55)  // end(=2) より手前にスナップ
        XCTAssertLessThan(m.loopStartIndex, m.loopEndIndex)
        XCTAssertEqual(m.loopEndIndex, 2)
    }
```

- [ ] **Step 18: テストが失敗することを確認（Red）**

Run: `mise run ios-test 2>&1 | grep -i "nearestPointIndex\|setLoop\|error:" | head`
Expected: 未定義のコンパイルエラー。

- [ ] **Step 19: スナップ系メソッドを実装（Green）**

`movePoint` の直後に追加:

```swift
    /// x に最も近い制御点の index。
    func nearestPointIndex(toX x: Float) -> Int {
        var best = 0
        var bestDist = Float.greatestFiniteMagnitude
        for (i, p) in points.enumerated() {
            let d = abs(p.x - x)
            if d < bestDist { bestDist = d; best = i }
        }
        return best
    }

    /// loop 開始を最寄り点にスナップ。end より手前を保証する。
    mutating func setLoopStart(toNearestX x: Float) {
        let idx = nearestPointIndex(toX: x)
        loopStartIndex = min(idx, loopEndIndex - 1)
    }

    /// loop 終了を最寄り点にスナップ。start より後ろを保証する。
    mutating func setLoopEnd(toNearestX x: Float) {
        let idx = nearestPointIndex(toX: x)
        loopEndIndex = max(idx, loopStartIndex + 1)
    }
```

- [ ] **Step 20: テストが通ることを確認（Green）**

Run: `mise run ios-test 2>&1 | grep -i "Test Suite.*Moire.*passed\|failed" | head`
Expected: 全テスト PASS。

- [ ] **Step 21: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add ios/Moire/CurveEditorModel.swift ios/MoireTests/CurveEditorModelTests.swift
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Add CurveEditorModel pure point-editing logic with tests"
```

---

## Task 6: CurveEditorView（SwiftUI 描画 + ジェスチャ）

**Files:**
- Create: `ios/Moire/CurveEditorView.swift`

SwiftUI ビューは単体テストしない（ロジックは Task 5 でテスト済み）。ビルドと `#Preview` で確認する。

- [ ] **Step 1: CurveEditorView を実装**

`ios/Moire/CurveEditorView.swift` を新規作成:

```swift
import SwiftUI

/// 点ベースのカスタムカーブエディタ。ドラッグで移動、タップで追加、ダブルタップで削除、
/// 上端の旗ハンドルで loop 区間 (最寄り点スナップ) を指定する。
struct CurveEditorView: View {
    @Binding var model: CurveEditorModel
    var onChange: (CurveEditorModel) -> Void

    @State private var dragIndex: Int?
    @State private var startedEmpty = false
    private let hitRadius: CGFloat = 24

    var body: some View {
        GeometryReader { geo in
            let w = geo.size.width
            let h = geo.size.height
            ZStack {
                Rectangle().fill(Color.black.opacity(0.85))

                if model.loopEnabled {
                    let x0 = CGFloat(model.loopStartX) * w
                    let x1 = CGFloat(model.loopEndX) * w
                    Rectangle()
                        .fill(Color.green.opacity(0.12))
                        .frame(width: max(0, x1 - x0))
                        .position(x: (x0 + x1) / 2, y: h / 2)
                }

                curvePath(w: w, h: h)
                    .stroke(Color.green, lineWidth: 2)

                ForEach(Array(model.points.enumerated()), id: \.offset) { _, p in
                    Circle()
                        .strokeBorder(Color.green, lineWidth: 2)
                        .background(Circle().fill(Color.black))
                        .frame(width: 12, height: 12)
                        .position(x: CGFloat(p.x) * w, y: (1 - CGFloat(p.y)) * h)
                }

                if model.loopEnabled {
                    loopHandle(x: CGFloat(model.loopStartX) * w, h: h, isStart: true, w: w)
                    loopHandle(x: CGFloat(model.loopEndX) * w, h: h, isStart: false, w: w)
                }
            }
            .contentShape(Rectangle())
            // ダブルタップ削除を最優先で拾い、残りのドラッグで移動/追加する。
            .highPriorityGesture(
                SpatialTapGesture(count: 2)
                    .onEnded { value in handleDoubleTap(at: value.location, w: w, h: h) }
            )
            .gesture(dragGesture(w: w, h: h))
        }
        .frame(height: 160)
    }

    private func curvePath(w: CGFloat, h: CGFloat) -> Path {
        Path { path in
            for (i, p) in model.points.enumerated() {
                let pt = CGPoint(x: CGFloat(p.x) * w, y: (1 - CGFloat(p.y)) * h)
                if i == 0 { path.move(to: pt) } else { path.addLine(to: pt) }
            }
        }
    }

    private func loopHandle(x: CGFloat, h: CGFloat, isStart: Bool, w: CGFloat) -> some View {
        // 視覚は 2pt の線、ヒット領域は 24pt の透明帯にする。
        ZStack {
            Rectangle().fill(Color.clear).frame(width: 24, height: h)
            Rectangle().fill(Color.blue).frame(width: 2, height: h)
        }
        .contentShape(Rectangle())
        .position(x: x, y: h / 2)
        .gesture(
            DragGesture(minimumDistance: 0)
                .onChanged { value in
                    let nx = Float(min(max(value.location.x / w, 0), 1))
                    if isStart { model.setLoopStart(toNearestX: nx) }
                    else { model.setLoopEnd(toNearestX: nx) }
                }
                .onEnded { _ in onChange(model) }
        )
    }

    private func dragGesture(w: CGFloat, h: CGFloat) -> some Gesture {
        DragGesture(minimumDistance: 0)
            .onChanged { value in
                if dragIndex == nil && !startedEmpty {
                    if let hit = nearestHit(to: value.startLocation, w: w, h: h) {
                        dragIndex = hit
                    } else {
                        startedEmpty = true
                    }
                }
                if let idx = dragIndex {
                    model.movePoint(at: idx,
                                    toX: Float(value.location.x / w),
                                    y: Float(1 - value.location.y / h))
                }
            }
            .onEnded { value in
                if dragIndex != nil {
                    onChange(model)
                } else if startedEmpty {
                    let moved = hypot(value.translation.width, value.translation.height)
                    if moved < 10 {
                        if model.addPoint(x: Float(value.startLocation.x / w),
                                          y: Float(1 - value.startLocation.y / h)) != nil {
                            onChange(model)
                        }
                    }
                }
                dragIndex = nil
                startedEmpty = false
            }
    }

    private func nearestHit(to location: CGPoint, w: CGFloat, h: CGFloat) -> Int? {
        var best: Int?
        var bestDist = hitRadius
        for (i, p) in model.points.enumerated() {
            let pt = CGPoint(x: CGFloat(p.x) * w, y: (1 - CGFloat(p.y)) * h)
            let d = hypot(pt.x - location.x, pt.y - location.y)
            if d < bestDist { bestDist = d; best = i }
        }
        return best
    }

    private func handleDoubleTap(at location: CGPoint, w: CGFloat, h: CGFloat) {
        if let idx = nearestHit(to: location, w: w, h: h), model.deletePoint(at: idx) {
            onChange(model)
        }
    }
}

#Preview {
    struct Wrap: View {
        @State var model = CurveEditorModel(
            points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.25, y: 1),
                     CurvePoint(x: 0.5, y: 0.2), CurvePoint(x: 0.75, y: 0.9),
                     CurvePoint(x: 1, y: 0.1)],
            loopEnabled: true, loopStartIndex: 2, loopEndIndex: 4)
        var body: some View { CurveEditorView(model: $model, onChange: { _ in }).padding() }
    }
    return Wrap()
}
```

- [ ] **Step 2: ビルド確認**

Run: `mise run ios-build 2>&1 | tail -15`
Expected: ビルド成功。

- [ ] **Step 3: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add ios/Moire/CurveEditorView.swift
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Add CurveEditorView SwiftUI point editor with loop handles"
```

---

## Task 7: ModulationPanel への組み込み + バインディング配線

**Files:**
- Modify: `ios/Moire/ModulationPanel.swift`
- Modify: `ios/Moire/SynthPanel.swift`
- Modify: `ios/Moire/ContentView.swift`

- [ ] **Step 1: ContentView に curve エディタ用の state を追加**

`ios/Moire/ContentView.swift` の `@State private var lfoCurvePreset: Int = 2  // Wobble2`（45 行付近）の直後に追加:

```swift
    @State private var lfoCurveModel = CurveEditorModel(
        points: [CurvePoint(x: 0, y: 1), CurvePoint(x: 0.25, y: 0),
                 CurvePoint(x: 0.5, y: 1), CurvePoint(x: 0.75, y: 0),
                 CurvePoint(x: 1, y: 1)])
```

- [ ] **Step 2: ModulationPanel にバインディングとエディタ表示を追加**

`ios/Moire/ModulationPanel.swift` の `@Binding var lfoCurvePreset: Int`（12 行付近）の直後に追加:

```swift
    @Binding var lfoCurveModel: CurveEditorModel
```

`ios/Moire/ModulationPanel.swift` の Custom 用 Picker ブロック（`if lfoWaveform == 4 { ... }`、58-72 行付近）の閉じ `}` の直後に、エディタとトグルを追加:

```swift
            if lfoWaveform == 4 {
                CurveEditorView(model: $lfoCurveModel) { m in
                    engine.setLfoCurvePoints(m.xs, m.ys)
                    engine.setLfoLoopback(enabled: m.loopEnabled, start: m.loopStartX, end: m.loopEndX)
                }
                Toggle("Loop", isOn: $lfoCurveModel.loopEnabled)
                    .font(.caption2)
                    .controlSize(.small)
                    .onChange(of: lfoCurveModel.loopEnabled) { _, _ in
                        engine.setLfoCurvePoints(lfoCurveModel.xs, lfoCurveModel.ys)
                        engine.setLfoLoopback(enabled: lfoCurveModel.loopEnabled,
                                              start: lfoCurveModel.loopStartX,
                                              end: lfoCurveModel.loopEndX)
                    }
            }
```

- [ ] **Step 3: 既存の preset Picker の onChange で点列も同期する**

`ios/Moire/ModulationPanel.swift` の `.onChange(of: lfoWaveform)`（139 行付近）と `.onChange(of: lfoCurvePreset)`（148 行付近）はそのまま残す（preset は「初期形状ロード」として機能）。preset 選択時にエディタモデルへ反映する処理は本タスクでは追加せず、preset と手描きは独立操作とする（spec の「preset はロード起点」に合致。手描き後は CurveEditorView の onChange が点列を送る）。

変更不要。次のステップへ。

- [ ] **Step 4: SynthPanel から ModulationPanel への受け渡しを追加**

`ios/Moire/SynthPanel.swift` の `@Binding var lfoCurvePreset: Int`（131 行付近）の直後に追加:

```swift
    @Binding var lfoCurveModel: CurveEditorModel
```

`ios/Moire/SynthPanel.swift` の `ModulationPanel(engine: engine, ...)` 呼び出し（306 行付近）の引数 `lfoCurvePreset: $lfoCurvePreset,` の直後に `lfoCurveModel: $lfoCurveModel,` を追加する。

- [ ] **Step 5: ContentView から SynthPanel への受け渡しを追加**

`ios/Moire/ContentView.swift` の SynthPanel（または該当する子ビュー）呼び出しで `lfoCurvePreset: $lfoCurvePreset,`（133 行付近）の直後に `lfoCurveModel: $lfoCurveModel,` を追加する。

- [ ] **Step 6: ビルド確認**

Run: `mise run ios-build 2>&1 | tail -20`
Expected: ビルド成功。バインディングの受け渡し漏れがあればここで型エラーになるので、該当箇所に `lfoCurveModel: $lfoCurveModel` を補う。

- [ ] **Step 7: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add ios/Moire/ModulationPanel.swift ios/Moire/SynthPanel.swift ios/Moire/ContentView.swift
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Wire CurveEditorView into ModulationPanel with loop toggle"
```

---

## Task 8: WUB パッチを 9 点カーブ + loopback へ更新

**Files:**
- Modify: `ios/Moire/ContentView.swift`

- [ ] **Step 1: applyWubPreset の LFO カーブ部を点列 + loopback に置き換える**

`ios/Moire/ContentView.swift` の `applyWubPreset()` 内、`lfoCurvePreset = 2  // Wobble2` / `lfoWaveform = 4  // Custom` / `engine.setLfoCurvePreset(2)`（357-359 行付近）の 3 行を次に置き換える:

```swift
        // ワブルの形状: 9 点の手描きカーブ + loop 区間 (Envelope モード)。原音 LFO0 を範に、
        // intro を一度通ってから末尾の 1 山をループさせる。値はコード上の初期値で、実機試聴で詰める前提。
        lfoWaveform = 4  // Custom
        let wubXs: [Float] = [0.0, 0.12, 0.25, 0.38, 0.5, 0.62, 0.75, 0.88, 1.0]
        let wubYs: [Float] = [0.0, 1.0, 0.3, 0.9, 0.2, 0.85, 0.15, 0.8, 0.1]
        lfoCurveModel = CurveEditorModel(
            points: zip(wubXs, wubYs).map { CurvePoint(x: $0, y: $1) },
            loopEnabled: true, loopStartIndex: 6, loopEndIndex: 8)
        engine.setLfoCurvePoints(wubXs, wubYs)
        engine.setLfoLoopback(enabled: true, start: wubXs[6], end: wubXs[8])
```

また、`lfoSyncDivision = 3  // 1/8`（353 行付近）の値はそのまま残すが、loop 区間 (0.75→1.0 = 全周期の 1/4) によって実効 wobble は分割数より速くなる点をコメントで補足するため、その行の末尾コメントを次に変更する:

```swift
        lfoSyncDivision = 3; engine.setLfoSyncDivision(3)  // 1/8 (loop 区間で実効周期は短くなる。試聴で調整)
```

- [ ] **Step 2: ビルド確認**

Run: `mise run ios-build 2>&1 | tail -15`
Expected: ビルド成功。

- [ ] **Step 3: 全テスト（DSP + iOS）が通ることを確認**

Run: `mise run test 2>&1 | tail -3 && mise run ios-test 2>&1 | grep -i "Test Suite.*Moire.*\(passed\|failed\)\|TEST EXECUTE" | tail`
Expected: DSP ctest 全 PASS、iOS テスト全 PASS。

- [ ] **Step 4: コミット**

```bash
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor add ios/Moire/ContentView.swift
git -C /Users/asonas/ghq/github.com/asonas/moire/.worktrees/feature/custom-curve-editor commit -m "Update WUB patch to use 9-point hand curve with loopback"
```

---

## 完了基準

- DSP: LFO の loopback / retrigger と Synth の点列 / loopback setter が単体・統合テストで担保されている。
- iOS: CurveEditorModel の点操作が単体テストで担保され、CurveEditorView が ModulationPanel の LFO1 Custom 時に表示され、手描き編集と loop 指定が DSP へ反映される。
- WUB パッチが 9 点カーブ + loopback を適用する。
- `mise run test` と `mise run ios-test` が全 PASS。

## マージ時の追加作業（このプランの範囲外、マージ直前に実施）

- `CHANGE.md` に本機能のサマリを追記する（MEMORY: changelog-on-merge ルール）。
- PR テンプレートがあれば従う。
