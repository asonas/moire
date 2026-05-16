# Moire M2: C++ DSPコアを iOS から呼ぶ (Obj-C++ ブリッジ) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** M1 の Swift `SineGenerator` を、M0 で作った C++ `moire::WavetableOscillator` を呼ぶ Obj-C++ ブリッジに差し替える。AVAudioSourceNode はそのまま、レンダリングクロージャの中で Obj-C++ kernel の `renderFrames:into:` を呼び出して 1 ブロック分のサンプルを C++ で生成する。iPad シミュレータで M1 と同じく 440Hz サイン波が鳴るところまで持っていく。

**Architecture:**
- `ios/project.yml` に `../dsp/src` と `../dsp/include` を sources/header search path として追加。Xcode が直接 C++20 でコンパイルし、`moire_dsp` 静的ライブラリと同じ実装が iOS バイナリに同梱される。
- Obj-C++ kernel `MoireDSPKernel` (`.h` + `.mm`) が `moire::WavetableOscillator` を `std::unique_ptr` で所有。Swift bridging header 経由で Swift から見える。
- レンダリングは **1 サンプルごとに Obj-C メッセージを送らない**。`renderFrames:into:` の 1 呼び出しで `frameCount` 分のサンプルを書き込む。
- `AudioEngine.swift` が `MoireDSPKernel` を所有。`SineGenerator.swift` と `SineGeneratorTests.swift` は削除。代わりに `MoireDSPKernelTests.swift` で同じ振る舞いを検証。

**Tech Stack:** Swift 5.10 / Obj-C++ / C++20 / SwiftUI / AVFoundation / XcodeGen 2.42 / XCTest

**Decision points (確定済み):**
- Bridge style: AVAudioSourceNode + Obj-C++ kernel (full AUAudioUnit subclass は未来のマイルストーンに繰り越し)
- C++ → iOS build: XcodeGen から `dsp/src/*.cpp` を直接取り込む (CMake toolchain は使わない)
- Swift 側 fallback: `SineGenerator.swift` は削除する

**スコープ外 (後続プラン):**
- M3: CoreMIDI 入力
- M4: ウェーブテーブル `.wav` 読み込み
- M5: アンチエイリアシング + ポリ + ユニゾン
- AUAudioUnit subclass / AUv3 extension 化

---

## File Structure

| ファイル | 責務 |
|---|---|
| `ios/project.yml` | **Modify:** `Moire` ターゲットに `../dsp/src` と `../dsp/include` を追加、C++20 設定 + bridging header 設定 |
| `ios/Moire/Bridging/Moire-Bridging-Header.h` | **Create:** Swift 用 Obj-C bridging header。`MoireDSPKernel.h` を import |
| `ios/Moire/Bridging/MoireDSPKernel.h` | **Create:** Obj-C 公開 API (Swift から見える) |
| `ios/Moire/Bridging/MoireDSPKernel.mm` | **Create:** Obj-C++ 実装。`moire::WavetableOscillator` を保持し、`renderFrames:into:` で 1 ブロックぶんを C++ で生成 |
| `ios/Moire/AudioEngine.swift` | **Modify:** `SineGenerator` 廃止、`MoireDSPKernel` を使う |
| `ios/Moire/SineGenerator.swift` | **Delete** |
| `ios/MoireTests/MoireDSPKernelTests.swift` | **Create:** RMS / 平均 / ゼロクロス / setFrequency を C++ kernel に対して検証 |
| `ios/MoireTests/SineGeneratorTests.swift` | **Delete** |
| `README.md` | **Modify:** M2 を `[x]` に |
| `CHANGE.md` | **Modify:** M2 エントリを最上部に追加 |

**Bridge の RT 安全性ポリシー:**
- AVAudioSourceNode のクロージャは render thread で呼ばれる。クロージャ内では Obj-C メッセージを **1 回だけ** 送る (`kernel.renderFrames(...)`)。サンプルごとに Obj-C を呼ばないので Obj-C dispatch のオーバヘッドは 1 ブロック (256 サンプル程度) に 1 回。
- Obj-C++ kernel の `renderFrames:into:` は **アロケなし**。`moire::WavetableOscillator::processSample` を `frameCount` 回呼ぶだけ。
- Swift → Obj-C 呼び出しはイミュータブルな ARC を持たない引数 (`uint32_t`, `float *`) のみ、ARC retain/release は起きない。
- C++ コア (`moire::WavetableOscillator`) は M0 でリアルタイム安全性を担保済み (`noexcept` 静的アサート、プリアロケ、ロックフリー)。

