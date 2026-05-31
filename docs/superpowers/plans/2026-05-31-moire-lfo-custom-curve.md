# カスタムカーブ LFO 実装プラン (WUB ベース Phase 2-1)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development。TDD は Red → Green → Refactor を 1 ステップずつ。本ファイルの Task チェックボックスを更新しながら進める。

**Goal:** LFO に任意の点列で定義する**カスタムカーブ波形**を追加する。ダブステップ・ワブルの「手描きカーブ形状」を再現できるようにする。第一版の UI は組み込みカーブプリセットの選択とし、ドラッグ編集エディタは後続とする。**既定 (Sine/従来波形) では現行挙動と完全一致**させる。

**Architecture:**
- カーブは点列 (x, y) を main thread で固定長 LUT (256) に区分線形ラスタライズし、`ScopeCapture` と同じ **ダブルバッファ + atomic index** で公開。audio thread は LUT を読むだけ (RT セーフ)。
- カーブ y は `[0, 1]` (Serum 流・描画しやすい)。LFO 出力は他波形と揃え `2y - 1` で `[-1, 1]` に写像 → 既存 depth / polarity トグルと自然に合成。
- 純粋関数 `rasterize_lfo_curve(xs, ys, count, lut)` を独立させ単体テスト。LUT 評価は phase→index。
- 波形 enum に `Custom = 4` を追加。`LFO::setCustomCurve(xs, ys, count)` で公開。
- `Synth::setLfoCurvePreset(int)` が C++ 側の組み込みカーブ表から点列を選び `lfo_.setCustomCurve` を呼ぶ。ブリッジはこの int 1 個で済ませ、配列を Obj-C 経由で渡さない。

**Tech Stack:** C++20 / doctest、`std::atomic`、ダブルバッファ、Obj-C++ ブリッジ、SwiftUI。

**Resolved decisions:**
- LUT サイズ 256、線形補間。点列の最大数 16
- カーブ y は `[0,1]`、LFO 出力は `2y-1` で `[-1,1]`
- 第一版 UI: 波形 Picker に "Custom" を追加 + Custom 選択時にカーブプリセット Picker を表示。ドラッグ編集は後続 PR
- 組み込みプリセット (案): 0=Down Ramp(1→0)、1=Up Ramp(0→1)、2=Wobble2(1→0→1→0→1)、3=Pulse、4=Sine-ish
- 既定波形は Sine のまま。Custom を選ばない限り挙動不変

---

## Task 1: カーブのラスタライズ (純粋関数, DSP)

**Files:** Create `dsp/include/moire/lfo_curve.hpp`, `dsp/src/lfo_curve.cpp`, `dsp/tests/test_lfo_curve.cpp`; Modify CMake×2

### テストリスト

- [ ] **T1: 2点直線 (0,0)-(1,1) → LUT は線形ランプ** — lut[0]≈0, lut[mid]≈0.5, lut[last]≈1
- [ ] **T2: 2点 (0,1)-(1,0) → 下降ランプ**
- [ ] **T3: 多点 (0,0)-(0.5,1)-(1,0) → 三角** — lut[mid]≈1
- [ ] **T4: count<2 は安全 (全要素 0、またはあれば ys[0])**
- [ ] **T5: x が範囲外/未ソートでもクラッシュしない (クランプ)**

### 進め方

- [ ] Step 1 (T1): `rasterize_lfo_curve(const float* xs, const float* ys, std::size_t count, std::span<float> lut)` を宣言・実装。区分線形
- [ ] Step 2-5: 下降/三角/退化/クランプを順に

---

## Task 2: LFO への Custom 波形統合 (DSP)

**Files:** Modify `dsp/include/moire/lfo.hpp`, `dsp/src/lfo.cpp`, `dsp/tests/test_lfo.cpp`

### テストリスト

- [ ] **T6: 既定波形 Sine の tick は従来と不変** (回帰)
- [ ] **T7: Custom + 上昇ランプカーブで、phase 進行に伴い tick 出力が単調増加** (2y-1 で [-1,1])
- [ ] **T8: Custom カーブ更新がダブルバッファで反映される** (カーブ差し替え後に出力が変わる)

### 進め方

- [ ] Step 1: `Waveform::Custom = 4` 追加。LUT 2 枚 + `std::atomic<std::uint32_t> curve_index_`、`setCustomCurve(xs,ys,count)` (inactive にラスタライズ→flip)
- [ ] Step 2 (T7): `tick()` の Custom 分岐で active LUT を phase 補間し `2*y-1` を返す
- [ ] Step 3 (T8): 差し替え反映

---

## Task 3: Synth プリセット経路 (DSP)

**Files:** Modify `dsp/include/moire/synth.hpp`, `dsp/src/synth.cpp`, `dsp/tests/test_synth.cpp`

- [ ] **T9: setLfoCurvePreset(int) で波形が Custom になり出力が変わる**
- [ ] Step: `setLfoCurvePreset(int)` を追加。C++ 内の組み込みカーブ表から点列を選び `lfo_.setCustomCurve` + waveform を Custom に。`setLfoWaveform` の 4→Custom マッピングも追加

---

## Task 4: ブリッジ + UI

**Files:** Modify `MoireDSPKernel.h/.mm`, `AudioEngine.swift`, `ModulationPanel.swift`, `MoireDSPKernelTests.swift`, `CHANGE.md`

- [ ] Step 1: `.h/.mm` に `setLfoCurvePreset:`
- [ ] Step 2: `AudioEngine` ラッパー
- [ ] Step 3: 波形 Picker に "Custom" tag(4) を追加。Custom 選択時にカーブプリセット Picker を表示
- [ ] Step 4: kernel テスト 1 本 (preset 適用で出力変化)
- [ ] Step 5: iOS ビルド + テスト、`CHANGE.md` 追記

---

## 完了条件

- `mise run test` 全 green、`-Werror` 通過。`mise run format` は使わない (ローカル clang-format がコミット様式と乖離し全churnを生むため手動整形)
- 既定 (Custom 未選択) で既存挙動・既存テスト不変
- iOS 全テスト green
- `CHANGE.md` 追記

## 後続 (本 PR 外)

- カーブのドラッグ編集エディタ (SwiftUI Canvas + gesture)
- WUB プリセット組み立てと実機検証 (Phase 2 完了後)
