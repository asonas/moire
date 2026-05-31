# LFO テンポ同期 + polarity トグル 実装プラン (WUB ベース Phase 1-2/1-3)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development. TDD は Red → Green → Refactor を 1 ステップずつ。本ファイルの Task チェックボックスを更新しながら進める。

**Goal:** LFO に (1) 内部 BPM ベースのテンポ同期レート、(2) bipolar/unipolar の polarity トグルを追加する。ワブルのリズムを拍に同期させ、変調方向を選べるようにする。**両機能とも既定値 (sync off / bipolar) では現行挙動と完全一致**させ、既存テストを壊さない。

**前提となる発見:** `LFO::tick()` は全波形で `[-1, 1]` を返し、cutoff/pitch/volume への変調はすでに bipolar。よって追加するのは「bipolar 化」ではなく、bipolar を片方向に制限する unipolar 選択肢 (polarity トグル) である。

**Architecture:**
- テンポ同期は `Synth` 側で完結させ、`LFO` は純粋な Hz 駆動オシレータのまま保つ。`Synth` が BPM・sync 有効・division を保持し、実効 Hz を算出して `lfo_.setRateHz()` に流す (`updateLfoRate()` ヘルパ)。free-run 時のレートは別途 `lfo_free_rate_hz_` に記憶し、sync off に戻したとき復元する。
- polarity は変調ルーティングの問題なので `Synth::renderFrames` で適用。純粋関数 `apply_lfo_polarity(value, unipolar)` を `synth.hpp` に inline で置き、単体テスト可能にする。
- 観測用に `double lfoRateHz() const` を追加 (既存の `osc1Detune()` 等と同じ "Observation (test 用)" の慣習)。

**Tech Stack:** C++20 / doctest、`std::atomic`、Obj-C++ ブリッジ、SwiftUI。

**Resolved decisions:**
- BPM ソースは内部固定 (`setTempoBpm`, 既定 120)。現状 iOS standalone でホスト同期は無いため
- division enum (bridge 用 int): 0=1/1, 1=1/2, 2=1/4, 3=1/8, 4=1/16, 5=1/32, 6=1/4T, 7=1/8T, 8=1/16T, 9=1/8D, 10=1/4D
- 実効 Hz = `bpm / (60 * beats_per_cycle)`。beats_per_cycle は whole=4 拍を基準に各 division へ換算 (triplet は ×2/3、dotted は ×1.5)。`LFO::setRateHz` の clamp [0.01, 30] をそのまま通す
- polarity: 0=bipolar (既定, value そのまま [-1,1]) / 1=unipolar ((value+1)/2 で [0,1] に写像)
- 既定 sync off → free-run Hz、polarity bipolar → 現行挙動不変

---

## Task 1: テンポ同期 (DSP)

**Files:** Modify `dsp/include/moire/synth.hpp`, `dsp/src/synth.cpp`, `dsp/tests/test_synth.cpp`

### テストリスト

- [ ] **T1: sync off では setLfoRate がそのまま反映** — `setLfoRate(5.0)` → `lfoRateHz()==5.0`
- [ ] **T2: sync on / 1/4 / 120bpm → 2.0Hz** — division=2(1/4), bpm=120
- [ ] **T3: sync on / 1/8 / 120bpm → 4.0Hz**
- [ ] **T4: triplet (1/8T) / 120bpm → 6.0Hz** — beats=0.5×2/3=1/3
- [ ] **T5: sync off に戻すと free-run レートが復元される**
- [ ] **T6: sync on 中に bpm を変えると実効レートが追従する**

### 進め方

- [ ] Step 1: `synth.hpp` に setter 宣言 (`setTempoBpm`, `setLfoSyncEnabled`, `setLfoSyncDivision`)、観測 `lfoRateHz()`、atomic (`tempo_bpm_{120}`, `lfo_sync_enabled_{false}`, `lfo_sync_division_{2}`, `lfo_free_rate_hz_{1.0}`)、private `updateLfoRate()` を追加
- [ ] Step 2 (T1): `setLfoRate` を `lfo_free_rate_hz_` 保存 + `updateLfoRate()` 呼びに変更。`updateLfoRate` は sync off なら free rate を `lfo_.setRateHz`。`lfoRateHz()` は `lfo_.rateHz()` を返す
- [ ] Step 3 (T2,T3): division→beats テーブルと実効 Hz 算出を実装、sync on 経路を通す
- [ ] Step 4 (T4): triplet 係数
- [ ] Step 5 (T5): sync off 復元
- [ ] Step 6 (T6): bpm 変更で `updateLfoRate()` 再計算
- [ ] Refactor: beats テーブルと算出を整理

---

## Task 2: polarity トグル (DSP)

**Files:** Modify `dsp/include/moire/synth.hpp`, `dsp/src/synth.cpp`, `dsp/tests/test_synth.cpp`

### テストリスト

- [ ] **T7: apply_lfo_polarity (bipolar)** — `(-1,false)=-1, (1,false)=1, (0,false)=0`
- [ ] **T8: apply_lfo_polarity (unipolar)** — `(-1,true)=0, (1,true)=1, (0,true)=0.5`
- [ ] **T9: 既定 bipolar で renderFrames 出力が現行と一致** (回帰)
- [ ] **T10: unipolar + cutoff + 正 depth で変調が片方向** — レンダリングで bipolar と出力が変わる

### 進め方

- [ ] Step 1 (T7,T8): `synth.hpp` に `inline float apply_lfo_polarity(float, bool) noexcept`
- [ ] Step 2: `setLfoPolarity(int)` + atomic `lfo_polarity_{0}` を追加
- [ ] Step 3 (T9,T10): `renderFrames` で `lfo_.tick()` 直後に polarity 適用 → `lfo_mod` を算出。既定 bipolar で一致を確認

---

## Task 3: ブリッジ + UI

**Files:** Modify `MoireDSPKernel.h/.mm`, `AudioEngine.swift`, `ModulationPanel.swift`, `MoireDSPKernelTests.swift`, `CHANGE.md`

- [ ] Step 1: `.h/.mm` に `setTempoBpm` / `setLfoSyncEnabled` / `setLfoSyncDivision` / `setLfoPolarity`
- [ ] Step 2: `AudioEngine` ラッパー
- [ ] Step 3: `ModulationPanel` の LFO ブロックに Sync トグル + division Picker + polarity Picker。sync on 時は Rate ノブを division Picker に切替表示
- [ ] Step 4: kernel テスト 1 本 (sync on で出力周期が変わる、または rate 観測)
- [ ] Step 5: iOS ビルド + テスト (iPad Pro 13-inch M5 / iOS 26.5)、`CHANGE.md` 追記

---

## 完了条件

- `mise run test` 全 green (新規テスト含む)、`-Werror` 通過
- 既定 (sync off / bipolar) で既存挙動・既存テスト不変
- iOS 全テスト green
- `CHANGE.md` 追記