---

## Tasks

### Task 1: XcodeGen で dsp/ ソースを iOS ターゲットに取り込む

**Files:**
- Modify: `ios/project.yml`

- [ ] **Step 1: `ios/project.yml` の `Moire` ターゲットを更新**

`sources` と `settings.base` に以下を追加 (既存項目は維持)。完了後の `Moire` ターゲット定義は以下のようになる:

```yaml
  Moire:
    type: application
    platform: iOS
    sources:
      - path: Moire
      - path: ../dsp/src
        compilerFlags:
          - '-std=c++20'
      - path: ../dsp/include
        type: folder
        buildPhase: none
    settings:
      base:
        PRODUCT_BUNDLE_IDENTIFIER: com.asonas.moire
        PRODUCT_NAME: Moire
        TARGETED_DEVICE_FAMILY: '1,2'
        ASSETCATALOG_COMPILER_APPICON_NAME: AppIcon
        ASSETCATALOG_COMPILER_GLOBAL_ACCENT_COLOR_NAME: AccentColor
        INFOPLIST_FILE: Moire/Info.plist
        HEADER_SEARCH_PATHS:
          - $(SRCROOT)/../dsp/include
        CLANG_CXX_LANGUAGE_STANDARD: c++20
        CLANG_CXX_LIBRARY: libc++
        GCC_C_LANGUAGE_STANDARD: gnu17
```

Note:
- `../dsp/src` の `compilerFlags: ['-std=c++20']` は念のため。`CLANG_CXX_LANGUAGE_STANDARD: c++20` で target 全体に効くので冗長だが明示。
- `../dsp/include` は `type: folder` + `buildPhase: none` でファイルブラウザにグループとして見せつつコンパイル対象には含めない。
- `INFOPLIST_FILE` は M1 で既に効いている設定 — 既存値を壊さないこと。

- [ ] **Step 2: 同じ設定変更を `MoireTests` ターゲットにも追加**

`MoireTests` ターゲットの `settings.base` に `HEADER_SEARCH_PATHS`, `CLANG_CXX_LANGUAGE_STANDARD`, `CLANG_CXX_LIBRARY` を追加。`sources` には `../dsp/src` は **追加しない** (テストターゲットは Moire app target をリンクするので C++ 実装は app target 側にあれば足りる)。

```yaml
  MoireTests:
    type: bundle.unit-test
    platform: iOS
    sources:
      - path: MoireTests
    settings:
      base:
        PRODUCT_BUNDLE_IDENTIFIER: com.asonas.moire.tests
        GENERATE_INFOPLIST_FILE: 'YES'
        HEADER_SEARCH_PATHS:
          - $(SRCROOT)/../dsp/include
        CLANG_CXX_LANGUAGE_STANDARD: c++20
        CLANG_CXX_LIBRARY: libc++
    dependencies:
      - target: Moire
```

- [ ] **Step 3: 再生成 + ビルドが通ることを確認**

```bash
mise run ios-gen
mise run ios-build
```
Expected: `** BUILD SUCCEEDED **`。この段階ではまだ C++ コードを Swift から呼んでいないので、`dsp/src/*.cpp` がリンクされても誰も触らないだけ。

- [ ] **Step 4: 既存テストが落ちていないことを確認**

```bash
mise run ios-test
```
Expected: 4 件 (SineGeneratorTests) すべて pass。

- [ ] **Step 5: コミット**

```bash
git add ios/project.yml
git ai-commit --context "Pull dsp/ C++ sources into the iOS Moire target via XcodeGen"
```

---

### Task 2: Bridging header と空の MoireDSPKernel

**Files:**
- Create: `ios/Moire/Bridging/Moire-Bridging-Header.h`
- Create: `ios/Moire/Bridging/MoireDSPKernel.h`
- Create: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/project.yml` (bridging header 設定)

- [ ] **Step 1: `ios/Moire/Bridging/Moire-Bridging-Header.h` を作成**

```objc
#ifndef Moire_Bridging_Header_h
#define Moire_Bridging_Header_h

#import "MoireDSPKernel.h"

