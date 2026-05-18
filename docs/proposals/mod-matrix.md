# Modulation Matrix

## 概要

任意の modulation source (LFO / envelope / macro / velocity / aftertouch / MIDI CC) を任意の target (cutoff / pitch / volume / pan / その他任意のパラメータ) に depth 付きでルーティングできる matrix UI と内部抽象を導入する。現状の hard-coded な routing (LFO Destination Picker、Filter Env Depth slider 等) を一般化する。

## モチベーション

Serum 2 / Massive / Phase Plant のような近代的なソフトシンセは mod matrix が中核機能で、これがあると 1 つの LFO を複数 destination に同時に送ったり、複数 source を 1 destination に重ねたりといった表現が可能になる。moire は M5g までは hard-coded routing でも十分だったが、機能が増えてきた今、matrix 化することで「組み合わせ爆発による表現力の伸び」が見込める。

ただし matrix 化は moire の内部アーキテクチャを大きく変える必要があり、UI も別の発想 (グリッド表示 / connect-the-dots) になる。慎重に分けて proposed の段階にとどめておく。

## 想定スコープ

含むもの:

- mod source の抽象化: LFO、Filter Env、Amp Env、Macro、velocity、aftertouch、MIDI CC のいずれかを統一インタフェースで扱う
- mod target の抽象化: 既存の atomic パラメータすべてを target candidate にできる identifier 体系
- matrix エントリ: `{source, target, depth}` のリスト (例: 16 行)
- UI: matrix を可視化する grid またはリスト表示。MIDI Learn 風の「Set destination」UI も検討
- 既存の hard-coded routing (LFO Destination、Filter Env Depth) を matrix の特殊ケースとして再表現

含まないもの:

- side-chain modulation (audio rate signal を source にする)
- complex routing (source の出力をさらに別の source の depth に送る、等)。matrix を線形に保つ
- conditional routing (note 範囲、velocity 範囲で source を on/off 等)

## 設計上の論点

- **target identifier の体系**: enum で固定するか文字列で柔軟にするか
  - enum: 型安全、増減時にコード変更必要
  - 文字列: 柔軟だが typo / refactor 耐性なし
  - 推奨: enum class + 各値に対する get/set ラムダの map
- **既存の hard-coded routing をどう扱うか**: 
  - 完全に matrix 化して旧 UI を捨てる → 一貫性は最高、UI 変化は大きい
  - 既存 hard-coded routing を残しつつ matrix で追加 routing を入れる → 段階的、UI 混乱
  - 推奨: 段階的移行。matrix を入れる時点では LFO Destination Picker を matrix の preset entry として残す
- **同じ target に複数 source が当たる場合の合成**: 加算が最も一般的。乗算 / clamp は対象パラメータ依存
- **計算コスト**: 16 行 × 48000 sample = 768k mod 計算/sec。matrix 行を vectorize しやすい設計にする
- **UI**: 行ベースのリスト (source / depth / target 各列) が現実的。Serum 2 は専用 panel に行表示している
- **preset save/load との互換**: matrix ルーティングも preset に含める必要があり、JSON schema を大きく拡張する必要がある

## 関連

- LFO (M5g): 既存の Destination Picker を matrix entry の特殊ケースに移行する
- Filter Env (M5f): Depth slider が matrix entry の特殊ケースになる
- Macro knobs (proposed): macro 自体が matrix の source の 1 種類
- Preset save/load (proposed): matrix routing も preset に含める拡張が必要
- 先行例: Serum 2 mod matrix、Massive mod, Phase Plant mod

## ステータス

proposed (大きな refactor なので他 proposal が成熟してから着手判断)
