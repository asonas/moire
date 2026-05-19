# Waveform Visualizer

## 概要

Serum 2 のようにシンセが今鳴らしている波形を視覚的に確認できるビジュアライザーを追加する。最終出力のステレオ scope と、各 oscillator の素の波形 (フィルター / エンベロープ適用前) を 2 つ並べて表示する。

## モチベーション

現在の moire は耳で挙動を確認するしかなく、Wavetable のフレーム位置を動かしたりオシレーターの detune を弄った時に「何が変化しているのか」を音以外で把握する手段がない。Serum / Vital のような視覚フィードバックがあると、音作りのフィードバックループが一段速くなる。LFO や Filter envelope のような時間変調も「効いているか」が一目で分かるようになる。

## 想定スコープ

含むもの:

- 最終出力 stereo scope (L / R を別色で重ねるか、L のみ表示するか要 decide)
- Osc 1 の素波形 scope (envelope / filter / soft_clip 適用前)
- Osc 2 の素波形 scope (osc2_enabled の時のみ表示)
- 更新頻度はおそらく 30 fps

含まないもの:

- スペクトラム表示 (FFT 表示)。別 proposal で
- 3D wavetable プレビュー (Serum 風に「隣のフレームまで見える」スタイル)。別 proposal で
- ピーク / RMS メーター。別途検討

## 設計上の論点

- **scope のサンプル数**: 256 / 512 / 1024。多いほど描画は重く、少ないと 1 周期未満になり読み取りづらい。440 Hz @ 48 kHz なら 1 周期 ≈ 109 サンプル、512 で約 4 周期分なので妥当か
- **kernel → UI のサンプル受け渡し方**: RT スレッドが書き込むリングバッファを kernel に持たせ、UI スレッドが `getScopeSamples(int oscIndex, float* out, int n)` で 1 ブロック分 copy する。lock-free な atomic write index + UI 側 read だけ
- **per-osc scope は voice 集約か、特定 voice のみか**: 集約 (全 active voice の voice1 出力を加算) のほうが「Osc 1 の音」に近い。代表 voice 1 つだけだと和音時に意味が薄れる
- **描画 API**: SwiftUI Canvas (`@Observable` で 30 fps polling) か Metal。Canvas で十分軽い想定
- **L / R 表示方法**: 2 トレース重ね (色分け) / 上下分割 / モノ和算。シンプルさで言うと上下分割が一番見やすい

## 関連

- M5g LFO: LFO による frame_position / cutoff 変調が視覚で見えるようになる
- M5h Stereo: stereo L / R を別々に表示するなら必須の入力
- M5i Multi-oscillator: per-osc 波形が成立する前提
- 先行例: Serum 2 osc section の 2D 波形表示、Vital のオシレーター scope

## ステータス

implemented (feature/waveform-visualizer)
