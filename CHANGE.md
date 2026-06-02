# CHANGE

main に取り込まれた機能のサマリ。新しいものほど上に並ぶ。

## 操作画面のレスポンシブ・レイアウト刷新

- 2026-06-02 on `feature/ui-layout-rework`

変更点:

- **レスポンシブ・マソンリー化**: 固定高2行 + 幅 900px 固定しきい値の Wide/compact 切替を廃止し、幅に応じて 1/2/3 列へ reflow する縦スクロール可能なマソンリー (`SynthPanel.panelMasonry`) に統一。列数は <760→1 / <1180→2 / それ以上→3。各パネルは中身に応じた高さになり、はみ出しはスクロールで吸収する
- これにより、osc3 行 + Noise/Sub/FM 帯の追加と mod マトリクス8スロット化で発生していた **右端パネル (Filter / Mod Matrix / Drive) の画面外クリップ**、**OscillatorPanel の高さあふれ**、**ポートレートでも高密度 Wide レイアウトが当たる問題** を構造的に解消
- **MOD パネル内部を縦積みに**: LFO / LFO2 / Unison を横3分割から縦積みへ変更し、幅不足で Picker ラベル ("Sine" 等) が1文字ずつ縦に潰れていた問題を解消
- **ノブサイズ縮小**: 大きすぎた `size: 58` を 13 箇所まとめて `46` へ、Filter の Cutoff ヒーローノブを `86`→`64` に縮小して操作子のバランスを改善 (Envelope の ADSR `42` 等はそのまま)
- iPad Pro 11-inch (M5) のポートレート/ランドスケープ両向きでスクショ確認済み (クリップ・縦テキスト潰れなし)

- 2026-06-01 on `feature/osc3-noise-sub`

変更点:

- **第三オシレータ (Osc 3)**: 各 `VoiceSlot` に `WavetableVoice voice3` を追加。osc1 並みのフル機能 (level / detune / warp / sync / frame position)、共有 `WavetableStore` を使用、既定 off のトグル付き。FM 経路 (osc2→osc1) は現状維持で osc3 は無関係。render の per-voice `mixed` に `osc3_enabled` ゲートで加算
- **ホワイトノイズ源**: header-only `NoiseSource` (voice ごと決定的 xorshift32、`[-1,1)`)。コンストラクタで voice ごとに無相関シードを与え、`mixed` に level>0 ゲートでフィルタ前加算。env・cluster_gain・ZDF フィルタ・ドライブを通る
- **専用サブオシレータ**: header-only `SubOscillator` (位相アキュムレータ、Sine/Square 選択)。各 voice の base note の 1 オクターブ下を追従 (ピッチ変調は追わず土台として安定)。`mixed` に level 付きでフィルタ前加算 (位相連続性のため毎サンプル tick し level で gate)
- **mod 宛先拡張**: `LfoDestination` に `Osc3Warp(10)` / `Osc3Sync(11)` を追加。`apply_mod_destination` に osc3 warp/sync 用アキュムレータ2つを足し、4つの呼び出し経路 (単一 LFO dest / mod スロット / velocity / envelope) と `DerivedMods`・`derive` を更新。osc3 の warp/sync を LFO 等で毎サンプル揺らせる
- ブリッジ/AudioEngine: `setOsc3Enabled/Detune/Level/Warp/Sync/FramePosition`、`setNoiseLevel`、`setSubLevel`、`setSubWaveform`
- UI: `OscillatorPanel` に Osc 3 行 (既存 `oscillatorRow` 流用) と Noise / Sub / Sub Wave(Sine/Sqr) / FM のコンパクト帯を追加。9 バインディングを ContentView → SynthPanel (OscillatorPanel 呼び出し2箇所) → OscillatorPanel へ配線。型推論タイムアウト回避のため body の onChange チェーンを2分割 (計算プロパティ抽出、挙動不変、理由をコメント明記)
- WUB Bass パッチ更新: 土台の底上げとして控えめな Sine サブ (level 0.5, -1oct) とホワイトノイズ (level 0.06) を有効化。osc3 は既定 off のまま (osc2 を FM ソースに使う現構成を尊重)。値は実機試聴で調整前提
- DSP テスト: `NoiseSource` 4 / `SubOscillator` 3 / Synth 統合 (osc3/noise/sub/全ジェネレータ finite) 4 / mod 宛先 (Osc3Warp/Osc3Sync) 2。DSP 全 green、iOS 全 55 テスト green (iPad Pro 13-inch M5)
- これでノート「WUB_Emerge Bass 再現に足りない機能」の優先度#2 (オシレータ三基目・ノイズ・専用サブ) が完了。後続: FX チェーン (コンプ/EQ/リバーブ)、プリセット保存
- 設計上の割り切り: サブの Square は非帯域制限 (naive) だが -1oct で WT オシより十分低くエイリアスは実用上問題なし。サブはピッチ変調非追従。`apply_mod_destination` の引数列が増えており、次の宛先追加前に ModAccum 構造体への集約を推奨

## カスタムカーブの手描き編集と loopback (WUB ベース Phase 2-9)

- 2026-06-01 on `feature/custom-curve-editor`

変更点:

- **LFO の loopback (Envelope モード) + 再トリガ**: `LFO` に `setLoopback(enabled,start,end)` と `retrigger()` を追加。`tick` 先頭で `retrigger_pending_` を exchange して `phase_=0`、loop 有効時は `phase_ >= loop_end` で `loop_end-loop_start` 分を折返して区間 `[start,end]` を繰り返す。note-on 起点なら intro `0→loop_end` を一度通ってから loop。disabled 時は従来の 1.0 wrap と byte-for-byte 一致 (回帰テストで担保)、`start>=end` は full wrap にフォールバック。位相書き換えは audio thread の tick のみ、予約は atomic フラグで RT セーフ
- **グローバル再トリガを採用**: voice 単位の独立位相ではなく共有 LFO の位相リセット。`Synth::noteOn` で loopback 有効時のみ `lfo_.retrigger()` を毎ノートオン (同音 retrigger 経路含む) で呼ぶ。loopback ON を Envelope モードに統合し、独立したトリガモードセレクタは設けない (WUB は実質モノのため十分)
- **Synth の任意点列 setter**: `setLfoCustomCurvePoints(xs,ys,count)` (波形を Custom にし `setCustomCurve`)、`setLfoLoopback(enabled,start,end)`。loop 有効フラグを `lfo_loopback_enabled_` に保持
- ブリッジ/AudioEngine: `setLfoCurvePoints(_:ys:count:)` / `setLfoLoopback(_:start:end:)`。点列と loop 状態を AudioEngine に保持 (将来の preset save 供給用)
- **UI**: 純ロジック `CurveEditorModel` (点 add/delete/move、両端 x 固定・中間点は隣接点間にクランプ、loop ハンドルは最寄り点スナップで `start<end` 維持、非有限入力拒否、最小間隔 0.002 で密集防止) を SwiftUI 非依存で切り出し単体テスト。`CurveEditorView` はドラッグ移動 / タップ追加 / ダブルタップ削除 / 旗ハンドルで loop 区間指定。LFO1 が Custom のとき `ModulationPanel` に表示し Loop トグルを併設。drag 中はエンジンへ流さず `.onEnded` でのみ LUT 再ラスタライズ。Custom 以外へ波形を切り替えると loopback を解除
- **WUB Bass パッチ更新**: preset 依存をやめ、9 点の手描きカーブ + loop 区間 (末尾 1 山, start 0.75 / end 1.0) を `setLfoCurvePoints` + `setLfoLoopback` で直接適用。原音 LFO0 の「intro を一度通ってから区間ループ」を再現 (値は実機試聴で詰める前提)
- 割り切り: loopback↔Envelope を 1 トグルに統合 (Serum より単純)。LFO2 への適用は後続。手動で Custom を選んだ直後は preset LUT が鳴り編集ビューと一時的に食い違う (初回編集で解消、既知の軽微ギャップ)
- DSP テスト +7 cases (LFO loopback/retrigger 5・Synth 再トリガ/render 2)、iOS `CurveEditorModelTests` 15 cases。DSP 全 green、iOS 全 55 テスト green (iPad Pro 13-inch M5 / iOS 26.5)
- これでノート「WUB_Emerge Bass 再現に足りない機能」の残差分の最優先 (カスタムカーブ手描き編集と loopback) が完了。後続: オシレータ三基目/ノイズ/サブ、FX チェーン、プリセット保存