#endif /* Moire_Bridging_Header_h */
```

- [ ] **Step 2: `ios/Moire/Bridging/MoireDSPKernel.h` を作成 (API のみ、実装なし)**

```objc
#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// moire::WavetableOscillator を内包する Obj-C++ ブリッジ。
/// Swift から見える API は init / setFrequency / resetPhase / renderFrames:into: の 4 つ。
/// renderFrames:into: は AVAudioSourceNode のレンダリングコールバック内から 1 ブロックぶん
/// 一括で呼ばれる (サンプルごとに Obj-C dispatch を避けるため)。
@interface MoireDSPKernel : NSObject

- (instancetype)initWithSampleRate:(double)sampleRate NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

- (void)setFrequency:(double)hz;
- (void)resetPhase;

/// `frameCount` 個のサンプルを `buffer` に書き出す。
/// buffer は呼び出し側で `frameCount` 個分確保済みであること。
- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer NS_SWIFT_NAME(renderFrames(_:into:));

@end

NS_ASSUME_NONNULL_END
```

- [ ] **Step 3: `ios/Moire/Bridging/MoireDSPKernel.mm` を作成 (一時的に no-op、Task 3 で実装)**

```objc++
#import "MoireDSPKernel.h"

#include <cstring>

@implementation MoireDSPKernel

- (instancetype)initWithSampleRate:(double)sampleRate {
    self = [super init];
    if (self) {
        (void)sampleRate;
    }
    return self;
}

- (void)setFrequency:(double)hz {
    (void)hz;
}

- (void)resetPhase {
}

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer {
    std::memset(buffer, 0, sizeof(float) * frameCount);
}

@end
```

- [ ] **Step 4: `ios/project.yml` の Moire ターゲットに bridging header 設定を追加**

`Moire` ターゲットの `settings.base` 末尾に追記:

```yaml
        SWIFT_OBJC_BRIDGING_HEADER: Moire/Bridging/Moire-Bridging-Header.h
```

- [ ] **Step 5: 再生成 + ビルドが通ることを確認**

```bash
mise run ios-gen
mise run ios-build
```
Expected: `** BUILD SUCCEEDED **`。MoireDSPKernel は宣言だけで Swift からはまだ呼んでいない。テストランタイムにも問題なし。

- [ ] **Step 6: テストが落ちていないことを確認**

```bash
mise run ios-test
```
Expected: 4 件 pass。

- [ ] **Step 7: コミット**

```bash
git add ios/Moire/Bridging/ ios/project.yml
git ai-commit --context "Add empty Obj-C++ MoireDSPKernel and Swift bridging header"
```

---

### Task 3: MoireDSPKernel に WavetableOscillator を載せる

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`

- [ ] **Step 1: `ios/Moire/Bridging/MoireDSPKernel.mm` を本実装に置き換え**

```objc++
#import "MoireDSPKernel.h"

#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>

#include <memory>
#include <vector>

@implementation MoireDSPKernel {
    std::unique_ptr<moire::WavetableOscillator> _osc;
    double _sampleRate;
}

- (instancetype)initWithSampleRate:(double)sampleRate {
    self = [super init];
    if (self) {
        _sampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
        _osc = std::make_unique<moire::WavetableOscillator>();
        const auto table = moire::generate_sine_table(moire::WavetableOscillator::kFrameSize);
        _osc->loadWavetable(table, 1);
        _osc->setSampleRate(_sampleRate);
        _osc->setFrequency(440.0);
    }
    return self;
}

- (void)setFrequency:(double)hz {
    _osc->setFrequency(hz);
}

- (void)resetPhase {
    _osc->resetPhase();
}

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer {
    for (uint32_t i = 0; i < frameCount; ++i) {
        buffer[i] = _osc->processSample();
    }
}

@end
```

設計メモ:
- `std::unique_ptr<moire::WavetableOscillator>` を Obj-C++ クラスの ivar として持つ。`.mm` の中なので C++ ivar が使える。Obj-C 側からは内部実装不可視。
- ヘッドルームの ×0.5 は呼び出し側 (AudioEngine の `kernel.renderFrames` 呼び出し直後) ではなく **kernel 内側でやらない** — M0 の CLI と同じく振幅 1.0 を返す。AudioEngine 側で 0.5 を掛ける運用にする (M1 の AVAudioSourceNode が既にそう書かれている)。
- `setFrequency` は MainActor 側から呼ばれる前提だが、render thread の `processSample` と並行に走る可能性がある。M2 ではこのデータレースを「再生中に setFrequency を呼ばない」という暗黙契約で逃げる (M1 と同じ規約)。完全な解決は `std::atomic` 化、これは後続マイルストーンで扱う。

