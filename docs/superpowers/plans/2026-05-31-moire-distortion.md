# Distortion 段 実装プラン (WUB ベース Phase 1-1)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development. TDD は Red → Green → Refactor を 1 ステップずつ。plan.md 代わりに本ファイルの Task チェックボックスを更新しながら進める。

**Goal:** master 出力段 (voice 合算後・最終 soft_clip 前) に波形整形ディストーション段を追加する。drive と mode と mix の 3 パラメータを持ち、**デフォルト (mode=None) では完全バイパス**して既存テストを 1 つも壊さないことを保証する。ベースの「太さ・歪み・グロウル」を作る土台。

**Architecture:** 新規 `moire::Distortion` クラス (`dsp/include/moire/distortion.hpp` + `dsp/src/distortion.cpp`)。状態を持たない per-sample 波形整形器 (フィルタ状態なし)。`Synth` に `Distortion` メンバ 1 つと atomic パラメータ 3 つ (`dist_mode_`, `dist_drive_`, `dist_mix_`) を追加。`renderFrames` の `soft_clip` 直前で `sum_l` / `sum_r` に適用する。soft_clip は最終セーフティリミッタとして残す。

**Tech Stack:** C++20 / doctest、`std::atomic`、`std::tanh` / `std::clamp`、Obj-C++ ブリッジ、SwiftUI。

**Resolved decisions:**
- 挿入位置: master 段 (per-voice ではなく合算後)。Serum の FX ラック相当でシンプル
- mode: `None` (bypass) / `Soft` (tanh) / `Asym` (非対称・偶数次倍音) / `Hard` (ハードクリップ)。enum + `setDistortionMode(int)`
- drive: `[0, 1]` → pre-gain にマップ (`1 + drive * 23` で最大 24x 程度)。出力は mode ごとに [-1,1] に収まる整形
- mix: `[0, 1]` dry/wet。mix=0 で dry (整形を完全スキップ)、mix=1 で fully wet
- デフォルト mode=None / drive=0 / mix=1 → 完全 identity。既存の synth テストは不変
- L/R 独立に同一パラメータで process

---

## Task 1: Distortion クラス (DSP コア)

**Files:**
- Create: `dsp/include/moire/distortion.hpp`
- Create: `dsp/src/distortion.cpp`
- Create: `dsp/tests/test_distortion.cpp`
- Modify: `dsp/CMakeLists.txt` (src 追加)
- Modify: `dsp/tests/CMakeLists.txt` (test 追加)

### テストリスト (Distortion 単体)

- [ ] **T1: None モードは恒等写像** — 任意の入力 x に対し `process(x) == x` (default 状態でもある)
- [ ] **T2: Hard モードは ±1 にクランプ** — 大きな入力 (例 5.0) で出力が 1.0、−5.0 で −1.0
- [ ] **T3: Soft モードは有界かつ小信号でほぼ素通し** — `|process(x)| < 1`、かつ x=0.01 で出力 ≈ 入力 (誤差小)
- [ ] **T4: drive を上げると同一入力でより飽和する** — 固定入力 0.3 で drive 大の方が出力絶対値が大 (Soft モード、飽和方向)
- [ ] **T5: mix=0 は mode によらず dry** — Hard モードでも mix=0 なら `process(x) == x`
- [ ] **T6: Asym モードは非対称** — `process(x) != -process(-x)` となる x が存在 (偶数次倍音の根拠)

各テストは Setup (Distortion 構築 + setter) / Execution (process) / Assertion の 3 部構成。アサーションから書き始める。

### 進め方