## ワープ・FM のエイリアス対策 (WUB ベース Phase 2-8)

- 2026-06-01 on `feature/warp-fm-antialias`

変更点:

- **warp / FM の読み出しレートに応じた mip レベル選択**: ハードシンクは ratio 分だけ mip を上げて帯域制限していたが、位相歪み (warp) と FM (phase_mod) には同等の補正がなく、高音域で深く掛けるとエイリアスが出ていた。両者を勘案して mip 選択をスケールする
  - 純粋関数 `warp_rate(warp)` = phase_distort の膝の最大傾き `1/(1-|warp|·kBendRange)`。warp=0 で 1.0、符号対称。`kBendRange` を `phase_distort` と共有する file-scope 定数へ集約
  - 純粋関数 `mip_phase_rate(inc, ratio, warp, dpm)` = 瞬間読み出しレート magnitude `|inc+dpm|·ratio·warp_rate(warp)`。warp=0 / ratio=1 / dpm=0 で `|inc|` と一致 (従来挙動)
  - `WavetableVoice` に `last_phase_mod_` を追加し、FM の瞬間レート寄与 `dpm = phase_mod − 前サンプル` を算出して `processSample` の mip 選択に反映
- **FM 読み出し位相の wrap エッジケース修正** (付随発見の pre-existing バグ): `read_phase` が fp 丸めで 1.0 になると `idx_f == kFrameSize` となり、`i0` を剰余 wrap した後に `frac` を引くと `frac` が巨大化し出力が約 2π に破綻していた。`frac` を wrap 前の整数部から算出するよう修正
- 近似であることの割り切り: mip でソース帯域を制限する方式のため、warp/FM の非線形が生む高次倍音 (ソースより上) は完全には消えない。through-zero FM・変調指数の可変化は別途
- DSP テスト +9 (`warp_rate` 4 / `mip_phase_rate` 3 / FM finite 1 / read-phase wrap 回帰 1)。DSP 全 180 cases green、iOS 全 40 テスト green (iPad Pro 13-inch M5 / iOS 26.5)
- これでノート「WUB_Emerge Bass 再現に足りない機能」の設計上の留意点のうち、ワープ三要素のエイリアス不揃いを解消 (sync に加え warp・FM も帯域制限)

## モジュレーションの接続ごと polarity・ソース拡張・スロット拡張 (WUB ベース Phase 2-7)

- 2026-06-01 on `feature/mod-source-polarity`

変更点:

- **接続ごとの polarity**: mod スロットごとに polarity を持たせ、グローバル一括だった制約を解消
  - `Synth::setModSlotPolarity(index, polarity)`。-1=継承 (グローバル追従, 既定) / 0=bipolar / 1=unipolar。ctor で全スロット -1 初期化
  - `renderFrames` は生 LFO 値を一度だけ取得し、スロットごとに `apply_lfo_polarity` を解決。単一 LFO dest のレガシー経路は従来どおりグローバル polarity
- **モジュレーションソースの拡張** (source: 0=None,1=LFO1,2=Velocity,3=AmpEnv,4=FilterEnv,5=LFO2)
  - **Velocity** (per-voice 一定): noteOn で `velocity01` を格納し、ブロック先頭で voice ごとに各宛先へ畳み込み
  - **AmpEnv / FilterEnv** (per-voice per-sample): voice ループ内で毎サンプルの env 値をソースに。`has_pervoice` で slow path を分岐し、LFO のみの fast path は不変
  - **第二 LFO (LFO2)**: rate/waveform/カスタムカーブ/テンポ同期を独自保持するグローバルソース (BPM は LFO1 と共有)。波形変換・カーブプリセット・同期 Hz 算出を `waveform_from_int` / `apply_curve_preset` / `synced_lfo_hz` ヘルパーに抽出し LFO1/LFO2 で共用
  - 変調値の導出を `derive()` ラムダへ集約し、LFO 経路と per-voice 経路で共用
- **mod スロット数 4 → 8**: `kModSlots` を 8 に拡張し、窮屈さを解消。どのソースでも Pan を宛先にできるよう判定を一般化
- ブリッジ/AudioEngine: `setModSlotPolarity`、`setLfo2Rate`/`setLfo2Waveform`/`setLfo2CurvePreset`/`setLfo2SyncEnabled`/`setLfo2SyncDivision`
- UI: `ModMatrixPanel` を 8 行スクロール化し、各行に source ピッカー (LFO/Vel/AEnv/FEnv/LFO2) と polarity ピッカー (Inh/Bi/Uni) を追加 (行は `slotRow` ヘルパーへ分割)。`ModulationPanel` に LFO2 ブロック (波形/同期/レート) を追加し、onChange を各ブロックへ分散して型推論コストを抑制
- WUB Bass パッチ更新: 原音に倣い**カットオフを bipolar** で上下スイープ (depth 0.6)、ドライブ/ワープ/シンク/FM の各スロットは接続ごとに **unipolar** へ分離。オフライン実測で finite / peak 0.76 / rms 0.68 / wobble 1.13 を確認
- DSP テスト +6 (per-slot polarity 3 / velocity 2 / スロット拡張 1 / envelope 2 / LFO2 1 のうち代表)、iOS テスト +4 (`testModSlotPolarityChangesOutput` / `testModSlotVelocitySourceChangesOutputWithVelocity` / `testModSlotLfo2SourceChangesOutput` / `testModSlotEnvelopeSourceChangesOutput`)。DSP 全 green、iOS 全 40 テスト green (iPad Pro 13-inch M5 / iOS 26.5)
- これでノート「WUB_Emerge Bass 再現に足りない機能」のモジュレーション中核 (接続ごと polarity・ソース拡張・スロット拡張) が完了。後続: カスタムカーブ手描き編集、オシレータ三基目/ノイズ/サブ、FX チェーン、プリセット保存

## オシレータ間 FM (WUB ベース Phase 2-6)

- 2026-06-01 on `feature/osc-fm`

変更点:

- WavetableOscillator に**オシレータ間 FM (Serum kFM_OSC2 相当・osc2 → osc1 の位相変調)** を追加。これでオシレータのワープ三要素 (位相歪み・ハードシンク・FM) が揃った
  - `WavetableVoice` に**位相変調入力 phase_mod を取る 6 引数 processSample** を追加。`read = phase_distort(phase_sync(frac(phase + pm), sync), warp)` で位相歪み・ハードシンクと合成。pm=0 で恒等
  - pm は per-sample 入力 (atomic ではない)。別オシレータの出力を毎サンプル渡して FM を作る
  - `Synth::setFmAmount` [0,1] + fm_amount_ atomic。mod マトリクス宛先に **FmAmount (dest=9)** を追加 (`apply_mod_destination` case 9)
  - render は osc2 を先に計算して FM モジュレータにし、`pm = osc2_sample * fm` を osc1 の 6 引数 processSample へ注入。osc2 が無効でも fm>0 なら FM ソースとして計算する
- ブリッジ: `MoireDSPKernel.setFmAmount(_:)`、`AudioEngine` 経由で露出
- UI: `OscillatorPanel` にパネルレベルの FM ノブ (FM 2→1)、`ModMatrixPanel` の宛先に "FM" を追加
- WUB Bass パッチに適用: osc2 を +12 (オクターブ上) の FM モジュレータにし (それ自体は鳴らさず)、fm 0.15 + 同じ LFO を mod スロット 3 経由で FmAmount にも送り (amount 0.2)、金属的な倍音がワブルに同期して動く
- DSP テスト +7 (WavetableVoice phase_mod 3 / synth 4)、iOS テスト +2 (`testFmAmountChangesOutput` / `testModMatrixFmAmountDestinationChangesOutput`)。DSP 全 green、iOS 全 36 テスト green (iPad Pro 13-inch M5 / iOS 26.5)
- これでノート「WUB_Emerge Bass 再現に足りない機能」の最優先項目「オシレータのワープ」が完了。後続: mod ソース拡張 (複数 LFO / エンベロープ / velocity)、カスタムカーブ手描き編集など

