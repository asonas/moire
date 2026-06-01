# カスタムカーブ手描き編集 + loopback 設計

## 背景

`WUB_Emerge Bass`（Xfer Serum2 のダブステップ・ワブルベース）再現の残差分のうち、最優先（最重要）に挙がっているのがカスタムカーブ LFO の手描き編集と loopback である。原音の音の核は LFO0 で、9 点の手描きカスタムカーブ（Envelope モード、loopback 3 点）が wobble のリズム形状そのものになっている。

moire の現状は以下のとおり。

- DSP の `LFO::setCustomCurve(xs, ys, count)` は任意点列を受け取り `rasterize_lfo_curve` で区分線形 LUT 化できる（実装済み）。
- ブリッジは `setLfoCurvePreset(int)` しか公開しておらず、Swift から任意点列を渡す口がない。
- UI は組み込みプリセット 5 種（Down / Up / Wobble2 / Pulse / Sine~）の Picker のみ。
- loopback は DSP・ブリッジ・UI のどこにも存在しない。
- `LFO` はグローバル単一フェーズで、`Synth::process` の render ループ内（synth.cpp の voice ループ外）で 1 サンプルにつき 1 回 `tick()` され、全 voice が共有する。

## ゴール

LFO1（wobble の核）に対して、点ベースの手描きカーブエディタと loopback を DSP・ブリッジ・UI の全層に通し、原音の「9 点カーブ + loopback 3 点」を再現できるようにする。仕上げに WUB パッチを更新して原音 LFO0 に寄せる。

## スコープ

### 含む

- DSP: `LFO` に loopback（Envelope モード）と retrigger を追加。
- DSP: `Synth` に `setLfoCustomCurvePoints` / `setLfoLoopback` を追加し、`noteOn` で再トリガを signal。
- ブリッジ: `MoireDSPKernel` / `AudioEngine` に任意点列 setter と loopback setter を追加。
- UI: 新規 `CurveEditorView`（点ベース編集 + loop ハンドル + loopback トグル）を `ModulationPanel` の LFO1 Custom 選択時に表示。
- UI: 点操作ロジック（add / delete / move / loop スナップ）を純関数として抽出し単体テスト。
- WUB パッチを 9 点カーブ + loop 区間へ更新。

### 含まない

- LFO2 への適用（エディタ・ブリッジは LFO2 にも流用可能な設計にするが、配線は後続）。
- per-voice 独立 LFO 位相（和音で別位相 wobble）。今回はグローバル再トリガ（モノ的）に倒す。
- Serum 流の独立したトリガモードセレクタ（Trigger / Env / Free）。loopback トグルに Envelope 挙動を統合する。
- フリードロー（手描きを N 点に量子化する）入力。点ベースのみ。
- 点列のプリセット保存・読み込み（別提案 `preset-save-load.md` の範囲）。

## 設計判断

### loopback の意味論（Envelope + loop, per-note 再トリガ）

moire の LFO はグローバル・フリーラン・テンポ同期で、ノート再トリガを持たない。一方 Serum 原音は per-note Envelope モードで loop する。この差を埋めるため、loopback 有効時は Envelope 挙動を採る。

- loopback OFF: 従来どおりフリーラン。カーブ全域 [0, 1] を位相 1.0 で wrap して繰り返す。
- loopback ON: ノートオンで位相を 0 にリセット。intro 区間 0→loopEnd を一度通ってから、loop 区間 [loopStart, loopEnd] を繰り返す。

トリガモードのセレクタは別途設けず、loopback トグルに Envelope 挙動を統合する。loopback の本質が「開始点から再生して区間を繰り返す」ことであり、再トリガと不可分なため。

### 再トリガの単位（グローバル再トリガ）

ノートオンで共有 LFO の位相を 0 にリセットし、intro→loop を全 voice 一斉に流す。現状の「サンプルごとに 1 回 tick・全 voice 共有」をほぼ維持でき、追加は note-on 時の位相リセットと loop 折返しのみ。WUB ベースは実質モノなので、原音の「ノート頭から intro→loop」をモノ前提で再現できれば十分。

per-voice 独立位相（和音で各音が別位相の wobble）は完全に Serum 的だが、グローバル tick モデルを voice 単位の LFO 状態 + per-voice の変調導出へ作り替える大改修になり、ベース用途では過剰なため採らない。

リセットは毎ノートオンで行う（同音 retrigger 経路を含む）。

### テンポ同期との関係（据え置き）

