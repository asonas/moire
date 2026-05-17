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
mise run ios-test   # Swift 側ユニットテスト (SineGenerator)
mise run ios-run    # Simulator を起動して Moire を立ち上げる
```

Simulator ウィンドウで Play ボタンをタップすると、Mac のスピーカーから 440Hz のサイン波が鳴ります。スライダーで周波数を変更できます。

SourceKit-LSP に Xcode のビルド設定を渡したい場合は、`mise run ios-bsp-config` で `buildServer.json` を再生成します (初回は `brew install xcode-build-server` が必要)。

## Status

- [x] M0: 純粋C++ DSPコア + CLI (`docs/superpowers/plans/2026-05-16-moire-m0-dsp-core.md`)
- [x] M1: iOSアプリ骨格 (AVAudioEngineでサイン波) (`docs/superpowers/plans/2026-05-16-moire-m1-ios-app-skeleton.md`)
- [x] M2: C++コアを iOS から呼ぶ (Obj-C++ ブリッジ) (`docs/superpowers/plans/2026-05-17-moire-m2-cpp-bridge.md`)
- [x] Hardening: データレース解消 / mise タスク堅牢化 / xcbeautify / xcode-build-server (`docs/superpowers/plans/2026-05-17-moire-hardening-pre-m3.md`)
- [ ] M3: CoreMIDI 入力
- [ ] M4: ウェーブテーブル `.wav` 読み込み
- [ ] M5: アンチエイリアシング + ポリ + ユニゾン