## オシレータのハードシンク (WUB ベース Phase 2-5)

- 2026-06-01 on `feature/osc-sync`

変更点:

- WavetableOscillator に**ハードシンク (Serum kSync 相当・シングルオシレータ)** を追加。位相歪みに続くワープ第二弾で、シンク特有のリッチな倍音を足す (FM `kFM_OSC2` は後続)
  - 純粋関数 `sync_ratio(amount)`（unipolar [0,1] → 読み出しレート倍率、0 で 1）と `phase_sync(phase, amount) = frac(phase * ratio)`。基本周期ごとに波形を複数回読み直し倍音を足す (基本周波数は不変)
  - `WavetableVoice::setSyncAmount` [0,1]、読み出し位相を `phase_distort(phase_sync(phase, sync), warp)` で位相歪みと合成。エイリアス低減のため mip レベルを sync_ratio 倍にスケール
  - warp と sync を明示的に渡す 5 引数 processSample を追加 (LFO / mod matrix 変調用)
  - `Synth::setOsc1Sync`/`setOsc2Sync` + base atomic。mod マトリクス宛先に **OscSync (dest=8)** を追加 (`apply_mod_destination` case 8)。OscSync mod は osc1 に適用
- ブリッジ: `MoireDSPKernel.setOsc1Sync(_:)`/`setOsc2Sync(_:)`、`AudioEngine` 経由で露出
- UI: `OscillatorPanel` の各 osc 行に Sync ノブ、`ModMatrixPanel` の宛先に "Sync" を追加
- WUB Bass パッチに適用: osc1 base sync 0.2 + 同じ LFO を mod スロット 2 経由で OscSync にも送り (amount 0.3)、シンク倍音がワブルに乗る
- DSP テスト +12 (sync_ratio/phase_sync 3 / WavetableVoice 7 / synth 2)、iOS テスト +2 (`testOsc1SyncChangesOutput` / `testModMatrixOscSyncDestinationChangesOutput`)。DSP 全 green、iOS 全 34 テスト green (iPad Pro 13-inch M5 / iOS 26.5)
- 後続: FM (kFM_OSC2)、mod ソース拡張 (複数 LFO / エンベロープ / velocity)

## オシレータの位相歪み (WUB ベース Phase 2-4)

- 2026-06-01 on `feature/osc-warp`

変更点:

- WavetableOscillator に**位相歪み (Phase Distortion / Serum kPD_OSC 相当)** を追加。Serum プリセットの「うねりながら倍音が変化する」感触に直結する最大の差分の第一歩 (ハードシンク `kSync`・FM `kFM_OSC2` は後続)
  - 純粋関数 `phase_distort(phase, amount)`: CZ スタイルの膝点 bend。amount=0 で恒等、単調増加で [0,1] を保つ。波形の読み出しポインタを歪ませて倍音を足す (基本周期＝周波数は不変)
  - `WavetableVoice::setPhaseWarp` [-1,1]、processSample の index 計算前に適用。warp を明示的に渡す 4 引数 processSample オーバーロードを追加 (LFO / mod matrix 変調用)
  - `Synth::setOsc1Warp`/`setOsc2Warp` + base atomic。mod マトリクス宛先に **OscWarp (dest=7)** を追加 (`apply_mod_destination` case 7)。OscWarp mod は osc1 (PD リード) に適用
- ブリッジ: `MoireDSPKernel.setOsc1Warp(_:)`/`setOsc2Warp(_:)`、`AudioEngine` 経由で露出
- UI: `OscillatorPanel` の各 osc 行に Warp ノブ、`ModMatrixPanel` の宛先に "Warp" を追加
- WUB Bass パッチに適用: osc1 base warp 0.3 + 同じ LFO を mod スロット 1 経由で OscWarp にも送り (amount 0.4)、カットオフ開閉に同期して倍音が動く
- DSP テスト +10 (phase_distort 2 / WavetableVoice 6 / synth 2)、iOS テスト +2 (`testOsc1WarpChangesOutput` / `testModMatrixOscWarpDestinationChangesOutput`)。DSP 全 green、iOS 全 32 テスト green (iPad Pro 13-inch M5 / iOS 26.5)
- 後続: ハードシンク・FM、mod ソース拡張 (複数 LFO / エンベロープ / velocity)

## フィルタドライブ (WUB ベース Phase 2-3)

- 2026-06-01 on `feature/filter-drive`

変更点:

- VoiceFilter (ZDF SVF) に**入力段ドライブ (非線形飽和)** を追加。master 段の Distortion とは独立に、フィルタ自体へサチュレーションを掛けて Serum の「ワブルの開閉に歪みの濃淡が乗る」質感を再現する
  - `Filter::setDrive(drive)` [0,1]。`drive=0` は完全バイパス (恒等)。pre-gain `G = 1 + drive*4` を掛けた `tanh(G*x)/G` で、小振幅は透過・大振幅で圧縮+倍音を付加 (tanh は奇関数なので奇数次倍音)
  - LFO / mod マトリクスから毎サンプル変調するため `process(input, cutoff_hz, drive)` の 3 引数版を追加 (2 引数版は atomic drive を使い委譲)
  - `Synth::setFilterDrive`、`base_filter_drive_` を追加。`renderFrames` は `modulated_drive = clamp(base + drive_mod, 0, 1)` を 3 引数 process へ渡す
- mod マトリクスの宛先に **FilterDrive (dest=6)** を追加 (`LfoDestination::FilterDrive`、`apply_mod_destination` case 6)。1 つの LFO を cutoff と filter drive へ同時ルーティングできる
- ブリッジ: `MoireDSPKernel.setFilterDrive(_:)`、`AudioEngine` 経由で露出
- UI: `FilterPanel` に Drive ノブ、`ModMatrixPanel` の宛先に "Drive" を追加
- WUB Bass パッチに適用: フィルタ base drive 0.4 + 同じ LFO を mod スロット経由で FilterDrive にも送り (amount 0.4)、カットオフ開閉に同期してグロウルが増減する
- DSP テスト +9 (filter drive 7 / synth 統合 2)、iOS テスト +2 (`testFilterDriveChangesOutput` / `testModMatrixFilterDriveDestinationChangesOutput`)。DSP 全 green、iOS 全 30 テスト green (iPad Pro 13-inch M5 / iOS 26.5)
- 後続: オシレータのワープ (位相歪み・シンク・FM)、mod ソース拡張 (複数 LFO / エンベロープ / velocity)

## Mod マトリクス (WUB ベース Phase 2-2)

- 2026-06-01 on `feature/mod-matrix`
- 計画: [docs/superpowers/plans/2026-06-01-moire-mod-matrix.md](docs/superpowers/plans/2026-06-01-moire-mod-matrix.md)

変更点:

- 1 つの LFO を複数の宛先 (Pitch/Cutoff/Volume/Frame/Pan) へ amount 付きで**同時ルーティング**できる mod マトリクス (4 スロット) を追加。Serum プリセットの「LFO0 → cutoff + volume + …」同時変調を再現する核心機能
  - `Synth::setModSlot(index, source, destination, amount)`。source は当面 `Lfo` のみ (FilterEnv・複数 LFO は後続)
  - `renderFrames` の変調適用を**宛先別アキュムレータ**にリファクタ (`apply_mod_destination`)。既存の単一 LFO dest と filter env→cutoff と並存 (加算)
  - **全スロット None で既存挙動・既存テスト完全不変** (構造変更を挙動同値で検証済み)