rate は 0→1 全域の走査速度を定義する（現状の `synced_lfo_hz` を変えない）。loop 区間はその速度で繰り返すため、実効周期は「区間長 × 全周期」になる。loop 境界を動かすと wobble の周期が変わる、という Serum と同じ感覚になる。

### エディタの操作モデル（点ベース）

- 制御点をドラッグで移動。両端は x=0 / x=1 に固定し y のみ可動。中間点は x も y も可動。
- 空白タップで点を追加（最大 16 点）。点をダブルタップ/長押しで削除（両端は削除不可）。
- loop 区間は上端の 2 つの旗ハンドルを左右ドラッグし、最寄りの制御点にスナップする。loopStart / loopEnd は点の x 位置として DSP へ渡す。
- preset Picker は「初期形状のロード」として残し、ロード後に編集できる。

原音が「9 点 + loop 3 点」という明示的な点の構造で、点ベースなら正確に再現でき、DSP も実装済みの `setCustomCurve(xs, ys, count)` にそのまま乗る。

## アーキテクチャ

### DSP — `LFO`（dsp/include/moire/lfo.hpp, dsp/src/lfo.cpp）

追加する状態（いずれも RT 読み取り・main thread 書き込みのため atomic）:

- `loop_enabled_` : `std::atomic<bool>`
- `loop_start_` / `loop_end_` : `std::atomic<double>`（[0, 1]）
- `retrigger_pending_` : `std::atomic<bool>`（noteOn で立て、tick 側で消費）

追加するメソッド:

- `void setLoopback(bool enabled, double start, double end) noexcept;`
  - `start`/`end` を [0,1] にクランプし、`start < end` を満たさない場合は loop 無効相当として扱えるよう保持する（実害のない値に正規化）。
- `void retrigger() noexcept;`
  - `retrigger_pending_.store(true)` のみ（RT 安全。実際の位相リセットは tick 側）。

`tick()` の変更:

- 先頭で `retrigger_pending_` を exchange し、true なら `phase_ = 0.0`。
- 位相を進めた後の wrap を分岐:
  - loop 無効: 従来どおり `if (phase_ >= 1.0) phase_ -= 1.0;`
  - loop 有効: `if (phase_ >= loop_end) phase_ -= (loop_end - loop_start);`（`loop_end - loop_start <= 0` のガードを置き、その場合は 1.0 wrap にフォールバック）
- これにより、phase=0 起点なら intro 0→loopEnd を一度通り、以降は [loopStart, loopEnd] を繰り返す。

Custom 以外の波形・loop 無効時は既存の挙動と完全一致すること（回帰をテストで担保）。

### DSP — `Synth`（dsp/src/synth.cpp）

- `void setLfoCustomCurvePoints(const float* xs, const float* ys, std::size_t count) noexcept;`
  - `lfo_.setWaveform(Custom)` にしたうえで `lfo_.setCustomCurve(...)` を呼ぶ。
- `void setLfoLoopback(bool enabled, double start, double end) noexcept;`
  - `lfo_.setLoopback(...)`。状態は Synth 側にも保持（noteOn で再トリガすべきか判定するため）。
- `noteOn`（synth.cpp:438）: loopback 有効時のみ `lfo_.retrigger()` を呼ぶ。retrigger 早期 return 経路（同音）でも呼ぶよう、関数先頭で判定する。

### ブリッジ（ios/Moire/Bridging/MoireDSPKernel.h, .mm）

- `- (void)setLfoCustomCurvePoints:(const float *)xs ys:(const float *)ys count:(int)count;`
- `- (void)setLfoLoopback:(BOOL)enabled start:(float)start end:(float)end;`

### AudioEngine（ios/Moire/AudioEngine.swift）

- `func setLfoCustomCurvePoints(_ xs: [Float], _ ys: [Float])`
- `func setLfoLoopback(enabled: Bool, start: Float, end: Float)`
- 点列と loop 状態を保持するプロパティ（将来の preset save / WUB パッチ供給用）。

### UI（ios/Moire/CurveEditorView.swift 新規, ModulationPanel.swift）

- `CurveEditorView`: `GeometryReader` + `Canvas`/`Path` 描画。状態は正規化座標の点配列 `[CurvePoint]`（x, y ∈ [0,1]）と loop 区間 `(startIndex, endIndex)`、loopback 有効フラグ。
- ジェスチャ: ドラッグ（点移動）、タップ（追加）、ダブルタップ（削除）、旗ハンドルのドラッグ（loop 区間、点スナップ）。
- 変更時に `engine.setLfoCustomCurvePoints` / `engine.setLfoLoopback` を呼ぶ。
- LFO1 の waveform == Custom（tag 4）のとき `ModulationPanel` 内に表示。
- 点操作ロジックは `CurveEditorModel`（純構造体 + メソッド）として `CurveEditorView` から分離し、単体テストする。

