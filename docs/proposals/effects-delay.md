# Effects: Delay

## 概要

Stereo delay エフェクトを最終出力経路に追加する。time / feedback / mix の 3 パラメータで操作する基本型。最初に取り掛かる effect として、effect 抽象化のたたき台にする。

## モチベーション

エフェクトはシンセの表現力を一段引き上げる定番要素で、Delay は実装が最も単純で効果が大きい。Delay を最初に入れることで「output 経路に effect chain を挟む」アーキテクチャを moire に持ち込めるため、後続の Chorus / Reverb がスムーズに追加できる。Serum 2 でも Delay は 8 effect slot の主要メンバ。

## 想定スコープ

含むもの:

- `moire::DelayEffect` クラス (per-channel ring buffer + feedback + dry/wet)
- `Synth::renderFrames` の soft_clip 直前または直後に delay を挟む
- 3 パラメータ atomic: `time_ms [1, 2000]`、`feedback [0, 0.95]` (0.95 cap で発散防止)、`mix [0, 1]`
- L / R 独立の delay line (ping-pong は別 proposal)
- iOS UI: Effects GroupBox に Delay セクション

含まないもの:

- ping-pong delay (L → R → L フィードバック)。別 proposal で
- BPM 同期 (8th note / 16th note 等)。プロジェクト全体での tempo 概念がないので後回し
- 高音域減衰 (low-pass on feedback)。第二段で

## 設計上の論点

- **Delay buffer のサイズ**: 2000 ms × 48 kHz × 2 ch = 192k float = 768 KB。動的確保せず static で持つ前提。RT-safe
- **time 変更時のクリック**: time を動かすと読み取り位置が飛ぶのでクリックが出る。option: 1) パラメータ smoothing (atomic に直接書かず、RT 側で 1 オーダー LPF で滑らかに追従)、2) crossfade。まずは smoothing で対応
- **feedback の発散防止**: feedback > 1 で爆発するので clamp [0, 0.95]
- **mix の curve**: linear / equal-power。Serum / Vital は linear が多い印象。まず linear
- **effect chain の抽象化**: 1 つの effect しかないうちは `Synth` 内に直接 `DelayEffect delay_` を持つだけで十分。Chorus / Reverb を増やす段で chain 化を考える
- **per-voice vs post-mix**: post-mix (全 voice を soft_clip した後) が一般的。voice 数による負荷が出ない

## 関連

- Effects: Chorus (proposed): delay の short-time variant
- Effects: Reverb (proposed): 内部に複数の delay を持つ
- 先行例: Serum 2 Delay slot、Vital Delay

## ステータス

proposed