- ブリッジ: `MoireDSPKernel.setModSlot(_:source:destination:amount:)`、`AudioEngine` 経由で露出
- UI: 新規 `ModMatrixPanel` (4 行: dest Picker + amount ノブ、source は LFO 固定表示) を lower row / compact layout に配置
- DSP テスト +3 (スロット=単一dest 等価 / 2 スロット同時 / 全 None 不変)、iOS テスト +1 (`testModMatrixSecondSlotChangesOutput`)。DSP 全 green、iOS 全 28 テスト green (iPad Pro 13-inch M5 / iOS 26.5)
- 後続: source に FilterEnv / 複数 LFO / velocity / macro、既存単一 dest のマトリクス統合

## WUB Bass ワンタップパッチ (Serum WUB_Emerge Bass 相当)

- 2026-05-31 on `feature/wub-preset`

変更点:

- 上部バーに **WUB** ボタンを追加。タップすると Serum の `WUB_Emerge Bass` を範とした moire 版ワブルベースのパッチを一括適用する (`ContentView.applyWubPreset`)
  - 太い `thick_bass` wavetable + osc1 を −1 オクターブ
  - テンポ同期 (140 BPM, 1/8) のカスタムカーブ LFO (Wobble2) を unipolar で cutoff に効かせ、フィルタを開閉させる
  - LPF cutoff 500Hz / resonance 5、Asym ディストーション (drive 0.55) でグロウル
  - 立ち上がりの速いサステイン系エンベロープ
- これにより Phase 1〜2 で実装した機能 (テンポ同期 LFO / カスタムカーブ / polarity / ディストーション) が 1 つのワブルベース音色として moire 上で鳴らせる
- DSP テスト +1 (`WUB cutoff-wobble LFO actively shapes the patch output`: LFO→cutoff 有効/無効で出力が大きく変化する統合テスト)。iOS ビルド・全テスト green、シミュレータ起動を確認 (iPad Pro 13-inch M5 / iOS 26.5)
- 補足: ドラッグ式カーブ編集エディタと汎用プリセット保存/読込は後続

## カスタムカーブ LFO (WUB ベース Phase 2-1)

- 2026-05-31 on `feature/lfo-custom-curve`
- 計画: [docs/superpowers/plans/2026-05-31-moire-lfo-custom-curve.md](docs/superpowers/plans/2026-05-31-moire-lfo-custom-curve.md)

変更点:

- LFO に任意の点列で定義する**カスタムカーブ波形** (`Waveform::Custom`) を追加。ダブステップ・ワブルの手描きカーブ形状を再現できる
  - 新規純粋関数 `rasterize_lfo_curve` (点列→区分線形 LUT)
  - LFO は LUT を `ScopeCapture` 同様の**ダブルバッファ + atomic index** で RT セーフに公開。`setCustomCurve(xs,ys,count)` で差し替え
  - カーブ y は `[0,1]`、tick は `2y-1` で `[-1,1]` を返し既存 depth / polarity と合成
- `Synth::setLfoCurvePreset(int)` で組み込みカーブ表 (Down Ramp / Up Ramp / Wobble2 / Pulse / Sine-ish) を選び波形を Custom にする。`setLfoWaveform` に 4→Custom を追加
- 第一版 UI: 波形 Picker に "Custom" を追加し、選択時にカーブプリセット Picker を表示。ドラッグ編集エディタは後続
- 既定 (Custom 未選択) では現行挙動・既存テスト不変
- ブリッジ: `MoireDSPKernel` に `setLfoCurvePreset`、`AudioEngine` 経由で露出
- DSP テスト +9 (rasterize 5、LFO Custom 2、Synth 統合 1、回帰)、iOS テスト +1 (`testLfoCurvePresetChangesOutput`)。DSP 全 green、iOS 全 27 テスト green (iPad Pro 13-inch M5 / iOS 26.5)

## LFO テンポ同期 + polarity トグル (WUB ベース Phase 1-2/1-3)

- 2026-05-31 on `feature/lfo-tempo-sync`
- 計画: [docs/superpowers/plans/2026-05-31-moire-lfo-tempo-sync.md](docs/superpowers/plans/2026-05-31-moire-lfo-tempo-sync.md)

変更点:

- LFO に内部 BPM ベースの**テンポ同期レート**を追加。`Synth` が bpm / sync 有効 / division を保持し、実効 Hz を算出して `lfo_.setRateHz` に反映する (`updateLfoRate`)。free-run 時のレートは別途記憶し sync off で復元
  - division: 1/1, 1/2, 1/4, 1/8, 1/16, 1/32 と triplet (1/4T, 1/8T, 1/16T)、dotted (1/8D, 1/4D)。実効 Hz = `bpm / (60 * beats_per_cycle)`
- LFO の **polarity トグル** (bipolar 既定 / unipolar) を追加。純粋関数 `apply_lfo_polarity` を `renderFrames` の LFO 値に適用。unipolar は値を `[0,1]` へ写像し変調を片方向に制限
  - 補足: LFO 出力は元々全波形で `[-1,1]` (bipolar) だったため、追加したのは polarity の選択肢であり bipolar 化ではない
- 既定 (sync off / bipolar) では現行挙動・既存テストとも完全一致
- ブリッジ: `MoireDSPKernel` に `setTempoBpm` / `setLfoSyncEnabled` / `setLfoSyncDivision` / `setLfoPolarity` を追加、`AudioEngine` 経由で UI に露出
- UI: `ModulationPanel` の LFO ブロックに Sync トグル + division Picker + polarity (Bi/Uni) を追加。sync on 時は Rate ノブを BPM ノブに切替
- DSP テスト +10 (テンポ同期 6、polarity helper 2、polarity 統合 1、observation 経由)、iOS テスト +1 (`testLfoPolarityChangesOutput`)。DSP 全 green、iOS 全 26 テスト green (iPad Pro 13-inch M5 / iOS 26.5)

## Distortion 段 (master、WUB ベース Phase 1-1)

- 2026-05-31 on `feature/distortion`
- 計画: [docs/superpowers/plans/2026-05-31-moire-distortion.md](docs/superpowers/plans/2026-05-31-moire-distortion.md) / [docs/proposals/wub-bass-roadmap.md](docs/proposals/wub-bass-roadmap.md)

変更点:

- Serum プリセット `WUB_Emerge Bass` の解析を起点に、ワブルベース対応のロードマップ (Phase 1-3) を策定。その第一歩として master 出力段にディストーションを追加
- 新規 `moire::Distortion` (状態を持たない per-sample 波形整形器)。mode は None(bypass) / Soft(tanh) / Asym(非対称・偶数次倍音) / Hard(ハードクリップ)、drive [0,1] は pre-gain (最大 24x)、mix [0,1] は dry/wet
- `Synth::renderFrames` で voice 合算後・最終 `soft_clip` 前に適用。**デフォルト mode=None は完全バイパス**で既存挙動・既存テストは不変
- ブリッジ: `MoireDSPKernel` に `setDistortionMode/Drive/Mix` を追加、`AudioEngine` 経由で UI に露出
- UI: 新規 `DistortionPanel` (mode セグメント + Drive/Mix ノブ) を SynthPanel の lower row / compact layout に配置
- DSP テスト +8 (Distortion 単体 6、Synth 統合 2: bypass 回帰 + 有効化で出力変化)、iOS テスト +1 (`testDistortionChangesOutput`)。DSP 全 green、iOS 全 25 テスト green (iPad Pro 13-inch M5 / iOS 26.5)

## ベース系 wavetable プリセット 3 種 (AKWF / CC0)

- 2026-05-24 on `feature/bass-wavetables`

変更点:

- AKWF (Adventure Kid Waveforms, CC0) の `AKWF_ebass` / `AKWF_dbass` 単一サイクル波形を素材に、moire 用の 8 フレーム morphing wavetable を 3 種生成
  - `thick_bass`: ebass フォルダから spectral centroid の暗→明で 8 枚抽出。両端 10% は除外して耳に痛い超高域と単一サインを避ける
  - `sub_bass`: ebass フォルダのうち centroid が低い 20% から 8 枚。基音優位でサブ寄り
  - `growl_bass`: dbass (歪んだベース) フォルダから centroid 順で 8 枚。荒い倍音のグロウル
