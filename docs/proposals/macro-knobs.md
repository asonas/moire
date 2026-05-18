# Macro Knobs

## 概要

1 つのノブで複数のパラメータを同時に動かせる macro knob を 4 個追加する。各 macro はターゲット (どのパラメータを動かすか) と depth (どれだけ動かすか) を持ち、演奏中に音色を大きく変える表現を作れるようにする。

## モチベーション

Serum 2 や Massive で標準装備されている機能で、「1 つのつまみで音が劇的に変わる」ような表現を作れる。特にライブパフォーマンスや AUv3 化後の DAW 内オートメーションで威力を発揮する。同じパラメータを違う角度から制御できるので、保存したプリセットに「動き」を加えられる。

## 想定スコープ

含むもの:

- 4 macro slot
- 各 macro: ターゲットパラメータ 1 つ + depth (-1.0 ～ +1.0) + macro value (0 ～ 1)
- ターゲットの候補は LfoDestination と同じ系列 (Pitch / Cutoff / Volume / FramePosition / Pan + 場合により Filter Env Depth 等)
- iOS UI: Macro GroupBox に 4 つのノブと target Picker

含まないもの:

- 1 macro → 複数ターゲット (Serum 流の「macro 1 つに複数の routing」)。最初は 1:1 で十分
- 非線形 curve (S-curve / 指数 etc.)
- MIDI CC からの macro 制御 (将来 AUv3 化時に再検討)

## 設計上の論点

- **ターゲットパラメータの抽象化**: 現状の moire は各パラメータが個別の atomic として hard-coded されている。macro が任意のパラメータに routing するには「parameter handle」のような抽象化が必要。最初は LFO と同じ enum で限定するのが現実的
- **値の合成順序**: 
  - macro 値 → ターゲットパラメータの base に加算する? それとも乗算する?
  - 既存の atomic への書き込みを macro が定期的に行うのか、毎サンプル合成するのか
  - 推奨: 既存 atomic は user setting (slider 値) のまま保持、renderFrames が `effective = base + macro1 * depth + macro2 * depth ...` で合成
- **複数 macro が同じ target を持つ場合の合成**: 加算が普通
- **UI スペース**: 4 macro は GroupBox 1 つで持ち切れる。LazyVGrid の 7 番目 (3 行 × 2 列 + 4 行目左) になる
- **Preset save/load との関係**: macro 設定も preset に含める

## 関連

- Preset save/load (proposed): macro 設定の永続化に必須
- Mod matrix (proposed): macro は matrix の「source」の 1 種類になる。matrix を入れる段階で再設計が必要
- 先行例: Serum 2 macro knobs、Massive macro

## ステータス

proposed