## 点操作ロジック（純関数として抽出）

`CurveEditorModel` に以下を実装し、SwiftUI ビューに依存しない形でテストする。

- `addPoint(at x: Float, y: Float) -> Bool`：最大点数未満なら x 昇順を保って挿入し true。
- `deletePoint(index: Int) -> Bool`：両端以外なら削除し true。
- `movePoint(index: Int, to x: Float, y: Float)`：両端は x 固定、中間点は隣接点の x を越えないようクランプ。
- `nearestPointIndex(toX x: Float) -> Int`：loop ハンドルのスナップ先。
- `setLoopStart(toNearestX x: Float)` / `setLoopEnd(toNearestX x: Float)`：点へスナップし、start < end を保証。

## データフロー

```
CurveEditorView (drag/tap)
  -> CurveEditorModel (純関数で点列/loop を更新)
  -> AudioEngine.setLfoCustomCurvePoints / setLfoLoopback
  -> MoireDSPKernel (ブリッジ)
  -> Synth.setLfoCustomCurvePoints / setLfoLoopback
  -> LFO (LUT 更新 / loop 状態更新)

noteOn -> Synth (loopback 有効なら lfo_.retrigger())
render loop -> lfo_.tick() (retrigger 消費 / loop 折返し) -> 変調値
```

## エラー処理・境界条件

- `count < 2`: 既存 `rasterize_lfo_curve` の仕様（0 埋め / 単一値埋め）に従う。エディタは最低 2 点（両端）を保証する。
- `loop_start >= loop_end`: loop 無効相当にフォールバック（1.0 wrap）。
- 点の x が非昇順で渡された場合: エディタ側で昇順を保証する。DSP の rasterize はクランプで安全側。
- retrigger の RT 安全性: noteOn が制御スレッドから呼ばれても、位相書き換えは tick 側（オーディオスレッド）でのみ行うため競合しない。atomic フラグの exchange で 1 回だけ消費する。

## テスト計画（TDD のための test list）

DSP（dsp/tests/test_lfo.cpp）:

- loopback 無効時、tick の出力が従来（1.0 wrap）と一致する。
- loopback 有効 + retrigger 後、位相が 0 から始まり intro 0→loopEnd を一度通ってから loop 区間を繰り返す。
- loop 区間内で位相が [loopStart, loopEnd] に留まる（折返しが連続している）。
- `retrigger()` 後、最初の tick で位相が 0 にリセットされている。
- `loop_start == loop_end`（および start > end）でクラッシュせず 1.0 wrap にフォールバックする。
- テンポ同期レート（setRateHz）の効きが loopback の有無で変わらない（全域走査速度は不変）。

DSP 統合（dsp/tests/test_synth.cpp）:

- loopback 有効時に `noteOn` が LFO を再トリガする（noteOn 後の最初の tick で位相 0）。
- loopback 無効時は `noteOn` で位相が変わらない。
- WUB パッチ（9 点 + loop）を 2 秒レンダリングして全サンプル有限・非無音、フィルタ wobble が効く。

UI ロジック（ios/MoireTests/CurveEditorModelTests.swift）:

- addPoint が最大点数で頭打ちになり、昇順を保つ。
- deletePoint が両端を削除しない。
- movePoint が両端の x を固定し、中間点を隣接点間にクランプする。
- loop ハンドルが最寄り点にスナップし、start < end を保証する。

ブリッジ/AudioEngine（ios/MoireTests/MoireDSPKernelTests.swift）:

- setLfoCustomCurvePoints / setLfoLoopback がクラッシュせず呼べる（状態ラウンドトリップ）。

## 留意点・割り切り

1. retrigger は atomic pending フラグで RT 安全に行う。
2. loopback と Envelope モードを 1 トグルに統合するため、Serum のような自由なトリガモード組合せはできない。WUB 用途には十分。
3. LFO2 への適用は後続。エディタ・点操作ロジックは LFO2 でも流用できる構造にしておく。
4. 点操作ロジックは純関数として抽出し、SwiftUI ビュー自体はテストしない（テストアンチパターン回避）。
5. グローバル再トリガのため、和音時は全 voice が同位相 wobble になる（ベース用途では許容）。