- `scripts/fetch_akwf_bass.py`: AKWF-FREE リポジトリから ebass / dbass の WAV を `.cache/akwf/` に冪等に取得 (gitignored)
- `scripts/generate_wavetables.py` に `load_akwf` / `spectral_centroid` / 3 プリセット生成関数を追加。AKWF の 16-bit 600 sample wav を 2048 sample に wrap-aware linear resample、DC 除去とピーク正規化を行う
- `wavetables/thick_bass.wav` / `sub_bass.wav` / `growl_bass.wav` を生成、`ios/Moire/ContentView.swift` の `wavetablePresets` に登録 (project.yml の resources フォルダ取り込みで自動同梱)
- DSP テスト 100% 通過 (既存 wavetable IO のテストでカバー)、iOS 側はビルド検証要 (本マシンに iOS 26.5 SDK 未導入のため)

## M6: Waveform Visualizer (Output L/R + per-osc scope)

- 2026-05-19 on `feature/waveform-visualizer`
- 提案: [docs/proposals/waveform-visualizer.md](docs/proposals/waveform-visualizer.md)

変更点:

- 新規 `moire::ScopeCapture` (512 サンプル × 4 トレース、ダブルバッファ publish、RT push + main copy)
- `Synth::renderFrames` で Osc1 / Osc2 (voice 合算、envelope 前) と OutL / OutR (soft_clip 後) をタップ
- `MoireDSPKernel` に `MoireScopeTrace` enum と `copyScopeSamples(trace:into:count:)` を追加
- SwiftUI: `ScopeView` / `WaveformVisualizerView` / `ScopePollingContainer` (30 fps TimelineView)
- `ContentView` 上部に scope パネルを配置。Osc2 は `osc2Enabled` 時のみ表示
- DSP テスト +3 (scope capture + synth integration)、iOS テスト +1 (`testScopeOsc1TraceNonZeroAfterNoteOn`)
- `MoireDSPKernelTests` を stereo API (`renderFrames(_:intoLeft:right:)`) に合わせて更新

## MIDI ホットプラグ + ソース名表示 (USB-C MIDI 接続体験の改善)

- 2026-05-18 merged from `feature/midi-hotplug`

変更点:

- `MIDIInputManager` を `@Observable` 化し、`sourceNames: [String]` を SwiftUI が追跡できる形で公開。`sourceCount` は `sourceNames.count` の computed property に変更
- `MIDIClientCreateWithBlock` の notify block を実装し、`msgObjectAdded` / `msgObjectRemoved` を捕捉。Source 種別のみフィルタして MainActor に dispatch し、動的に `MIDIPortConnectSource` / `MIDIPortDisconnectSource` を呼ぶ。これによりアプリ起動後に OXI One 等の USB MIDI デバイスを抜き差ししても再起動なしで自動再接続される
- `connectedSources` を `[MIDIEndpointRef]` から `[MIDIEndpointRef: String]` に変更。エンドポイント毎に表示名 (`kMIDIPropertyDisplayName` 優先、フォールバックで `kMIDIPropertyName`) を保持し、UI から接続中デバイス名が一覧可能に
- `connectSource(_:)` / `disconnectSource(_:)` を private helper として抽出。初回列挙とホットプラグの両経路から共通利用
- ContentView の "MIDI sources: N" 表示を、デバイス名をカンマ区切りで列挙する形に変更。0 件のときは "(no devices)" 表示で接続状態が一目で分かる
- 単体テスト追加はなし (CoreMIDI はモック困難なため、実機接続での挙動確認に倣う方針)
- iOS ビルド成功、warning なし
- 既知の事項: 既存の `MoireDSPKernelTests` 5 件は M5h で stereo API に切り替えた際の更新漏れで失敗するが、本ブランチでは触らず据え置き

## M5i: 複数オシレーター (2 osc + per-osc detune / frame / level、osc2 enable)

- 2026-05-18 merged from `feature/m5i-multi-osc`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5i-multi-osc.md](docs/superpowers/plans/2026-05-18-moire-m5i-multi-osc.md)

変更点:

- `VoiceSlot` に `WavetableVoice voice2` を追加し、各 voice が Osc 1 / Osc 2 の 2 つを保持する構造に変更。両 osc は同じ `WavetableStore` を共有
- `VoiceSlot` に `base_freq_hz` フィールドを追加し、cluster detune 適用後の base 周波数を保持
- `Synth` に per-osc atomic を 5 つ追加 (`osc1_detune_semitones_`, `osc2_detune_semitones_`, `osc1_level_`, `osc2_level_`, `osc2_enabled_`) + setter / getter
- `noteOn` で voice1 / voice2 の両方に同じ base 周波数を `setFrequency`。osc 別 detune は `renderFrames` の per-sample pitch_factor として適用される
- `renderFrames` で Osc 1 と Osc 2 を独立に `processSample` し、`mixed = voice1 * osc1_level + (osc2_enabled ? voice2 * osc2_level : 0)` で合成。LFO frame_pos 変調は両 osc に同じ offset を適用、LFO pitch 変調も両 osc に同じ factor を適用
- `osc2_enabled=false` のとき `voice2.processSample` は呼ばれず、CPU コストが削減される
- 既存の `Synth::setFramePosition` を `setOsc1FramePosition` / `setOsc2FramePosition` の 2 つに分割
- iOS: `MoireDSPKernel` の `setFramePosition` API を削除し、`setOsc1FramePosition` / `setOsc2FramePosition` + multi-osc 5 setter を追加。AudioEngine に対応する Swift ラッパー + init defaults を追加
- iOS UI: ContentView の単独 Frame Position スライダーを削除し、Oscillators GroupBox を新設。Osc 1 セクション (Detune ±24 semi / Level / Frame) + Osc 2 セクション (Toggle + 上記 3 種、disabled 時は input がグレーアウト)
- LazyVGrid を 3 行 × 2 列 (ADSR / Filter、Unison / Filter Env、LFO / Oscillators) の対称レイアウトに整理
- DSP テスト 89 → 92 件 (+3: multi-osc clamp / osc2 enabled で 2 周波数同時 / osc2 disabled で単音)
- iOS ビルド成功、warning なし
- Per-osc wavetable (異なる波形ファイル) は次マイルストーン以降に持ち越し

## M5h: Stereo + Pan (equal-power、Unison Spread、LFO Pan destination)

- 2026-05-18 merged from `feature/m5h-stereo`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5h-stereo.md](docs/superpowers/plans/2026-05-18-moire-m5h-stereo.md)

変更点:

- `Synth::renderFrames` を stereo 化 (`outL`, `outR` の 2 ポインタを取る新シグネチャ)。既存 mono overload は削除し、テストを全て stereo overload 経由に書き換え (24 箇所の呼び出しサイトを機械的に修正)
- `VoiceSlot` に `pan_position` / `pan_l` / `pan_r` を追加。equal-power 形式 (`theta = (pan + 1) * π/4`、`pan_l = cos(theta)`、`pan_r = sin(theta)`) で precompute する `compute_pan_gains` ヘルパーを追加
- `noteOn` のクラスタ allocation で各 voice に pan を設定。Unison Spread に基づいて `pan = spread * (2i/(n-1) - 1)` でクラスタ N voice を線形配分。spread=1 で両端 voice が完全 L / 完全 R
- `Synth` に `unison_spread_` atomic と `setUnisonSpread` setter + `unisonSpread` getter を追加
- `LfoDestination` に `Pan = 5` を追加。Pan destination が active のときのみ、`renderFrames` は per-sample で `effective_pan = base_pan + lfo_mod` を計算し `compute_pan_gains` で per-sample pan_l/pan_r を作る fast path (それ以外はキャッシュ済み `slot.pan_l`/`slot.pan_r` を使用)
- iOS: `MoireDSPKernel` の renderFrames API を `renderFrames:intoLeft:right:` に変更 (mono API 削除)、`setUnisonSpread` を追加、AudioEngine を `channels: 2` の AVAudioFormat に変更し、render callback で planar 2-buffer の L/R に書き込む。master gain (0.25) は両チャンネルに適用
- iOS UI: ContentView の Unison GroupBox に Spread スライダーを追加、LFO Destination Picker に Pan オプションを追加 (6 オプション)
- DSP テスト 84 → 89 件 (+5: pan center 等価 / unison spread clamp / unison cluster spread 効果 / LFO Pan モジュレーション)。既存の mono renderFrames を使うテストは全て stereo overload に書き換え
- iOS ビルド成功、warning なし