- [ ] **Step 2: ビルド確認**

```bash
mise run ios-build
```
Expected: `** BUILD SUCCEEDED **`、warning ゼロ。`-Werror` 環境で C++ ヘッダの sign-compare 等が出ないこと。

- [ ] **Step 3: テストが落ちていないことを確認**

```bash
mise run ios-test
```
Expected: 4 件 pass。

- [ ] **Step 4: コミット**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.mm
git ai-commit --context "Wire MoireDSPKernel to moire::WavetableOscillator for sample generation"
```

---

### Task 4: MoireDSPKernel の XCTest

**Files:**
- Create: `ios/MoireTests/MoireDSPKernelTests.swift`

- [ ] **Step 1: `ios/MoireTests/MoireDSPKernelTests.swift` を作成**

```swift
import XCTest
@testable import Moire

final class MoireDSPKernelTests: XCTestCase {

    private func renderBlock(_ kernel: MoireDSPKernel, frames: Int) -> [Float] {
        var buffer = [Float](repeating: 0, count: frames)
        buffer.withUnsafeMutableBufferPointer { ptr in
            kernel.renderFrames(UInt32(frames), into: ptr.baseAddress!)
        }
        return buffer
    }

    func testRMSofUnitAmplitudeSineAt440HzOver1Second() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setFrequency(440)
        kernel.resetPhase()

        let n = 48000
        let samples = renderBlock(kernel, frames: n)
        var sumSq: Double = 0
        for s in samples {
            sumSq += Double(s) * Double(s)
        }
        let rms = (sumSq / Double(n)).squareRoot()
        XCTAssertEqual(rms, 0.7071, accuracy: 0.001)
    }

    func testMeanIsApproximatelyZero() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setFrequency(440)
        kernel.resetPhase()

        let n = 48000
        let samples = renderBlock(kernel, frames: n)
        var sum: Double = 0
        for s in samples { sum += Double(s) }
        let mean = sum / Double(n)
        XCTAssertLessThan(abs(mean), 1e-3)
    }

    func testZeroCrossingsAt440Hz() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setFrequency(440)
        kernel.resetPhase()

        let n = 48000
        let samples = renderBlock(kernel, frames: n)

        var crossings = 0
        var prev = samples[0]
        for i in 1..<n {
            let cur = samples[i]
            if (prev <= 0 && cur > 0) || (prev >= 0 && cur < 0) {
                crossings += 1
            }
            prev = cur
        }
        XCTAssertGreaterThanOrEqual(crossings, 878)
        XCTAssertLessThanOrEqual(crossings, 882)
    }

    func testSetFrequencyChangesOutput() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setFrequency(0)
        kernel.resetPhase()

        // 周波数 0 → 無音
        let silent = renderBlock(kernel, frames: 100)
        for s in silent {
            XCTAssertEqual(s, 0.0)
        }

        // 周波数 440 に変えると非ゼロが出る
        kernel.setFrequency(440)
        kernel.resetPhase()
        let after = renderBlock(kernel, frames: 8)
        // 先頭は sin(0) = 0、2 サンプル目以降にゼロでない値が現れる
        var sawNonZero = false
        for i in 1..<after.count {
            if abs(after[i]) > 0.01 {
                sawNonZero = true
                break
            }
        }
        XCTAssertTrue(sawNonZero)
    }
}
```

- [ ] **Step 2: 再生成 + テスト実行**

```bash
mise run ios-gen
mise run ios-test
```
Expected: 既存 4 件 (SineGeneratorTests) + 新規 4 件 (MoireDSPKernelTests) = **8 件 pass**、`** TEST SUCCEEDED **`。

- [ ] **Step 3: コミット**

```bash
git add ios/MoireTests/MoireDSPKernelTests.swift
git ai-commit --context "Add MoireDSPKernel unit tests mirroring SineGenerator suite"
```

---

### Task 5: AudioEngine を MoireDSPKernel ベースに切り替え

**Files:**
- Modify: `ios/Moire/AudioEngine.swift`

- [ ] **Step 1: `ios/Moire/AudioEngine.swift` を以下に置き換え**

```swift
import AVFoundation
import Foundation

