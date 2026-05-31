# WUB ベース対応ロードマップ

`WUB_Emerge Bass.SerumPreset` (Xfer Serum2 製のダブステップ・ワブルベース) を題材に、moire でワブルベースを鳴らせるようにするための段階的ロードマップ。最終目標は全フェーズの実装だが、各フェーズは独立して価値が出るよう分割する。

## 元プリセットの解析

Serum プリセットは `XferJson` ヘッダ + zstd 圧縮された CBOR 本体という構造。デコードして判明した音作りの本質は以下。

オシレータは 5 系統 (WT オシ ×3、ノイズ、サブ) を重ねている。Osc0 は −2 オクターブで位相歪み (`kPD_OSC`)、Osc1 は Osc2 からの FM (`kFM_OSC2`)、Osc2 はハードシンク (`kSync`) を掛け、+1 オクターブの 5 度・3 度に積んでいる。サブオシ (RoundRect) とホワイトノイズが土台と質感を足す。

音の核は LFO0 である。波形は単純な正弦ではなく、9 ポイントの手描きカスタムカーブ (Envelope モード、loopback 3 点) で、これがワブルのリズム形状そのものになる。レート 3.37 はテンポ同期レートを表す。

モジュレーションは LFO0 を起点に多数のスロットへ分配される。最も重要なのは VoiceFilter のカットオフ (bipolar, amount 42) で、これがワブルの開閉を作る。加えて VoiceFilter のドライブ (100) と Var、各オシレータの Volume と Warp、FX フィルタのカットオフ (bipolar, 100) を同時に揺らす。

仕上げの FX チェーンは、非対称ディストーション (drive 38) → コンプレッサ → フィルタ → EQ → リバーブ (Vintage, wet 12%) で、さらに別ラックに drive 100 の強いディストーションがある。歪みがベースの倍音と「グロウル」を生んでいる。

要約すると、**手描きカーブの LFO でフィルタのカットオフ・ドライブとオシレータのワープを同時に揺らし、ディストーションで倍音を足す**のがこのプリセットの設計である。

## moire の現状とギャップ

moire は既に 2 WT オシレータ + ユニゾン、Amp/Filter 独立 ADSR、Filter envelope depth (±4 オクターブ)、LFO 1 基 (sine/triangle/square/saw、destination 1 つ)、24 ボイス、scope ビジュアライザを備える。一方でワブルベースを鳴らすには次が足りない。

| # | 不足機能 | 重要度 | フェーズ |
| --- | --- | --- | --- |
| 1 | ディストーション/ウェーブシェイパ段 | 高 | P1 (済) |
| 2 | LFO のテンポ同期レート | 高 | P1 |
| 3 | LFO の polarity トグル (bipolar/unipolar 切替) | 中 | P1 |
| 4 | カスタムカーブ LFO (多点描画) | 最重要 | P2 |
| 5 | mod マトリクス (1 LFO → 複数先) | 高 | P2 |
| 6 | フィルタのドライブ (非線形) | 中 | P2 |
| 7 | 3 つ目のオシ + ノイズ + 専用サブオシ | 低 | P3 |
| 8 | オシレータ warp (PD/sync/FM) | 低 | P3 |
| 9 | FX チェーン拡充 (EQ/Comp/Reverb) | 低 | P3 |

補足: LFO の出力は当初「bipolar が不足」と記したが、実装を確認したところ `LFO::tick()` は全波形で `[-1, 1]` を返し、cutoff / pitch / volume への変調はすでに中心から上下に振る bipolar 動作になっていた。したがって不足しているのは「bipolar そのもの」ではなく、bipolar を片方向に制限する **polarity トグル (unipolar 選択肢)** である。

## フェーズ計画

### Phase 1 — ワブルの骨格

最小工数で「テンポ同期したワブルベース」が鳴る状態を作る。最初の着手は独立性が高くTDDしやすいディストーション段。

1. **ディストーション段** (master、voice 合算後・soft_clip 前)。詳細プラン: [docs/superpowers/plans/2026-05-31-moire-distortion.md](../superpowers/plans/2026-05-31-moire-distortion.md) — 完了
2. **LFO テンポ同期レート** (内部 BPM + 1/4〜1/16・三連の分数指定)。詳細プラン: [docs/superpowers/plans/2026-05-31-moire-lfo-tempo-sync.md](../superpowers/plans/2026-05-31-moire-lfo-tempo-sync.md)
3. **LFO polarity トグル** (bipolar 既定 / unipolar 選択。同上プラン)

### Phase 2 — 表現力

Serum のワブルの本質に近づける。

4. **カスタムカーブ LFO** (N 点の区分線形カーブを SwiftUI で描画編集、DSP は LUT 補間)。既存提案 [mod-matrix.md](mod-matrix.md) と整合させる
5. **簡易 mod マトリクス** (LFO を cutoff/drive/volume/frame など複数先へ amount 付きでルーティング)
6. **フィルタのドライブ** (非線形項を Filter に追加)

### Phase 3 — リッチ化

5 オシ構成や warp、FX チェーンを拡充して原音に迫る。既存提案 [effects-reverb.md](effects-reverb.md) / [effects-delay.md](effects-delay.md) / [per-osc-wavetable.md](per-osc-wavetable.md) を取り込む。

7. 3 つ目のオシ + ノイズ + 専用サブオシ
8. オシレータ warp (PD/sync/FM)
9. FX チェーン拡充 (EQ/Comp/Reverb)

## 進め方

各機能は moire 既存の慣習に従い、`dsp/` 側を C++20 + doctest で TDD し、`MoireDSPKernel.h/.mm` → `AudioEngine.swift` → 各 Panel の順でブリッジ・UI を載せる。フェーズ単位で worktree とブランチを分け、`CHANGE.md` に機能サマリを追記してから main にマージする。