## QWERTY キーボード入力 (Magic Keyboard / 外部キーボードからの演奏)

- 2026-05-18 committed to `main` (e065081)

変更点:

- 新規 `QwertyKeyboardMap` (Swift) — Ableton Live / GarageBand 互換のキー配列 (`a s d f g h j k` = C 〜 C オクターブ上 / `w e t y u` = 黒鍵) を半音オフセットで持ち、`baseOctave` 引数で MIDI ノート番号に変換する純粋関数
- `ContentView` に SwiftUI `.onKeyPress(phases: [.down, .up])` ハンドラを追加。iOS 17+ の API で外部キーボードの押下/離しイベントを捕捉
- `z` / `x` でベースオクターブをダウン/アップ (範囲 C-1 〜 C9、DAW 標準)。オクターブ変更時は held key を全て noteOff してハングノートを防止
- `heldKeys: [Character: UInt8]` で押下中キーごとに発音した MIDI を記録し、キーリピートによる再トリガを抑止 + リリース時に正しい音が止まるよう保証
- UI 下部にキー配列ヒントと現在の base octave を表示。フォーカス時はアクセントカラー化
- `MoireTests/QwertyKeyboardMapTests.swift` (+8 件) — 白鍵/黒鍵マッピング、大文字小文字、範囲外、オクターブシフトの単体テスト

## M5g: LFO (1 本、Sine / Triangle / Square / Saw、Pitch / Cutoff / Volume / FramePosition モジュレーション)

- 2026-05-18 merged from `feature/m5g-lfo`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5g-lfo.md](docs/superpowers/plans/2026-05-18-moire-m5g-lfo.md)

変更点:

- 新規 `moire::LFO` クラス (位相 0..1 で持つ free-running 発振器)。波形は Sine / Triangle / Square / Saw の 4 種、レートは 0.01〜30 Hz、グローバル位相 (voice 間で共有)
- `WavetableVoice::processSample` に `(store, pitch_factor, frame_position_offset)` overload を追加。phase_increment への倍率と frame_position への加算オフセットを per-sample で受け取れる。既存の単一引数版は新 overload に委譲
- `Synth` に LFO 1 本と `lfo_depth_` / `lfo_destination_` (enum: None / Pitch / Cutoff / Volume / FramePosition) atomic を追加。`setLfoRate` / `setLfoWaveform` / `setLfoDepth` / `setLfoDestination` setter を公開
- `renderFrames` で毎サンプル `lfo.tick()` を呼び、destination に応じて変調を適用:
  - **Pitch**: pitch_factor = 2^(lfo_mod * 1.0)、±12 semitone のビブラート
  - **Cutoff**: filter env のオクターブ寄与に加算 (両方とも ±4 octave スケール)
  - **Volume**: vol_factor = 1.0 + lfo_mod * 0.5、0.5〜1.5 倍のトレモロ
  - **FramePosition**: frame_position に lfo_mod * num_frames を加算、wavetable scanning
  - **None**: 全係数が neutral、M5f と完全同一の挙動
- iOS: `MoireDSPKernel` / AudioEngine に対応 setter、ContentView に LFO GroupBox (Waveform / Destination Picker (Segmented)、Rate / Depth スライダー) を追加。LazyVGrid 2 列構成に 5 番目の GroupBox として配置
- DSP テスト 75 → 84 件 (+9: LFO defaults / clamp / 4 波形 / reset / processSample overload 整合 / pitch_factor=2 / LFO volume modulation)
- iOS ビルド成功、warning なし
- 既知の制限: 3 行目右側のセルが空白になる (5 個の GroupBox を 2 列に配置するため)

## M5f: Filter envelope (±4 octave cutoff モジュレーション + 2 列 UI レイアウト)

- 2026-05-18 merged from `feature/m5f-filter-envelope`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5f-filter-envelope.md](docs/superpowers/plans/2026-05-18-moire-m5f-filter-envelope.md)

変更点:

- `moire::Filter` に `process(input, cutoff_hz)` overload を追加。既存 `process(input)` は新 overload に委譲する形で内部一本化、cutoff のみ呼び出し側から渡せるようになった
- `VoiceSlot` に `Envelope filter_env` を追加し、`noteOn` / `noteOff` / `allNotesOff` で amp envelope と同時にトリガする経路を 4 箇所に挿入
- `Synth` に `base_filter_cutoff_hz_` と `filter_env_depth_` の atomic を追加。`setFilterEnvAttack` / `setFilterEnvDecay` / `setFilterEnvSustain` / `setFilterEnvRelease` / `setFilterEnvDepth` setter を公開
- `setFilterCutoff` は base atomic と per-voice filter atomic の両方を同期更新するよう拡張
- `renderFrames` で毎サンプル `modulated_cutoff = base * 2^(depth * filter_env_level * 4.0)` を計算し、`filter.process(raw, modulated_cutoff)` 新 overload に渡す。±4 octave のレンジで cutoff を変調する
- iOS: `MoireDSPKernel` / AudioEngine に対応 setter を追加、ContentView に Filter Env GroupBox (A/D/S/R + Depth スライダー) を追加
- ContentView を 2 列 `LazyVGrid` レイアウトに refactor。左列に ADSR / Unison、右列に Filter / Filter Env を配置し、iPad の横幅を活用。鍵盤と Panic ボタンはグリッド外で全幅を保つ
- ScrollView で外側をラップし、縦に伸びても収まるよう構造を変更
- DSP テスト 70 → 75 件 (+5: filter process overload 整合 / clamp / filter env modulation の positive / depth=0 / negative)
- iOS ビルド成功、warning なし

## M5e: per-voice Filter (TPT SVF、LPF / HPF / BPF)

- 2026-05-18 merged from `feature/m5e-filter`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5e-filter.md](docs/superpowers/plans/2026-05-18-moire-m5e-filter.md)

変更点:

- 新規 `moire::Filter` クラス (Zavalishin TPT/ZDF state-variable filter) を `dsp/include/moire/filter.hpp` + `dsp/src/filter.cpp` に追加。1 つの計算から LPF / HPF / BPF を取り出す
- パラメータは `std::atomic<double>` (cutoff / resonance) と `std::atomic<Type>` で main thread から書き、RT thread の `process()` が毎サンプル load (relaxed)。状態 `ic1eq` / `ic2eq` は RT thread 専有
- Cutoff [20 Hz, 20 kHz]、Resonance [0.5, 20] でクランプ。`std::tan(π * cutoff / sr)` で warp 係数 g を算出
- `Synth::VoiceSlot` に `Filter filter` を追加し、`renderFrames` 内で各 voice の `voice * env * cluster_gain` を `filter.process(...)` に通す。soft_clip は filter 後に適用
- `Synth` に `setFilterCutoff` / `setFilterResonance` / `setFilterType` setter を追加 (全 voice にブロードキャスト)、サンプルレート伝搬も Filter まで拡張
- `noteOn` で新規クラスタを割り当てる時に `slot.filter.reset()` を呼び、前の音の filter state を引きずらないようにする (retrigger 時は連続性のため reset しない)
- iOS: `MoireDSPKernel` に `setFilterCutoff` / `setFilterResonance` / `setFilterType` を追加、AudioEngine に Swift ラッパー、ContentView に Filter GroupBox (Type: Segmented LPF/HPF/BPF、Cutoff: 対数スケール 20 Hz〜20 kHz、Resonance: 0.5〜20) を追加
- Envelope のリトリガを soft retrigger 化。`tick()` の NoteOn で `level_ = 0.0` のスナップを止め、`attack_slope = (1.0 - level_) / (attack_sec * sr)` で現在のレベルから 1.0 への傾きを再計算する。Filter 導入で露呈した連打時のプチプチ音 (Sustain/Release 中のリトリガで信号が瞬時に 0 に落ちて Filter が click を励起していた問題) を解消
- DSP テスト 63 → 69 件 (+6: Filter defaults / clamp / LPF / HPF / BPF / 極値で finite + Synth 統合テスト)
- iOS ビルド成功、warning なし
- Envelope → cutoff のモジュレーションルーティングは M5f 以降に持ち越し

