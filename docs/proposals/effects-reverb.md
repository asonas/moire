# Effects: Reverb

## 概要

最終出力に空間的な響きを加える reverb エフェクト。size / damping / mix の 3 パラメータ。実装は Schroeder reverb か Feedback Delay Network (FDN) の単純構成から始める。

## モチベーション

Reverb はパッド系・アンビエント系のサウンドメイクで必須のエフェクトで、moire の wavetable シンセとしての完成度を一段上げる。Delay / Chorus と比べると実装が一段重いが、効果は大きい。

## 想定スコープ

含むもの:

- `moire::ReverbEffect` クラス
- アルゴリズム: Schroeder (4 comb + 2 all-pass を並列・直列) もしくは小さな FDN
- 3 パラメータ: `size [0, 1]` (room の大きさ、内部 delay の長さスケール)、`damping [0, 1]` (高音域減衰)、`mix [0, 1]`
- L / R 独立処理 (stereo width を保つ)

含まないもの:

- Plate / Hall / Spring 等の種類選択。最初は 1 アルゴリズムだけ
- Pre-delay
- Convolution reverb (IR ベース)。スコープ外

## 設計上の論点

- **アルゴリズム選択**: 
  - Schroeder: 古典的、軽量、メタリックな響きが特徴で味として受け入れられる。実装は教科書通り
  - FDN: 自然な響き、サイズ / 密度のチューニング自由度が高い、ただし安定性確保がややデリケート
  - JCRev (Stanford CCRMA の Java reverb classic) や Freeverb (open source) のような既存のリファレンス実装をベースにする手も
  - 推奨: **Freeverb 移植** が実装量・安定性・音質のバランスで最有利。MIT ライセンス相当のリファレンス実装が公開されている
- **メモリ**: 内部 delay の合計が数百 ms 分必要 (~50 KB × 2 ch)。動的確保せず static
- **CPU**: per-sample で comb 4 + allpass 2 = 6 delay tap × 2 ch ≒ 12 mul-add。Apple Silicon で余裕
- **freeze / infinite reverb**: feedback を 1.0 まで上げる「freeze」モードは欲しいが、まずは安全側の cap [0, 0.85] 程度から
- **mix curve**: linear / equal-power。Reverb は equal-power の方が自然 (dry を絞ったときに音が痩せない)

## 関連

- Effects: Delay (proposed): delay buffer 抽象の流用
- Effects: Chorus (proposed): 同じ effect chain 上に並ぶ
- 先行例: Freeverb、JCRev、Vital Reverb

## ステータス

proposed