- [ ] **Step 1 (T1, Red→Green):** `distortion.hpp` に enum `Mode{None,Soft,Asym,Hard}` と `setMode/setDrive/setMix`、`float process(float) const noexcept` を宣言。`distortion.cpp` で None=identity だけ実装。CMake に登録し T1 を通す
- [ ] **Step 2 (T2):** Hard モード実装 (`std::clamp(x*gain, -1, 1)`)。gain は drive マップ
- [ ] **Step 3 (T3):** Soft モード実装 (`std::tanh(x*gain)`)。小信号で tanh(x)≈x を利用
- [ ] **Step 4 (T4):** drive マップ確定 (`pre_gain = 1 + drive*23`)。setter 反映を検証
- [ ] **Step 5 (T5):** mix 実装 (`out = x*(1-mix) + shaped*mix`)。mix=0 早期 return も可
- [ ] **Step 6 (T6):** Asym 実装 (正負で異なる整形、例: 正は tanh、負は tanh を浅く、または `tanh(x*g + bias)` 系)。非対称性を assert
- [ ] **Refactor:** drive→gain マップとモード分岐を整理。重複排除

---

## Task 2: Synth への統合

**Files:**
- Modify: `dsp/include/moire/synth.hpp`
- Modify: `dsp/src/synth.cpp`
- Modify: `dsp/tests/test_synth.cpp`

### テストリスト

- [ ] **T7: デフォルトで既存出力と一致 (bypass 保証)** — distortion 未設定の Synth が、ノート on 後の数サンプルで従来と同じ出力 (mode=None なので当然だが、回帰防止の明示テスト)
- [ ] **T8: distortion 有効化で出力が変化** — 同一ノートで Hard/高 drive を設定すると出力 RMS または波形が変わる (整形が効いている証拠)

### 進め方

- [ ] **Step 1 (Structural):** `synth.hpp` に `#include "moire/distortion.hpp"`、`Distortion distortion_` メンバ、`std::atomic` 3 つ (`dist_mode_{None}`, `dist_drive_{0}`, `dist_mix_{1}`)、setter 宣言 (`setDistortionMode(int)/setDistortionDrive(double)/setDistortionMix(double)`) を追加。テスト前後で全テスト green を確認
- [ ] **Step 2 (T7, Behavioral):** `renderFrames` で atomic を load し `distortion_` に反映、`soft_clip(sum_l)` を `soft_clip(distortion_.process(sum_l))` に変更。mode=None で完全一致を確認 (既存 synth テスト全 green が回帰テスト)
- [ ] **Step 3 (T8):** distortion 有効化で出力変化を assert
- [ ] **Refactor:** atomic load 位置を他パラメータ (line 297-305) と揃える

---

## Task 3: Obj-C++ ブリッジ

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/MoireTests/MoireDSPKernelTests.swift`

既存の `setFilterResonance` パターン (h で `NS_SWIFT_NAME`、mm で `_synth->...` フォワード) に倣う。

- [ ] **Step 1:** `.h` に `setDistortionMode:` / `setDistortionDrive:` / `setDistortionMix:` を宣言
- [ ] **Step 2:** `.mm` で `_synth->setDistortion...` へフォワード
- [ ] **Step 3:** `MoireDSPKernelTests.swift` に kernel 経由で drive を上げると renderFrames 出力が変化する 1 テストを追加 (stereo API `renderFrames(_:intoLeft:right:)` を使用)

---

## Task 4: Swift / UI

**Files:**
- Modify: `ios/Moire/AudioEngine.swift`
- Create or Modify: `ios/Moire/SynthPanel.swift` または新規 `DistortionPanel.swift`
- Modify: `ios/Moire/ContentView.swift` (パネル配置)

- [ ] **Step 1:** `AudioEngine` に `setDistortionMode/Drive/Mix` ラッパーと初期値伝搬を追加
- [ ] **Step 2:** Distortion パネル UI。mode の Picker (None/Soft/Asym/Hard)、drive ノブ ([0,1])、mix ノブ ([0,1])。既存 `KnobControl` を流用
- [ ] **Step 3:** `ContentView` にパネルを配置 (FilterPanel の近く)
- [ ] **Step 4:** `#Preview` でモックを表示

---

## 完了条件

- `mise run test` で DSP テスト全 green (新規 T1-T8 含む)
- `mise run build` 成功
- iOS 側ビルド検証 (本マシンに iOS SDK が無い場合はビルド到達確認のみ)
- mode=None デフォルトで既存テスト・既存音が不変であること
- `CHANGE.md` に機能サマリを追記してから main にマージ