## M5d: ユニゾン (per-note voice cluster + detune、24 voice、tanh ソフトクリッパー)

- 2026-05-18 merged from `feature/m5d-unison`
- 計画: [docs/superpowers/plans/2026-05-18-moire-m5d-unison.md](docs/superpowers/plans/2026-05-18-moire-m5d-unison.md)

変更点:

- `moire::Envelope` の pending を `std::atomic<Pending>` enum 1 つに集約し、後勝ちセマンティクスに変更。同一オーディオブロック内で `noteOff` と `noteOn` が連続しても、後に書き込まれたイベントが勝つ。`tick()` の冒頭で `exchange(None)` する 1 操作に統合
- Sustain ステージで `sustain_level_` を毎サンプル live-read するよう変更。Sustain 中に SwiftUI スライダーを動かすと即座に音量が変わる (M5c で flag されていた cached_sustain 問題の解消)
- `Synth::kNumVoices` を 8 → 24 に拡張、新規 `kMaxUnison = 7` を導入
- `VoiceSlot` に `cluster_id` (uint32_t) と `cluster_gain` (float、precomputed 1/√N) を追加。`Synth` 内部に `next_cluster_id_` カウンタ
- `forEachActiveByNote` テンプレートヘルパーを新設し、`noteOff` をクラスタ全 voice 対応にリファクタ。死コードになった `findActiveByNote` を削除
- `setUnisonCount` / `setUnisonDetuneCents` setter と `unisonCount` / `unisonDetuneCents` getter を追加 (atomic、relaxed)。count は [1, 7]、cents は [0, 100] でクランプ
- `Synth::noteOn` がユニゾンクラスタを一括 publish するよう書き換え。N voice にデチューンを線形に配分 (`cents * (2i/(n-1) - 1)`)、cluster_id を発番、cluster_gain = 1/√N で precompute、最後に各 voice の `active.store(true, release)` で公開
- 同じ note のリトリガは `forEachActiveByNote` でクラスタ全 voice の envelope を Attack に戻す (cluster 連続性を保つ)
- 新規 `moire::soft_clip(float) -> std::tanh(x)` モジュール (`dsp/include/moire/soft_clip.hpp`) を追加。`Synth::renderFrames` のサンプル出力直前に適用し、voice 数増 + ユニゾンで増えた瞬間ピークを ±1 以内に収める
- iOS 側: `MoireDSPKernel` に `setUnisonCount` / `setUnisonDetuneCents` を追加、AudioEngine に Swift ラッパー、ContentView に Unison GroupBox (Count: 1〜7、Detune: 0〜100 cents) を追加
- DSP テスト 49 → 63 件 (+14)、すべて PASS、`-Werror` clean
- iOS ビルド成功、warning なし

## M5c: ADSR エンベロープ (linear 4 stage、note-off click 除去)

- 2026-05-17 merged from `feature/m5c-adsr`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m5c-adsr.md](docs/superpowers/plans/2026-05-17-moire-m5c-adsr.md)

変更点:

- 新規 `moire::Envelope` クラスを追加。線形 4 stage (Attack / Decay / Sustain / Release) を `tick()` で進める。Main thread は atomic param + pending flag のみを書き換え、RT thread の `tick()` が flag を消費しながら stage を遷移する設計で、非アトミック内部状態 (stage_/level_) を RT thread 専有に保つ
- `Synth::VoiceSlot` に `Envelope envelope` を追加。`renderFrames` は voice 出力に envelope level を乗算し、`envelope.isIdle()` 到達で `active=false` を RT 側から release-store する
- `Synth::noteOff` は即時 active=false ではなく `envelope.noteOff()` で Release stage に遷移させ、`midi_note` は Release 中も保持する。これにより note-off 時の click が消え、Release 中の retrigger も自然な再アタックになる
- `Synth` / `MoireDSPKernel` に `setAttack:` / `setDecay:` / `setSustain:` / `setRelease:` API を追加。AudioEngine の Swift ラッパー経由で ContentView の 4 スライダーから操作できる
- 既存 `test_synth.cpp` を envelope-aware に書き換え (release を 0.0001s に設定して即時 silence をテスト)、envelope 固有の挙動 (release fade、retrigger、attack ramp、allNotesOff broadcast) のテストを 4 件追加
- DSP 49 件 + iOS 15 件すべて PASS、`-Werror` clean
- 既知トレードオフ: Sustain 中に setSustain 値を変えても、現在の note の sustain level には反映されず、次の Attack→Decay 遷移で初めて反映される (cached_sustain は Decay 開始時にキャプチャする実装のため)

## M5b: ポリフォニー (8 voice voice manager)

- 2026-05-17 merged from `feature/m5b-polyphony`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m5b-polyphony.md](docs/superpowers/plans/2026-05-17-moire-m5b-polyphony.md)

変更点:

- `moire::WavetableOscillator` から `WavetableStore` (snapshot ペア + atomic active_index) と `WavetableVoice` (phase / frequency / frame_position) を抽出。`WavetableOscillator` は両者を内蔵する薄いラッパーとして API 互換のまま残す
- 新規 `moire::Synth` クラスを追加。8 voice を保持し、`noteOn` / `noteOff` / `allNotesOff` で MIDI を受け取る。アイドル voice 優先、満杯時は最古 `start_tick` を盗む。同一 note の再トリガは既存 voice を再利用 (click 回避)
- `WavetableStore` は 1 つの Synth に対し共有され、wavetable 切替時の mipmap 再構築は voice 数によらず 1 回で済む
- M5c で ADSR を入れるまでは voice on/off は瞬時 (note-off 時の click は既知)
- iOS 側 `MoireDSPKernel` を `moire::Synth` ベースに切り替え。`setFrequency` / `resetPhase` を廃止し `noteOn:velocity:` / `noteOff:` / `allNotesOff` を追加。`AudioEngine` の `HeldNotes` 経路を廃止しキーボード/MIDI 入力をそのまま kernel に流す
- AudioEngine の出力 gain を 0.5 (-6dB) → 0.25 (-12dB) に変更し、最大 8 voice 想定の headroom を確保
- 既存 `HeldNotes` 構造体 (MIDINote.swift 内に同居) と HeldNotes 関連 XCTest 5 件を削除 (last-note priority 仕様終了)
- DSP 40 テスト + iOS 14 テストすべて PASS、`-Werror` clean

## M5a: アンチエイリアシング (バンドリミット mipmap) + loadWavetable RT-race 修正

- 2026-05-17 merged from `feature/m5a-antialiasing`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md](docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md)

変更点:

- `moire::WavetableOscillator` 内部を `TableSnapshot` 二面 + `std::atomic<std::size_t> active_index_` に置換。`loadWavetable` は非アクティブ面を書き換えてから release-store で公開し、`processSample` は acquire-load で active 面を読むようにした。これにより load 中の RT スレッド読み出しが non-finite / 範囲外を出さない
- ハンドロールの radix-2 in-place 複素 FFT (`moire::fft`) を追加 (third_party ライブラリは未追加)
- `moire::FrameMipmap` を導入。`build_band_limited_frame` が 2048-sample 1 フレームに対し 9 段の mipmap (harmonic 1..(1024 >> k)) を FFT → bin zero → IFFT で構築する
- `processSample` を tri-linear (level × frame × phase) に拡張。mip 選択は `level_f = log2(kFrameSize * |phi_inc|)` を `[0, kNumMipLevels - 1]` にクランプし隣接 2 level を線形補間
- 4 kHz sawtooth 再生時のスパリアスピークが期待ピーク 10% 未満 (実測 ~3%) に収まることを FFT 検証 (`test_oscillator_antialias`)
- iOS 側 API は完全互換 (kernel/AudioEngine/ContentView 不変、`mise run ios-test` 19/19 PASS)
- `kFrameSize` / `kMaxFrames` を `moire/frame_constants.hpp` に抽出して `mipmap.hpp` ⇄ `oscillator.hpp` の循環 include を解消

