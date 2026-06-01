# 第三オシレータ + ノイズ + 専用サブ 設計

## 背景

`WUB_Emerge Bass`（Xfer Serum2）再現の残差分のうち、優先度#2「オシレータ三基目・ノイズ・専用サブ」。原音はウェーブテーブル3基にノイズと専用サブを重ねて土台の太さと質感を作る。moire は現在ウェーブテーブル2基まで（しかも1基を FM モジュレータに割ける）で、ノイズ源と独立サブを持たない。これがベースの下支えの差分になっている。

## 現状アーキテクチャ

- 各 `VoiceSlot`（synth.hpp:172）は `WavetableVoice voice`(osc1) と `voice2`(osc2) を持つ。共有 `WavetableStore store_` 1つを両 osc が参照。
- render ループ（synth.cpp:621-）はサンプルごとに全 voice を回し、`mixed = sample1*osc1_level (+ sample2*osc2_level if osc2_enabled)` を作り、`raw = mixed * env_level * cluster_gain * vol_factor` → `filter.process(raw, cutoff, drive)` → pan 合算。
- osc2 は `need_osc2 = osc2_enabled || fm>0` のとき計算し、`fm_phase_mod = sample2 * fm` を osc1 の位相変調に渡す（FM 2→1）。
- 変調は `DerivedMods`（modulated_osc1_warp/sync、modulated_fm 等）に集約し、`apply_mod_destination(dest, mod, ...)`（synth.cpp:24）が宛先ごとにアキュムレータへ加算。宛先 enum `LfoDestination`（synth.hpp:66）は 0=None〜9=FmAmount。warp/sync 宛先(7/8)は osc1 に効く。
- `base_osc1_warp`/`base_osc1_sync`/`osc1_level`/`osc1_pitch_factor_base` などをブロック先頭で atomic から読む。

## ゴール

3つのジェネレータ（第三 WT オシ・ホワイトノイズ・専用サブ）を各 voice の**フィルタ前ミックス**に加え、原音の5系統構成に寄せて土台の太さと質感を底上げする。すべて env・cluster_gain・ZDF フィルタ・ドライブを通る。

## スコープ

### 含む
- **Osc 3**: 第三 `WavetableVoice`。osc1 並みフル（level / detune / warp / sync / frame position）。共有 `store_` を使用。`enabled` トグル、既定 off。
- **Noise**: voice ごとのホワイトノイズ（`NoiseSource`、xorshift PRNG）。`mixed` にフィルタ前加算、level 既定 0。
- **Sub**: 専用サブオシ（`SubOscillator`、Sine/Square 選択）。voice の base note の1オクターブ下を追従。`mixed` にフィルタ前加算、level 既定 0。
- **mod 宛先拡張**: `Osc3Warp(10)` / `Osc3Sync(11)` を追加。
- ブリッジ / AudioEngine の setter、UI（OscillatorPanel 縦積み）、WUB パッチ更新。

### 含まない
- per-osc 個別 wavetable（osc3 は store_ 共有。別 proposal `per-osc-wavetable.md`）。
- per-osc level の mod 化（level は静的ノブ）。
- osc3 を FM ソース/先にする（FM は osc2→osc1 のまま）。
- sub のピッチ変調追従（土台安定優先で base note 1oct 下に固定。LFO pitch mod は追わない）。
- 色付きノイズ（White のみ）、sub のオクターブ選択（-1 固定）。

## 設計判断（ブレインストーミング結果）

- osc3 はフル機能（warp/sync/level/detune/frame）。FM トポロジは拡張しない。
- ノイズはホワイト・voice ごと・フィルタ前加算。
- サブは Sine/Square 選択・-1oct 固定・フィルタ前加算。
- mod 宛先は osc3 の warp/sync のみ追加（per-osc level は対象外）。
- UI は案A（全行を縦積み、`oscillatorRow` を osc3 に流用、Noise/Sub/FM をコンパクト帯）。

## アーキテクチャ

### 新規ユニット（単一責務・テスト可能）

#### `NoiseSource`（dsp/include/moire/noise_source.hpp, dsp/src/noise_source.cpp）
- voice ごとのホワイトノイズ。決定的な xorshift32 PRNG を保持。
- API: `void seed(std::uint32_t s) noexcept;`（s==0 は 1 に補正）、`float tick() noexcept;`（[-1, 1) のホワイトノイズ）、`void reset() noexcept;`。
- 各 `VoiceSlot` が1つ持ち、noteOn で voice index 由来の決定的シードを与える（voice ごとに無相関）。