/// AVAudioEngine + AVAudioSourceNode + AVAudioSession の所有者。
/// UI スレッド (`@MainActor`) から `start()` / `stop()` を呼ぶ。
/// SourceNode のレンダリングコールバックは AudioUnit のレンダリングスレッド上で走り、
/// その中で MoireDSPKernel.renderFrames(_:into:) を 1 回だけ呼んで 1 ブロック分のサンプルを得る。
@MainActor
final class AudioEngine {
    private let engine = AVAudioEngine()
    private let sampleRate: Double = 48000
    private var sourceNode: AVAudioSourceNode?
    private let kernel: MoireDSPKernel

    var isRunning: Bool { engine.isRunning }

    init() {
        self.kernel = MoireDSPKernel(sampleRate: 48000)
    }

    func start() throws {
        guard !engine.isRunning else { return }

        let session = AVAudioSession.sharedInstance()
        try session.setCategory(.playback, mode: .default, options: [])
        try session.setActive(true)

        let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 1)!

        if sourceNode == nil {
            let node = AVAudioSourceNode(format: format) { [unowned self] _, _, frameCount, audioBufferList in
                let abl = UnsafeMutableAudioBufferListPointer(audioBufferList)
                guard let buf = abl.first, let raw = buf.mData else { return noErr }
                let ptr = raw.assumingMemoryBound(to: Float.self)
                self.kernel.renderFrames(frameCount, into: ptr)
                // -6 dB ヘッドルーム (M1 と同じ。kernel は振幅 1.0 を返すので呼び出し側で減衰)
                for i in 0..<Int(frameCount) {
                    ptr[i] *= 0.5
                }
                return noErr
            }
            engine.attach(node)
            engine.connect(node, to: engine.mainMixerNode, format: format)
            sourceNode = node
        }

        try engine.start()
    }

    func stop() {
        if engine.isRunning {
            engine.stop()
        }
        try? AVAudioSession.sharedInstance().setActive(false, options: [.notifyOthersOnDeactivation])
    }

    func setFrequency(_ hz: Double) {
        kernel.setFrequency(hz)
    }
}
```

変更点:
- `private var generator = SineGenerator(...)` → `private let kernel: MoireDSPKernel`
- `init()` を明示宣言して kernel を初期化
- レンダリングクロージャ内のループ `ptr[frame] = self.generator.nextSample() * 0.5` を kernel 一括呼び出し + 後段の振幅減衰に変更

- [ ] **Step 2: ビルド + テスト**

```bash
mise run ios-build
mise run ios-test
```
Expected: ビルド成功、テスト 8 件 pass (SineGeneratorTests + MoireDSPKernelTests がまだ両方存在)。

- [ ] **Step 3: コミット**

```bash
git add ios/Moire/AudioEngine.swift
git ai-commit --context "Switch AudioEngine to MoireDSPKernel for sample generation"
```

---

### Task 6: SineGenerator と そのテストを削除

**Files:**
- Delete: `ios/Moire/SineGenerator.swift`
- Delete: `ios/MoireTests/SineGeneratorTests.swift`

- [ ] **Step 1: 2 ファイルを削除**

```bash
command rm ios/Moire/SineGenerator.swift
command rm ios/MoireTests/SineGeneratorTests.swift
```

- [ ] **Step 2: 再生成 + ビルド + テスト**

```bash
mise run ios-gen
mise run ios-build
mise run ios-test
```
Expected:
- ビルド成功 (`SineGenerator` を参照しているコードは AudioEngine だけだったが Task 5 で外したので、誰も参照しない)
- テスト 4 件 (MoireDSPKernelTests のみ) pass

ビルドで「`SineGenerator` not found」エラーが出る場合は、`xcodegen generate` が project.pbxproj をリフレッシュできていない。`ls ios/Moire/` で SineGenerator.swift が無いことを確認した上で、もう一度 `mise run ios-gen` を実行。

- [ ] **Step 3: コミット**

```bash
git rm ios/Moire/SineGenerator.swift ios/MoireTests/SineGeneratorTests.swift
git ai-commit --context "Remove SineGenerator now that MoireDSPKernel covers the same contract"
```

---

### Task 7: iPad Simulator で耳確認

**Files:** なし (手動検証)

- [ ] **Step 1: シミュレータでアプリ起動**

```bash
mise run ios-run
```

- [ ] **Step 2: Mac のスピーカーで確認**

Simulator ウィンドウで:
1. "Moire" タイトル + 440Hz 表示 + スライダー
2. **Play** タップ → 440Hz サイン波が聴こえる (M1 と同じ音)
3. スライダーを動かす → 音程が変わる
4. **Stop** → 音が止まる

M1 との聴感差はないことが正しい (中身が Swift サイン波から C++ 経由になっただけ)。

- [ ] **Step 3: 結果記録 (オプショナル、コミット不要)**

---

### Task 8: README + CHANGE.md + マイルストーントラッカー更新

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: `README.md` の Status セクションで M2 を `[x]` に変更**

該当行のみを更新:

```markdown
- [x] M2: C++コアを iOS から呼ぶ (Obj-C++ ブリッジ) (`docs/superpowers/plans/2026-05-17-moire-m2-cpp-bridge.md`)
```

(`(AUAudioUnit ブリッジ)` の表記は実装が Obj-C++ kernel + AVAudioSourceNode となったので `(Obj-C++ ブリッジ)` に補正。)

- [ ] **Step 2: `CHANGE.md` の先頭に M2 エントリを追加**

既存の `## M1: ...` の上に挿入。完了後の `CHANGE.md` 先頭は以下のような形:

