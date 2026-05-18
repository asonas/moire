# Effects: Chorus

## 概要

LFO で変調された短い delay を加えてコーラス効果を出す。rate / depth / mix の 3 パラメータ。Stereo 化されているのを活かして L / R で LFO 位相をずらすことで広がりのある音にする。

## モチベーション

Chorus はパッド / リード / アンサンブル系の音に厚みを加える定番エフェクトで、特に wavetable シンセでは Chorus を後段に置くだけで音が「製品っぽく」なる。技術的には Delay の short-time variant (5-50 ms) + LFO 変調なので、Delay proposal が実装済みなら追加コストは小さい。

## 想定スコープ

含むもの:

- `moire::ChorusEffect` クラス (per-channel short delay + LFO)
- 3 パラメータ atomic: `rate_hz [0.1, 8]`、`depth [0, 1]`、`mix [0, 1]`
- L / R で LFO 位相を 90° / 180° ずらして stereo width を生む
- iOS UI: Effects GroupBox に Chorus セクション

含まないもの:

- 多重 voice chorus (Roland Juno 等の 3 voice chorus)。シンプルな 1 voice から始める
- BPM 同期

## 設計上の論点

- **base delay time**: 5-50 ms 程度。固定 (例: 15 ms) で良いか、depth に応じて scale するか
- **内部 LFO**: 既存の `moire::LFO` クラスを使い回すか、Chorus 専用の小さな LFO を別途持つか。global LFO は moire のメイン LFO 1 つ専用にしているので、Chorus 内部に独立した LFO を持たせる方が綺麗
- **delay 補間**: 整数 sample 単位だとピッチが quantize される (zipper noise)。linear interpolation か all-pass interpolation が必要
- **L / R 位相ずれ**: 90° (sin / cos) と 180° のどちらが心地よいか。ハードコードで良い

## 関連

- Effects: Delay (proposed): 基盤となる delay buffer の経験を流用
- LFO (M5g): クラスは再利用しない (chorus 内部 LFO を別途持つ)
- 先行例: Boss CE-2 / Juno-60 / Vital Chorus

## ステータス

proposed