#### `SubOscillator`（dsp/include/moire/sub_oscillator.hpp, dsp/src/sub_oscillator.cpp）
- 位相アキュムレータ式。Sine（`sine_table` 参照）/ Square（`phase < 0.5 ? +1 : -1`）。
- API: `void setSampleRate(double) noexcept;`、`void setFrequency(double hz) noexcept;`、`void setWaveform(int wf) noexcept;`（0=Sine,1=Square）、`float tick() noexcept;`、`void reset() noexcept;`。
- frequency は呼び出し側（Synth.noteOn）が `base note hz / 2` を設定。

### `Synth` / `VoiceSlot`（synth.hpp, synth.cpp）

VoiceSlot に追加: `WavetableVoice voice3;`、`NoiseSource noise;`、`SubOscillator sub;`。

新 atomic パラメータ:
- osc3: `osc3_enabled_{false}`、`osc3_detune_semitones_{0.0}`、`osc3_level_{0.0}`、`osc3_warp_{0.0}`、`osc3_sync_{0.0}`、`osc3_frame_position_{0.0}`（osc1/2 の frame position 保持方法に合わせる）。
- noise: `noise_level_{0.0}`。
- sub: `sub_level_{0.0}`、`sub_waveform_{0}`。

新 setter（synth.hpp/cpp）:
- `setOsc3Enabled(bool)`、`setOsc3Detune(double semitones)`、`setOsc3Level(double)`、`setOsc3Warp(double)`、`setOsc3Sync(double)`、`setOsc3FramePosition(double)`。
- `setNoiseLevel(double)`、`setSubLevel(double)`、`setSubWaveform(int)`。
- 値域・クランプは対応する osc1/osc2 setter に倣う（level/warp/sync など）。

`noteOn`（synth.cpp:438）: 新規 voice 確保時に `slot.voice3.setFrequency(hz)`、`slot.sub.setSampleRate(sample_rate_)` 済み前提で `slot.sub.setFrequency(hz * 0.5)`、`slot.noise.seed(<voice index 由来の決定的シード>)` を設定。`setSampleRate`（synth.cpp:117 付近）で各 voice の sub にも sample rate を伝搬。

`renderFrames` ブロック先頭で新 atomic を読む: `osc3_enabled` / `osc3_level` / `base_osc3_warp` / `base_osc3_sync` / `osc3_pitch_factor_base = pow(2, osc3_detune/12)` / `noise_level` / `sub_level` / `sub_waveform`（sub_waveform は voice の sub に反映）。

`DerivedMods` に `modulated_osc3_warp` / `modulated_osc3_sync` を追加。`derive()` ラムダの引数に osc3 warp/sync を足し、`std::clamp(base_osc3_warp + warp, -1, 1)` / `std::clamp(base_osc3_sync + sync, 0, 1)` を格納。

voice ループ内の合算（synth.cpp:728 付近）を拡張:
```
mixed = sample1 * osc1_level
      + (osc2_enabled ? sample2 * osc2_level : 0)
      + (osc3_enabled ? sample3 * osc3_level : 0)
      + noise_sample * noise_level
      + sub_sample * sub_level
```
- `sample3 = slot.voice3.processSample(store_, m.osc3_pitch_factor, m.frame_pos_offset, m.modulated_osc3_warp, m.modulated_osc3_sync)`（FM なし）。osc3_enabled のときのみ計算。
- `noise_sample = slot.noise.tick()`、`sub_sample = slot.sub.tick()`（level>0 のときのみ tick してよいが、位相連続性のため sub は常に tick し level で gate する。noise は無相関なので level==0 ならスキップ可）。
- 既存の `raw = mixed * env * cluster_gain * vol_factor` 以降は不変。

### mod マトリクス（synth.hpp:66, synth.cpp:24）

- `LfoDestination` に `Osc3Warp = 10`、`Osc3Sync = 11` を追加。
- `apply_mod_destination` にアキュムレータ参照 `double& osc3_warp_mod, double& osc3_sync_mod` を追加し、`case 10: osc3_warp_mod += mod; break; case 11: osc3_sync_mod += mod; break;`。
- 4箇所の呼び出し（synth.cpp:598/651/663/704）に新アキュムレータを渡す。`derive()` で osc3 warp/sync に反映。

