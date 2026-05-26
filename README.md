# moire

iPad向け自作ウェーブテーブルシンセ。背景と設計判断は [IDEA.md](IDEA.md) を、現在進行中の実装計画は [docs/superpowers/plans/](docs/superpowers/plans/) を参照。

## Setup

```bash
mise install                       # cmake, ninja, python, xcodegen, xcbeautify を導入
brew install xcode-build-server    # iOS エディタ補完を有効化 (任意)
mise run doctor                    # 必須ツール (Xcode 含む) のバージョン確認
```

GitHub API のレート制限に当たった場合は `GITHUB_TOKEN="$(gh auth token)" mise install` で `gh` のトークンを流用できます。

## Build & Test (DSP core)

```bash
mise run build    # dsp/ を CMake + Ninja でビルド
mise run test     # doctest 経由でユニットテスト実行
mise run render   # 440Hz サイン波を /tmp/moire_sine440.wav に書き出し
mise run spectrum # 生成WAVのFFTピークを検証
```

`mise run spectrum` を初回実行する前に、Python 依存をインストールします:

```bash
mise run deps-py  # numpy, scipy を --user で導入
```

エディタの clangd が C++20 を認識するには、最低 1 度 `mise run build` を実行して `build/compile_commands.json` を生成しておく必要があります。

## Build & Run (iOS app)

```bash
mise run ios-gen    # XcodeGen で ios/Moire.xcodeproj を生成
mise run ios-build  # iPad Air 11-inch (M4) シミュレータ向けにビルド
mise run ios-test   # Swift 側ユニットテスト (MoireDSPKernel / MIDINote)
mise run ios-run    # Simulator を起動して Moire を立ち上げる
```

Simulator ウィンドウで Play ボタンをタップすると、Mac のスピーカーから 440Hz のサイン波が鳴ります。スライダーで周波数を変更できます。

SourceKit-LSP に Xcode のビルド設定を渡したい場合は、`mise run ios-bsp-config` で `buildServer.json` を再生成します (初回は `brew install xcode-build-server` が必要)。

### Wavetable プリセット

アプリ起動後に画面上部の Wavetable Picker でプリセットを選び、Frame Position スライダーでフレーム間を連続的に補間できる。同梱の wavetable は `wavetables/` 配下の float32 WAV (Serum/Vital 互換、`clm ` チャンク付き) で、`mise run wavetables` で再生成できる。

| プリセット | 素材 | 性格 |
| --- | --- | --- |
| `sine_to_saw` | 合成 | サイン → 鋸歯への線形モーフ |
| `saw_to_square` | 合成 (加算) | 鋸歯 → 矩形 |
| `thick_bass` | AKWF `ebass` | 太いベース、暗→明にモーフ |
| `sub_bass` | AKWF `ebass` (低 centroid) | 基音優位、サブベース寄り |
| `growl_bass` | AKWF `dbass` | 歪んだベース、グロウル |

`thick_bass` / `sub_bass` / `growl_bass` の素材は [AKWF (Adventure Kid Waveforms)](https://github.com/KristofferKarlAxelEkstrand/AKWF-FREE) (CC0) を 8 フレーム × 2048 サンプルに再構成したもの。手元で再生成するには:

```bash
python scripts/fetch_akwf_bass.py .cache/akwf/  # 初回のみ、AKWF を .cache/akwf/ に取得
mise run wavetables                              # wavetables/*.wav を再生成
```

### 実機での MIDI 入力 (任意)

シミュレータでは外部 USB MIDI デバイスが見えない (CoreMIDI のシミュレータ実装が限定的) ため、実機接続をしたい場合は以下のいずれか:

1. **USB MIDI キーボード + USB-C カメラアダプタ (iPad)**: iPad の USB-C ポートに USB MIDI キーボードを直挿しすると CoreMIDI から自動で見える。アプリ起動後 `MIDI sources` の数字が増えていれば接続成功。鍵盤を弾くと Moire の音が鳴る。
2. **Mac の Audio MIDI Setup で Network MIDI Session を有効化 → 同じネットワーク上の iPad に流す**: macOS の Audio MIDI Setup.app で `Network` セッションを開き有効化、Bonjour 経由でデバイスを連結。iPad の Moire が `MIDI sources: 1+` を表示すれば接続済み。Mac 上の DAW から Network Session に出力するとアプリに届く。

接続が確立すると、画面上の `last event` 行に `MIDI ON 60 v100` 等が表示される。

## Status

- [x] M0: 純粋C++ DSPコア + CLI (`docs/superpowers/plans/2026-05-16-moire-m0-dsp-core.md`)
- [x] M1: iOSアプリ骨格 (AVAudioEngineでサイン波) (`docs/superpowers/plans/2026-05-16-moire-m1-ios-app-skeleton.md`)
- [x] M2: C++コアを iOS から呼ぶ (Obj-C++ ブリッジ) (`docs/superpowers/plans/2026-05-17-moire-m2-cpp-bridge.md`)
- [x] Hardening: データレース解消 / mise タスク堅牢化 / xcbeautify / xcode-build-server (`docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md`)
- [x] M3: CoreMIDI 入力 (モノフォニック + 最後のノート優先) (`docs/superpowers/plans/2026-05-17-moire-m3-coremidi-input.md`)
- [x] M4: Wavetable `.wav` 読み込み (Serum/Vital 互換、Frame Position スライダー) (`docs/superpowers/plans/2026-05-17-moire-m4-wavetable-loading.md`)
- [x] M5a: アンチエイリアシング (バンドリミット mipmap + tri-linear) + loadWavetable RT-race 修正 (`docs/superpowers/plans/2026-05-17-moire-m5a-antialiasing.md`)
- [x] M5b: ポリフォニー (8 voice voice manager、oldest-first voice stealing) (`docs/superpowers/plans/2026-05-17-moire-m5b-polyphony.md`)
- [x] M5c: ADSR エンベロープ (linear 4 stage、note-off click 除去) (`docs/superpowers/plans/2026-05-17-moire-m5c-adsr.md`)
- [x] M5d: ユニゾン (per-note voice cluster + detune、24 voice、tanh ソフトクリッパー) (`docs/superpowers/plans/2026-05-18-moire-m5d-unison.md`)
- [x] M5e: per-voice Filter (TPT SVF、LPF / HPF / BPF) (`docs/superpowers/plans/2026-05-18-moire-m5e-filter.md`)
- [x] M5f: Filter envelope (±4 octave cutoff モジュレーション + 2 列 UI レイアウト) (`docs/superpowers/plans/2026-05-18-moire-m5f-filter-envelope.md`)
- [x] M5g: LFO (1 本、Sine / Triangle / Square / Saw、Pitch / Cutoff / Volume / FramePosition モジュレーション) (`docs/superpowers/plans/2026-05-18-moire-m5g-lfo.md`)
- [x] M5h: Stereo + Pan (equal-power、Unison Spread、LFO Pan destination) (`docs/superpowers/plans/2026-05-18-moire-m5h-stereo.md`)
- [x] M5i: 複数オシレーター (2 osc + per-osc detune / frame / level、osc2 enable) (`docs/superpowers/plans/2026-05-18-moire-m5i-multi-osc.md`)