## M4: Wavetable `.wav` 読み込み (Serum/Vital 互換 + Frame Position)

- 2026-05-17 merged from `feature/m4-wavetable-loading`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m4-wavetable-loading.md](docs/superpowers/plans/2026-05-17-moire-m4-wavetable-loading.md)

変更点:

- `moire::read_wav_pcm16` を chunk-aware に書き換え (`LIST` / `JUNK` などをスキップ)、`read_wavetable` を新規追加して PCM 16/24/32-bit + IEEE float32 と `clm ` チャンクの frame size を読み取れるように
- `moire::WavetableOscillator` に `setFramePosition(double)` を追加、`std::atomic<double> frame_position_` で main/RT 共有。`processSample` をフレーム軸 × phase 軸の 2D 線形補間に拡張
- `MoireDSPKernel` に `loadWavetableFromFile:` / `setFramePosition:` / `numFrames` を追加。Multi-channel WAV は mono に畳む
- 8 frame × 2048 sample の morph wavetable 2 種類 (`sine_to_saw.wav` / `saw_to_square.wav`) を `wavetables/` に同梱、`scripts/generate_wavetables.py` で再生成可能
- `ContentView` に Wavetable Picker (segmented) と Frame Position Slider を追加
- iPad Air 11-inch (M4) シミュレータでビルド成功・既存 19 件の iOS テストすべて通過 (音色変化の実機聴感確認は予定)

## M3: CoreMIDI 入力 (モノフォニック + 最後のノート優先)

- 2026-05-17 merged from `feature/m3-coremidi-input`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m3-coremidi-input.md](docs/superpowers/plans/2026-05-17-moire-m3-coremidi-input.md)

変更点:

- `MoireDSPKernel` に `std::atomic<float> gain_` と `setGain:` を追加、`renderFrames:into:` で gain を適用。デフォルト 0.0 で起動時無音
- Swift `MIDINote` (note → freq) と `HeldNotes` (last-note priority スタック) を実装、9 件の XCTest で振る舞いを検証
- `AudioEngine` に `noteOn(midi:velocity:)` / `noteOff(midi:)` / `allNotesOff()` API を追加、`HeldNotes` を内部状態として保持。旧 `setFrequency(_:)` は削除
- `MIDIInputManager` が `MIDIClientRef` + `MIDIPortRef` を所有、`MIDIInputPortCreateWithBlock` で全 MIDI ソースを購読し Note On/Off を MainActor closure に流す
- `ContentView` を周波数スライダー + Play/Stop から、ピアノキー (C4-C5, 8 鍵) + MIDI ステータス + Panic ボタンに変更。アプリ起動時に AudioEngine と MIDIInputManager を自動 start
- iPad Air 11-inch (M4) シミュレータでピアノキー操作と last-note priority 動作を実地確認済み
- 実機 USB MIDI / Network MIDI Session 経由の接続手順は README に追記

## Hardening (Pre-M3)

- 2026-05-17 merged from `feature/hardening-pre-m3`
- 計画: [docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md](docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md)

変更点:

- `moire::WavetableOscillator::phase_increment_` を `std::atomic<double>` に置き換え、`setFrequency` (store) / `processSample` (load) を `std::memory_order_relaxed` で対称運用。`std::atomic<double>::is_always_lock_free` を `static_assert`、並行スモークテストを追加
- `mise run ios-run` を `xcrun simctl list devices booted` ベースに書き直し、Python で JSON パース、UDID 経由で boot/install/launch するように。Shutdown と Booted が同名で並存しても booted を優先選択
- `xcbeautify 2.16` を mise にピン、`ios-build` / `ios-test` の出力を `--quiet --disable-colored-output` で pretty に。`set -o pipefail` で xcodebuild の exit code を保持
- `xcode-build-server 1.3` を brew で導入、`mise run ios-bsp-config` で `buildServer.json` を生成 + `argv` を相対化する後処理を組み込み。SourceKit-LSP が Xcode の build settings を参照可能に
- `.clangd` に iOS Bridging ファイル用の best-effort セクションを追加

## M2: C++ DSPコアを iOS から呼ぶ (Obj-C++ ブリッジ)

- 2026-05-17 merged from `feature/m2-cpp-bridge`
- 計画: [docs/superpowers/plans/2026-05-17-moire-m2-cpp-bridge.md](docs/superpowers/plans/2026-05-17-moire-m2-cpp-bridge.md)

変更点:

- `ios/project.yml` で `../dsp/src` と `../dsp/include` を `Moire` ターゲットに取り込み、Xcode が直接 C++20 でコンパイル
- `MoireDSPKernel` (Obj-C++) が `std::unique_ptr<moire::WavetableOscillator>` を保持し、Swift bridging header 経由で Swift から利用可能に
- `renderFrames:into:` 1 呼び出しで 1 ブロック分のサンプルを生成 (サンプルごとの Obj-C dispatch を回避)
- `AudioEngine` を Swift `SineGenerator` から C++ `MoireDSPKernel` に切り替え
- `SineGenerator.swift` / `SineGeneratorTests.swift` を削除、`MoireDSPKernelTests.swift` で同等の振る舞いを XCTest
- iPad Air 11-inch (M4) シミュレータで 440Hz サイン波の発音を実地確認済み

## M1: iOSアプリ骨格 (AVAudioEngineでサイン波)

- 2026-05-16 merged from `feature/m1-ios-app-skeleton`
- 計画: [docs/superpowers/plans/2026-05-16-moire-m1-ios-app-skeleton.md](docs/superpowers/plans/2026-05-16-moire-m1-ios-app-skeleton.md)

変更点:

- XcodeGen 経由でビルドできる iOS アプリ `Moire` を `ios/` 配下に追加 (bundle ID `com.asonas.moire`)
- SwiftUI 単画面の Play/Stop ボタン + 周波数スライダー (110-1760Hz)
- `AudioEngine` クラスが `AVAudioEngine` + `AVAudioSourceNode` + `AVAudioSession.playback` を所有
- `SineGenerator` 値型を Swift で実装 (AVFoundation 非依存・テスト可能)。M2 で C++ DSP コア呼び出しに差し替える前提
- `SineGeneratorTests` 4 件 (RMS / DC / ゼロクロス / setFrequency) を XCTest で追加
- mise タスク `ios-gen` / `ios-build` / `ios-test` / `ios-run` で iOS ワークフローを再現可能化
- iPad Air 11-inch (M4) シミュレータで 440Hz サイン波が鳴ることを実地確認済み

## M0: 純粋C++ DSPコア + CLIテスト

- 2026-05-16 merged from `feature/m0-dsp-core`
- 計画: [docs/superpowers/plans/2026-05-16-moire-m0-dsp-core.md](docs/superpowers/plans/2026-05-16-moire-m0-dsp-core.md)

変更点:

- CMake + Ninja + C++20 でビルドする `moire_dsp` static library を `dsp/` 配下に追加
- `WavetableOscillator` (`kFrameSize=2048`, `kMaxFrames=256`, 線形補間、RT 関数は `noexcept` 静的アサート付き)
- 16-bit PCM WAV の読み書き (`write_wav_pcm16` / `read_wav_pcm16`、複数チャンク対応は M4 で対応予定 TODO 済み)
- `generate_sine_table(n)` ヘッダオンリーヘルパ
- doctest 経由のユニットテスト 8 件 / 600 assertions、`-Werror` 込みでクリーンビルド
- CLI ツール `moire_render` がサイン波を WAV に書き出す
- `scripts/analyze_spectrum.py` (numpy + scipy) で FFT ピークと 2 次高調波マージンを検証
- mise タスク `doctor` / `configure` / `build` / `test` / `render` / `deps-py` / `spectrum` / `clean` / `format`
- `.clangd` + `compile_commands.json` でエディタ LSP が C++20 を認識