### ブリッジ（MoireDSPKernel.h/.mm）
各 setter を中継: `setOsc3Enabled` / `setOsc3Detune` / `setOsc3Level` / `setOsc3Warp` / `setOsc3Sync` / `setOsc3FramePosition` / `setNoiseLevel` / `setSubLevel` / `setSubWaveform`。命名は既存 osc2 系の NS_SWIFT_NAME 規約に合わせる。

### AudioEngine（AudioEngine.swift）
対応する Swift ラッパを追加（既存 `setOsc2*` と同形）。

### UI（OscillatorPanel.swift, SynthPanel.swift, ContentView.swift）
- OscillatorPanel: Osc 2 の後に Divider + **Osc 3** 行（`oscillatorRow` 流用、`isToggleVisible: true`、`osc3Enabled` でトグル・dim）。
- 最下部の FM 行を **Noise / Sub / FM** 帯に拡張: `KnobControl` Noise（0..1）、Sub level（0..1）、Sub Wave の Picker（Sine/Square）、既存 FM。
- 新 `@Binding`（osc3Enabled/Detune/Level/Warp/Sync/Frame、noiseLevel、subLevel、subWaveform）を OscillatorPanel に追加し、`.onChange` で engine setter を呼ぶ。
- ContentView に対応する `@State` を追加し、ContentView → SynthPanel → OscillatorPanel へバインディングを通す（既存 osc2 系の配線をテンプレートに）。OscillatorPanel の呼び出し箇所すべてに新引数を渡す。

### WUB パッチ（ContentView.applyWubPreset）
土台を厚くするため、**Sub（Sine, level 控えめ）** と **Noise（level 控えめ）** を有効化し、対応する `@State` と engine setter を設定。osc3 は既定 off のまま（osc2 を FM ソースに使う現構成を尊重）。具体値は実機試聴で詰める前提。

## データフロー
```
UI ノブ → engine.setOsc3*/setNoiseLevel/setSubLevel/setSubWaveform
  → MoireDSPKernel → Synth atomic
renderFrames: voice ごとに osc1+osc2+osc3+noise+sub を mixed に合算
  → env・cluster_gain・filter・drive → pan → 合算 → distortion → soft_clip
noteOn: voice3.setFrequency(hz) / sub.setFrequency(hz/2) / noise.seed(idx)
mod: Osc3Warp/Osc3Sync 宛先 → derive() → voice3.processSample の warp/sync
```

## エラー処理・境界条件
- osc3_enabled==false のとき voice3 は計算しない（CPU 節約、出力 0 寄与）。
- noise/sub の level==0 でも sub は位相連続性のため tick する（無音寄与）。noise は level==0 ならスキップ可。
- sub frequency は base note hz/2。極端な低音（MIDI 0 → ~4Hz）でも有限。
- xorshift シードは 0 を 1 に補正（0 シードは縮退するため）。
- 新 atomic は relaxed（既存 osc パラメータと同様、独立スカラのため）。

## テスト計画（TDD）

DSP 単体:
- `NoiseSource`（dsp/tests/test_noise_source.cpp）: 出力が全て有限かつ [-1,1) に収まる / 同一シードで再現的 / 異なるシードで異なる系列（無相関の近似確認）。
- `SubOscillator`（dsp/tests/test_sub_oscillator.cpp）: Sine が [-1,1] 滑らか・周期が設定周波数と一致 / Square が ±1 のみ / setFrequency 変更が周期に反映。

DSP 統合（dsp/tests/test_synth.cpp）:
- osc3 を有効化＋level>0 で出力が変わる（osc3 無効時との render 差分）。
- noise_level>0 で出力が変わる。
- sub_level>0 で低域エネルギーが増える（または出力が変わる）。
- mod 宛先 Osc3Warp / Osc3Sync が出力を変える（既存 OscWarp テストに倣い render 比較）。
- 全ジェネレータ有効で2秒レンダリング、全サンプル有限・非無音。

iOS:
- 新 setter（setOsc3*/setNoiseLevel/setSubLevel/setSubWaveform）のラウンドトリップ（クラッシュなし、`MoireDSPKernelTests`）。

## 留意点・割り切り
1. sub はピッチ変調を追わない（土台安定優先）。必要なら後続で追従可能に。
2. ノイズ・サブも amp env を通るため release 後に残らない（意図的）。
3. メモリ増なし（osc3 は store_ 共有）。
4. `apply_mod_destination` の引数が増える（osc3 warp/sync 用）。呼び出し4箇所を同時更新する必要がある。
5. CPU: 全ジェネレータ有効時は voice あたりの処理が増えるが、osc3 は enabled gate、noise は level gate でスキップ可能。多ボイス時の負荷は留意。