````markdown
# CHANGE

main に取り込まれた機能のサマリ。新しいものほど上に並ぶ。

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

(既存)
````

(既存の M1, M0 セクションは触らない。)

- [ ] **Step 3: 最終検証**

```bash
mise run clean
mise run test
mise run spectrum
mise run ios-test
mise run ios-build
```
すべて成功すること。

- [ ] **Step 4: コミット**

```bash
git add README.md CHANGE.md
git ai-commit --context "Mark M2 complete in README and CHANGE.md"
```

- [ ] **Step 5: M2 コミット履歴を確認**

```bash
git --no-pager log --oneline main..HEAD
```

8 コミット程度が並ぶことを確認。

---

## Self-Review チェック結果

**1. Spec coverage:**
- ユーザ判断 (AVAudioSourceNode + Obj-C++ レンダラ / XcodeGen direct C++ / SineGenerator 削除): Task 1+2+3 で実装、Task 6 で削除。
- IDEA.md §4 (AVAudioEngine 採用): M1 で確立した経路を維持、M2 では中身を C++ に差し替えのみ。
- IDEA.md §5 (RT スレッドでアロケ禁止): Task 3 で kernel は `std::unique_ptr` を init で確保、render では `processSample` のみ。Obj-C dispatch は 1 ブロックに 1 回のみ。
- IDEA.md §11 (推奨進め方の③ AUAudioUnit + CoreMIDI): M2 では AVAudioSourceNode のままなので AUAudioUnit 化は次マイルストーンに繰り越し (ユーザ判断)。CoreMIDI は M3。
- changelog-on-merge ルール: Task 8 で CHANGE.md 追記。

**2. Placeholder scan:** "TODO" "TBD" "appropriate error handling" 無し。Task 2 で一時的に no-op MoireDSPKernel.mm を作るが、Task 3 で確実に本実装に置き換えるステップを明示している。

**3. Type consistency:**
- `MoireDSPKernel(sampleRate:)` initializer: Task 2 で宣言、Task 3 で実装、Task 4 (テスト) / Task 5 (AudioEngine) で同じシグネチャで呼び出し。
- `kernel.setFrequency(_:)` / `kernel.resetPhase()` / `kernel.renderFrames(_:into:)`: 全タスクで同じ Swift シグネチャ。
- `moire::WavetableOscillator::kFrameSize` (M0 で定義): Task 3 で `moire::generate_sine_table(...)` の引数に渡す。
- ヘッドルーム ×0.5: kernel の外側 (AudioEngine) で適用 (Task 5)。kernel は振幅 1.0 を返す (Task 3 / 4 のテストは 振幅 1.0 を仮定して RMS ≈ 0.7071 を期待)。

---

## Execution Handoff

Plan complete and saved to `docs/superpowers/plans/2026-05-17-moire-m2-cpp-bridge.md`. Two execution options:

1. **Subagent-Driven (recommended)** — fresh subagent per task, review between tasks
2. **Inline Execution** — executing-plans, checkpoints

Which approach?
