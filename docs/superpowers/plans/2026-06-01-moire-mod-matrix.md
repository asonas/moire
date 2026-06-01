# Mod マトリクス 実装プラン (WUB ベース Phase 2-2)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development。TDD は Red → Green → Refactor を 1 ステップずつ。`mise run format` は使わない (ローカル clang-format がコミット様式と乖離するため手動整形)。

**Goal:** 1 つの LFO を複数の宛先 (cutoff / volume / pitch / frame / pan) へ amount 付きで同時ルーティングできる **mod マトリクス**を追加する。Serum プリセットの「LFO0 → cutoff + drive + volume + warp …」という同時変調を再現する核心機能。**スロット既定は None で、既存挙動・既存テストは完全不変**。

**Architecture:**
- 固定 4 スロット。各スロット `{source, destination, amount}`。今回 source は `None` / `Lfo` のみ実装 (FilterEnv・複数 LFO は後続)。
- `renderFrames` の per-sample 変調適用を**宛先別アキュムレータ**にリファクタ: `pitch_semitones_mod` / `cutoff_octaves_mod` / `vol_mod` / `frame_pos_offset` / `pan_shift`。
  - 既存の「LFO 単一 dest」(lfo_depth 使用) はアキュムレータへ `+=` する形に置き換え (挙動同値)。
  - 各スロットは `lfo_value * amount` を該当アキュムレータへ `+=`。
- スロット設定はブロック先頭で atomics から一度だけ load。pan 変調有無は `lfo_dest==Pan || いずれかのスロット dest==Pan` で事前判定。
- LFO 値はグローバルなので per-voice 評価は不要 (cutoff は voice ループ内だが LFO 寄与はループ前に確定)。

**Resolved decisions:**
- スロット数 4 (`kModSlots`)
- source: 0=None, 1=Lfo。destination: 0=None,1=Pitch,2=Cutoff,3=Volume,4=FramePosition,5=Pan (`setLfoDestination` と同じ並び)
- amount: `[-1, 1]` (bipolar)。dest スケールは既存と同一 (cutoff ±4oct、pitch ±12半音、volume ×(1+v*0.5)、frame ×num_frames、pan shift)
- 既存の単一 LFO dest / filter env→cutoff と**並存 (加算)**。全スロット None で完全不変
- UI: ModulationPanel に「Matrix」セクション (4 行: dest Picker + amount ノブ。source は当面 Lfo 固定表示)

**Tech Stack:** C++20 / doctest、`std::atomic`、Obj-C++ ブリッジ、SwiftUI。

---

## Task 1: mod スロットの DSP

**Files:** Modify `dsp/include/moire/synth.hpp`, `dsp/src/synth.cpp`, `dsp/tests/test_synth.cpp`

### テストリスト

- [ ] **T1: スロット (Lfo→Cutoff, amount=a) は単一 dest (Cutoff, depth=a) と同値** — 等価性で回帰の土台
- [ ] **T2: 2 スロット同時 (Lfo→Cutoff + Lfo→Volume) で、単一 cutoff のみと出力が変わる** — 複数宛先の実証
- [ ] **T3: 全スロット None なら出力は従来と完全一致** (回帰)
- [ ] **T4: amount=0 のスロットは寄与しない**

### 進め方

- [ ] Step 1 (Structural): `renderFrames` の単一 dest switch を宛先別アキュムレータ方式へリファクタ。既存テスト全 green を確認 (挙動同値)
- [ ] Step 2: `kModSlots=4`、atomics (`mod_src_[]`, `mod_dst_[]`, `mod_amt_[]`)、`setModSlot(int index, int source, int destination, double amount)` を追加
- [ ] Step 3 (T1-T4): スロット寄与をアキュムレータへ加算。等価性・複数宛先・回帰・ゼロを検証

---

## Task 2: ブリッジ + UI

**Files:** Modify `MoireDSPKernel.h/.mm`, `AudioEngine.swift`, `ModulationPanel.swift`, `ContentView.swift`, `SynthPanel.swift`, `MoireDSPKernelTests.swift`, `CHANGE.md`

- [ ] Step 1: `.h/.mm` に `setModSlot:source:destination:amount:` (または 4 引数)
- [ ] Step 2: `AudioEngine` ラッパー
- [ ] Step 3: ModulationPanel に Matrix セクション (4 行: dest Picker + amount ノブ)。状態は ContentView に配列 or 個別 @State で保持し結線
- [ ] Step 4: kernel テスト 1 本 (2 スロットで出力変化)
- [ ] Step 5: iOS ビルド + テスト、`CHANGE.md` 追記

---

## 完了条件

- `mise run test` 全 green、`-Werror` 通過
- 全スロット None で既存挙動・既存テスト不変
- iOS 全テスト green
- `CHANGE.md` 追記

## 後続 (本 PR 外)

- mod source に FilterEnv / 複数 LFO / velocity / macro を追加
- 既存の単一 LFO dest をマトリクスへ統合 (現状は並存)
