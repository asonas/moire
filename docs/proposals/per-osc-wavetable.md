# Per-Oscillator Wavetable

## 概要

Osc 1 と Osc 2 にそれぞれ独立した wavetable ファイルを割り当てられるようにする。現状は 1 つの `WavetableStore` を 2 つの voice が共有しているが、これを 2 つの store に分離し、UI 上で Osc ごとに Picker を用意する。

## モチベーション

M5i で 2 oscillator 構成にしたが、両 osc が同じ wavetable を共有しているため「キャラクターの全く違う 2 音を重ねる」というシンセらしい使い方ができない。Serum / Vital では各 osc が独立した波形を持つことが前提で、これが揃うと音作りの幅が大きく広がる。

## 想定スコープ

含むもの:

- `WavetableStore` を 2 つ Synth に持たせる (`store_osc1_`, `store_osc2_`)
- VoiceSlot は 2 つの store への参照経由でサンプル取得 (現状の `voice.processSample(store, ...)` のシグネチャは活用できる)
- `Synth::loadOsc1Wavetable` / `loadOsc2Wavetable` setter
- UI: 既存の wavetable Picker を「Osc 1 Wavetable」「Osc 2 Wavetable」の 2 つに分割
- Osc 2 が空 (load されていない) のときの挙動: 無音または Osc 1 と同じ波形にフォールバック

含まないもの:

- Wavetable editor (built-in での編集機能)。別 proposal で
- Wavetable browser / preview。別 proposal で

## 設計上の論点

- **メモリコスト**: mipmap 9 段 × 2 store = 元の 2 倍。1 wavetable が 256 frame の場合、約 18 MB → 36 MB。M5i 時点でも数十 MB なので許容範囲だが要確認
- **Osc 2 未ロード時の fallback**: Osc 1 と同じ store を参照する? それとも内蔵 sine を独立して持つ? Osc 1 と同じ store の方がシンプル (`engine.loadOsc2Wavetable(同名)` を呼ばずに済む)
- **WavetableStore のクラス変更要否**: 現状の `processSample(const WavetableStore& store, ...)` はそのまま使えるので変更不要
- **UI Picker 2 つを縦に並べるか横並びか**: スペース的に縦並びが現実的。Oscillators GroupBox の最上段に各 osc セクションの先頭で Picker を表示
- **既存の Picker (内部 sine + bundled wavetables) の置き場**: Oscillators GroupBox に取り込むか、独立した Wavetable GroupBox として残すか

## 関連

- M5i Multi-oscillator: 前提
- Waveform Visualizer: per-osc wavetable と組み合わせると視覚的に「Osc 1 と Osc 2 が違う波形を出している」のが確認できる
- 先行例: Serum 2 / Vital の Osc セクション

## ステータス

proposed
