# Moire M3: CoreMIDI 入力 (モノフォニック + 最後のノート優先) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** iOS Moire アプリで CoreMIDI を介して外部 MIDI ノートオン/オフを受信し、`MoireDSPKernel` の周波数とゲイン (0/1 のハードゲート) を制御してモノフォニックシンセとして発音させる。ボイシングは「最後のノート優先」。`ContentView` は周波数スライダーをやめ、ピアノキー風の Fake MIDI ボタンを並べる (タッチで Note On、リリースで Note Off)。シミュレータでは Fake ボタンで動作確認、実機 + USB MIDI / Network Session 接続手順は README に記載して後回し。

**Architecture:**
- `MoireDSPKernel` に `std::atomic<float> gain_` を追加。`processSample()` の戻り値に `gain` を掛ける。M0 の WavetableOscillator はそのまま、Hardening で atomic 化済みの `phase_increment_` が周波数差し替えを安全に。
- Swift 側に `MIDINote` (ノート番号 → 周波数) と `HeldNotes` (last-note priority のスタック) を純粋値として実装。XCTest しやすい。
- `MIDIInputManager` が CoreMIDI クライアント + ポートを所有、`MIDIInputPortCreateWithBlock` (legacy だが iOS 17 で動作する) で `MIDIPacketList` 経由のノートメッセージを受け取り、Note On/Off を closure で `AudioEngine` に流す。
- `AudioEngine` に `noteOn(midi:, velocity:)` / `noteOff(midi:)` API を追加し、内部で `HeldNotes` を保持。`current` ノートに合わせて `kernel.setFrequency` と `kernel.setGain(0/1)` を呼ぶ。
- アプリ起動時に AudioEngine を自動起動 (gain=0 なので無音)。ノートが来ると初めて鳴る。M1/M2 の Play/Stop ボタンは廃止。

**Tech Stack:** Swift 5.10 / SwiftUI / CoreMIDI / Obj-C++ / C++20 / `std::atomic`

**Decision points (確定済み):**
- ボイシング: モノフォニック + 最後のノート優先
- MIDI 検証: Fake MIDI ボタン + 実 MIDI ドキュメント
- Note Off: ハードゲート (envelope は M5)

**スコープ外:**
- M4: ウェーブテーブル `.wav` 読み込み (本物の Serum スタイル波形差し替え)
- M5: アンチエイリアシング + ポリフォニー + ユニゾン + ADSR envelope
- MIDI 2.0 UMP 対応 (legacy `MIDIPacketList` で十分)
- Bluetooth MIDI のペアリング UI

---

## File Structure

| ファイル | 責務 |
|---|---|
| `ios/Moire/Bridging/MoireDSPKernel.h` | **Modify:** `setGain:` を追加 |
| `ios/Moire/Bridging/MoireDSPKernel.mm` | **Modify:** `std::atomic<float> gain_{0.0f}` ivar、`setGain:`、`renderFrames:into:` で gain 適用 |
| `ios/MoireTests/MoireDSPKernelTests.swift` | **Modify:** gain=0 で無音 / gain=1 で振幅維持 / gain=0.5 で半分のテスト追加 |
| `ios/Moire/MIDINote.swift` | **Create:** `MIDINote.frequency(forNoteNumber:)` + `HeldNotes` struct |
| `ios/MoireTests/MIDINoteTests.swift` | **Create:** ノート→周波数 / `HeldNotes` のスタック挙動 |
| `ios/Moire/AudioEngine.swift` | **Modify:** `noteOn(midi:velocity:)` / `noteOff(midi:)` 追加、旧 `setFrequency(_:)` 廃止、`HeldNotes` を保持 |
| `ios/Moire/MIDIInputManager.swift` | **Create:** CoreMIDI クライアント + 入力ポート + ソース接続 + Note On/Off → closure |
| `ios/Moire/ContentView.swift` | **Modify:** スライダーと Play/Stop を廃止、ピアノキー (C4〜B4) + MIDI ステータス表示。`AudioEngine` は `onAppear` で自動起動 |
| `README.md` | **Modify:** Status に M3 を `[x]`、iOS 操作セクションに MIDI 接続手順を追加 |
| `CHANGE.md` | **Modify:** 先頭に M3 エントリ |

**スレッドモデル:**
- AudioEngine は `@MainActor`。`noteOn` / `noteOff` も MainActor で受ける。
- CoreMIDI の `MIDIInputPortCreateWithBlock` のコールバックは MIDI thread (非 MainActor) で発火するため、`MIDIInputManager` の中で `Task { @MainActor in ... }` を介して AudioEngine に渡す。MIDI thread でアロケしないように、closure は MainActor へ enqueue するだけにする。
- データレース: `kernel.setFrequency` / `kernel.setGain` はどちらも `std::atomic<...>` 経由で書き込まれるので RT スレッド (AVAudioSourceNode のレンダリングコールバック) と並行しても安全。

---

## Tasks

### Task 1: MoireDSPKernel に gain を追加 + 単体テスト

**Files:**
- Modify: `ios/Moire/Bridging/MoireDSPKernel.h`
- Modify: `ios/Moire/Bridging/MoireDSPKernel.mm`
- Modify: `ios/MoireTests/MoireDSPKernelTests.swift`

- [ ] **Step 1: `MoireDSPKernel.h` に `setGain:` を追加**

`- (void)resetPhase;` の下に追加 (renderFrames:into: の前):

```objc
- (void)setGain:(float)gain;
```

メソッドコメントは要らない (1 行 API)。

- [ ] **Step 2: `MoireDSPKernel.mm` を更新**

`std::atomic<float> _gain;` ivar を追加し、`setGain:` 実装 + `renderFrames:into:` で gain 適用。完了後の `.mm` 全体:

```objc++
#import "MoireDSPKernel.h"

#include <moire/oscillator.hpp>
#include <moire/sine_table.hpp>

#include <atomic>
#include <memory>
#include <vector>

@implementation MoireDSPKernel {
    std::unique_ptr<moire::WavetableOscillator> _osc;
    double _sampleRate;
    std::atomic<float> _gain;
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
        _gain.store(0.0f, std::memory_order_relaxed);  // 起動時は無音
    }
    return self;
}

- (void)setFrequency:(double)hz {
    _osc->setFrequency(hz);
}

- (void)resetPhase {
    _osc->resetPhase();
}

- (void)setGain:(float)gain {
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    _gain.store(gain, std::memory_order_relaxed);
}

- (void)renderFrames:(uint32_t)frameCount into:(float *)buffer {
    const float gain = _gain.load(std::memory_order_relaxed);
    for (uint32_t i = 0; i < frameCount; ++i) {
        buffer[i] = _osc->processSample() * gain;
    }
}

@end
```

ポイント: `_gain` のデフォルトは 0.0 (無音)。これにより M3 の AudioEngine が auto-start しても、ノートが来るまでアプリは無音。

- [ ] **Step 3: 既存テストを更新 + gain テスト追加**

`ios/MoireTests/MoireDSPKernelTests.swift` を読んで、既存の 4 テスト (`testRMSofUnitAmplitudeSineAt440HzOver1Second`, `testMeanIsApproximatelyZero`, `testZeroCrossingsAt440Hz`, `testSetFrequencyChangesOutput`) の **冒頭に `kernel.setGain(1.0)` を追加**する。これがないと kernel は無音状態 (gain=0) のままで RMS や zero-crossing 検証が壊れる。

具体例 — `testRMSofUnitAmplitudeSineAt440HzOver1Second` 内:

```swift
func testRMSofUnitAmplitudeSineAt440HzOver1Second() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(1.0)              // ← 追加
    kernel.setFrequency(440)
    kernel.resetPhase()
    // ... (既存コード続く)
}
```

同様に他の 3 テストにも `kernel.setGain(1.0)` を `kernel.setFrequency(...)` の手前に追加。

`testSetFrequencyChangesOutput` だけは注意: 「周波数 0 のとき無音」を確認する前半部分は gain=1 のままにし、後半 (周波数 440 に切り替え) で振幅検証を行う。先頭に `kernel.setGain(1.0)` を加えれば既存ロジックそのまま通る (gain=1 でも freq=0 なら無音は正しい)。

新規テストを末尾に 3 件追加:

```swift
func testGainZeroProducesSilenceEvenAt440Hz() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(0.0)
    kernel.setFrequency(440)
    kernel.resetPhase()
    let samples = renderBlock(kernel, frames: 480)
    for s in samples {
        XCTAssertEqual(s, 0.0)
    }
}

func testGainOneRestoresFullAmplitude() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(1.0)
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

func testGainHalfHalvesAmplitude() {
    let kernel = MoireDSPKernel(sampleRate: 48000)
    kernel.setGain(0.5)
    kernel.setFrequency(440)
    kernel.resetPhase()

    let n = 48000
    let samples = renderBlock(kernel, frames: n)
    var sumSq: Double = 0
    for s in samples {
        sumSq += Double(s) * Double(s)
    }
    let rms = (sumSq / Double(n)).squareRoot()
    // 振幅が半分 → RMS も半分の 0.7071/2 ≈ 0.3536
    XCTAssertEqual(rms, 0.3536, accuracy: 0.001)
}
```

- [ ] **Step 4: ビルド + テスト**

```bash
mise run ios-gen
mise run ios-build
mise run ios-test
```

Expected: ビルド成功、テスト 7 件 (既存 4 + 新規 3) すべて pass。`Test Succeeded`。

- [ ] **Step 5: コミット**

```bash
git add ios/Moire/Bridging/MoireDSPKernel.h ios/Moire/Bridging/MoireDSPKernel.mm ios/MoireTests/MoireDSPKernelTests.swift
git ai-commit --context "Add atomic gain control to MoireDSPKernel and verify it gates output amplitude"
```

---

### Task 2: MIDINote.swift と HeldNotes ステートマシン

**Files:**
- Create: `ios/Moire/MIDINote.swift`
- Create: `ios/MoireTests/MIDINoteTests.swift`

- [ ] **Step 1: `ios/Moire/MIDINote.swift` を作成**

```swift
import Foundation

/// MIDI ノート番号 (0-127) と周波数の変換。
enum MIDINote {
    /// ノート番号から周波数 (Hz) を計算する。
    /// 440Hz = A4 = note 69 を基準に半音 = 2^(1/12) の指数で換算。
    static func frequency(forNoteNumber note: UInt8) -> Double {
        let semitonesFromA4 = Double(Int(note) - 69)
        return 440.0 * pow(2.0, semitonesFromA4 / 12.0)
    }
}

/// モノフォニックシンセ用 last-note priority のホールドスタック。
/// `noteOn` で stack の末尾に積み (同じノートがあれば取り除いてから積み直す)、
/// `noteOff` で取り除く。`current` は最後に積まれたノート (なければ nil)。
struct HeldNotes {
    private(set) var stack: [UInt8] = []

    var current: UInt8? { stack.last }
    var isPlaying: Bool { !stack.isEmpty }

    mutating func noteOn(_ note: UInt8) {
        stack.removeAll { $0 == note }
        stack.append(note)
    }

    mutating func noteOff(_ note: UInt8) {
        stack.removeAll { $0 == note }
    }

    mutating func reset() {
        stack.removeAll()
    }
}
```

- [ ] **Step 2: `ios/MoireTests/MIDINoteTests.swift` を作成**

```swift
import XCTest
@testable import Moire

final class MIDINoteTests: XCTestCase {

    func testFrequencyForA4Is440Hz() {
        XCTAssertEqual(MIDINote.frequency(forNoteNumber: 69), 440.0, accuracy: 0.001)
    }

    func testFrequencyForA3Is220Hz() {
        XCTAssertEqual(MIDINote.frequency(forNoteNumber: 57), 220.0, accuracy: 0.001)
    }

    func testFrequencyForA5Is880Hz() {
        XCTAssertEqual(MIDINote.frequency(forNoteNumber: 81), 880.0, accuracy: 0.001)
    }

    func testFrequencyForC4IsAbout261Hz() {
        // 中央 C (note 60) = 261.626 Hz
        XCTAssertEqual(MIDINote.frequency(forNoteNumber: 60), 261.626, accuracy: 0.01)
    }

    func testHeldNotesEmpty() {
        let held = HeldNotes()
        XCTAssertNil(held.current)
        XCTAssertFalse(held.isPlaying)
    }

    func testHeldNotesLastNotePriority() {
        var held = HeldNotes()
        held.noteOn(60)
        XCTAssertEqual(held.current, 60)

        held.noteOn(64)
        XCTAssertEqual(held.current, 64) // 直近押下が優先

        held.noteOff(64)
        XCTAssertEqual(held.current, 60) // C4 がまだ押されているので戻る

        held.noteOff(60)
        XCTAssertNil(held.current)
    }

    func testHeldNotesIgnoresMissingNoteOff() {
        var held = HeldNotes()
        held.noteOn(60)
        held.noteOff(72) // 押されていないノートを離す → 無視
        XCTAssertEqual(held.current, 60)
    }

    func testHeldNotesSameNoteTwice() {
        var held = HeldNotes()
        held.noteOn(60)
        held.noteOn(60) // 同じノートを連続でオン → スタック内に 1 つだけ
        XCTAssertEqual(held.stack.count, 1)
        held.noteOff(60)
        XCTAssertNil(held.current)
    }

    func testHeldNotesReset() {
        var held = HeldNotes()
        held.noteOn(60)
        held.noteOn(64)
        held.noteOn(67)
        held.reset()
        XCTAssertNil(held.current)
        XCTAssertTrue(held.stack.isEmpty)
    }
}
```

- [ ] **Step 3: 再生成 + テスト**

```bash
mise run ios-gen
mise run ios-test
```

Expected: `MIDINoteTests` 9 件 + 既存 `MoireDSPKernelTests` 7 件 = 16 件 pass。

- [ ] **Step 4: コミット**

```bash
git add ios/Moire/MIDINote.swift ios/MoireTests/MIDINoteTests.swift
git ai-commit --context "Add MIDINote frequency helper and HeldNotes last-note priority state"
```

---

### Task 3: AudioEngine に noteOn / noteOff を追加

**Files:**
- Modify: `ios/Moire/AudioEngine.swift`

- [ ] **Step 1: `AudioEngine.swift` を以下に置き換え**

```swift
import AVFoundation
import Foundation

/// AVAudioEngine + AVAudioSourceNode + AVAudioSession の所有者 + ノート制御。
/// UI スレッド (`@MainActor`) から `start()` / `stop()` / `noteOn` / `noteOff` を呼ぶ。
@MainActor
final class AudioEngine {
    private let engine = AVAudioEngine()
    private let sampleRate: Double = 48000
    private var sourceNode: AVAudioSourceNode?
    private let kernel: MoireDSPKernel
    private var held = HeldNotes()

    var isRunning: Bool { engine.isRunning }

    /// テスト/UI が現在押下中のノートを参照するためのスナップショット。
    var currentNote: UInt8? { held.current }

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
                // -6 dB ヘッドルーム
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

    /// MIDI Note On。velocity は M3 では使わないが API 互換のため受け取る。
    func noteOn(midi: UInt8, velocity: UInt8 = 100) {
        held.noteOn(midi)
        applyHeldNotesToKernel()
    }

    /// MIDI Note Off。
    func noteOff(midi: UInt8) {
        held.noteOff(midi)
        applyHeldNotesToKernel()
    }

    /// 全ノートを停止。MIDI のオールノートオフ・パニック向け。
    func allNotesOff() {
        held.reset()
        applyHeldNotesToKernel()
    }

    private func applyHeldNotesToKernel() {
        if let note = held.current {
            kernel.setFrequency(MIDINote.frequency(forNoteNumber: note))
            kernel.setGain(1.0)
        } else {
            kernel.setGain(0.0)
        }
    }
}
```

変更点 vs. M2:
- `private var heldNotes = HeldNotes()` 相当 (`held` と命名)
- `noteOn(midi:, velocity:)` / `noteOff(midi:)` / `allNotesOff()` を追加
- 旧 `setFrequency(_:)` は削除 (UI のスライダー消滅にあわせて)
- 公開 getter `currentNote` を追加 (ContentView から「いま何が鳴っているか」を観測するため)

- [ ] **Step 2: ビルド + テスト**

```bash
mise run ios-build
mise run ios-test
```

Expected: ビルド成功、16 件のテスト pass。AudioEngine 自体には新規ユニットテストは追加しない (`@MainActor` + `AVAudioEngine` のため XCTest 構築が重い)。代わりに ContentView (Task 5) の動作確認 + Task 7 の手動検証で動きを保証する。

ビルドエラーが出る場合は ContentView.swift がまだ古い `setFrequency` を呼んでいる可能性がある。Task 5 で全面書き換えするまでの間つなぎとして、`AudioEngine` に `func setFrequency(_ hz: Double) { kernel.setFrequency(hz) }` を 1 行残してもよい (Task 5 で削除)。今回のタスクでは ContentView を更新しないので、つなぎを残す方が build を通せる。

具体的には、`AudioEngine` の末尾に以下を**一時的に**追加:

```swift
// Task 5 で ContentView から呼び出しが消えるため、その時点で削除する。
@available(*, deprecated, message: "M3 で MIDI ベースに移行。Task 5 で削除予定")
func setFrequency(_ hz: Double) {
    kernel.setFrequency(hz)
}
```

`@available(*, deprecated, ...)` を付けることで、ContentView が呼んでいる箇所が warning として認識される (ただし `SWIFT_TREAT_WARNINGS_AS_ERRORS=YES` なので、ContentView 側の slider 由来呼び出しを `@available(*, deprecated)` 警告無視する追加対応が必要)。

シンプルにするため、deprecation 警告は使わず単に一時メソッドとして残し、Task 5 で削除する形にする:

```swift
// Task 5 で ContentView 書き換えとともに削除する一時メソッド。
func setFrequency(_ hz: Double) {
    kernel.setFrequency(hz)
}
```

- [ ] **Step 3: コミット**

```bash
git add ios/Moire/AudioEngine.swift
git ai-commit --context "Add noteOn noteOff allNotesOff API to AudioEngine using HeldNotes"
```

---

### Task 4: MIDIInputManager で CoreMIDI を扱う

**Files:**
- Create: `ios/Moire/MIDIInputManager.swift`

- [ ] **Step 1: `ios/Moire/MIDIInputManager.swift` を作成**

```swift
import CoreMIDI
import Foundation

/// CoreMIDI クライアント + 入力ポートを所有し、検出された全ソースを購読する。
/// ノートメッセージを `onNoteOn` / `onNoteOff` クロージャ経由で MainActor に流す。
/// CoreMIDI のコールバックは MIDI thread 上で発火するため、クロージャ呼び出しは `Task { @MainActor in ... }` を介する。
@MainActor
final class MIDIInputManager {
    private var client: MIDIClientRef = 0
    private var inputPort: MIDIPortRef = 0
    private var connectedSources: [MIDIEndpointRef] = []

    var onNoteOn: ((UInt8, UInt8) -> Void)?
    var onNoteOff: ((UInt8) -> Void)?

    private(set) var sourceCount: Int = 0
    private(set) var lastError: String?

    func start() {
        let clientName = "Moire MIDI Client" as CFString
        var status = MIDIClientCreateWithBlock(clientName, &client) { [weak self] _ in
            // Setup notification (sources added/removed). M3 では起動時に 1 度だけスキャンするので無視。
            _ = self
        }
        guard status == noErr else {
            lastError = "MIDIClientCreate failed (\(status))"
            return
        }

        let portName = "Moire Input" as CFString
        status = MIDIInputPortCreateWithBlock(client, portName, &inputPort) { [weak self] packetList, _ in
            // MIDI thread 上で呼ばれる。NoteOn/NoteOff を抽出し、MainActor の closure に渡す。
            self?.parsePacketList(packetList)
        }
        guard status == noErr else {
            lastError = "MIDIInputPortCreate failed (\(status))"
            return
        }

        let count = MIDIGetNumberOfSources()
        sourceCount = count
        for i in 0..<count {
            let source = MIDIGetSource(i)
            let connectStatus = MIDIPortConnectSource(inputPort, source, nil)
            if connectStatus == noErr {
                connectedSources.append(source)
            }
        }
    }

    func stop() {
        for source in connectedSources {
            MIDIPortDisconnectSource(inputPort, source)
        }
        connectedSources.removeAll()
        if inputPort != 0 {
            MIDIPortDispose(inputPort)
            inputPort = 0
        }
        if client != 0 {
            MIDIClientDispose(client)
            client = 0
        }
        sourceCount = 0
    }

    nonisolated private func parsePacketList(_ packetList: UnsafePointer<MIDIPacketList>) {
        var packet = packetList.pointee.packet
        let numPackets = packetList.pointee.numPackets
        for _ in 0..<numPackets {
            withUnsafePointer(to: packet.data) { dataPtr in
                let raw = UnsafeRawPointer(dataPtr).assumingMemoryBound(to: UInt8.self)
                let length = Int(packet.length)
                var i = 0
                while i < length {
                    let status = raw[i] & 0xF0
                    if status == 0x90 && i + 2 < length {
                        let note = raw[i + 1]
                        let velocity = raw[i + 2]
                        if velocity == 0 {
                            self.dispatchNoteOff(note)
                        } else {
                            self.dispatchNoteOn(note, velocity: velocity)
                        }
                        i += 3
                    } else if status == 0x80 && i + 2 < length {
                        let note = raw[i + 1]
                        self.dispatchNoteOff(note)
                        i += 3
                    } else if status == 0xC0 || status == 0xD0 {
                        i += 2 // Program Change / Channel Aftertouch
                    } else {
                        i += 3 // 他のチャネルメッセージは 3 バイトと仮定 (M3 では受け流すだけ)
                    }
                }
            }
            packet = MIDIPacketNext(&packet).pointee
        }
    }

    nonisolated private func dispatchNoteOn(_ note: UInt8, velocity: UInt8) {
        Task { @MainActor [weak self] in
            self?.onNoteOn?(note, velocity)
        }
    }

    nonisolated private func dispatchNoteOff(_ note: UInt8) {
        Task { @MainActor [weak self] in
            self?.onNoteOff?(note)
        }
    }
}
```

設計メモ:
- `MIDIInputPortCreateWithBlock` は iOS 14 以降では deprecated 警告が出るが、iOS 17 で動作する。M3 では UMP 解析の手間を避けて legacy API を選択。後年 deprecated になったら MIDI 2.0 UMP 対応に切り替える。
- deprecated 警告を抑えるため、`MIDIInputManager.swift` 先頭に `// swiftlint:disable... 不要` (SwiftLint なし) で、もしビルドエラーになるなら `@available(iOS, deprecated: 14.0, message: ...)` を付けて呼び出し箇所を囲む。Task 7 のビルド確認で要対応。
- `nonisolated` を MIDI thread から呼ぶメソッドに付けて、MainActor 制約を外す。`Task { @MainActor in }` でメインに渡す。
- packet パースは `UnsafePointer` 周りで Swift が複雑だが、Note On/Off は最低 3 バイト固定なので素直に書ける。

- [ ] **Step 2: ビルド確認**

```bash
mise run ios-gen
mise run ios-build
```

Expected: `BUILD SUCCEEDED`。`MIDIInputPortCreateWithBlock` の deprecated 警告は `SWIFT_TREAT_WARNINGS_AS_ERRORS=YES` だとエラー扱いになる可能性が高い。出た場合は以下のいずれかで対処:

- (a) `@available(iOS, deprecated: 14.0)` を Class に付ける
- (b) `#if !DEBUG` などのプラグマで囲む (筋悪)
- (c) `MIDIInputManager.swift` の呼び出し箇所を `// FIXME(M3): MIDI 2.0 UMP に移行` コメント付きで `MIDIInputPortCreateWithBlock` を残す + ファイル冒頭に warning 抑制プラグマ

最も素直 (a) を採用: `MIDIInputManager` クラスのメソッドに対して、`MIDIInputPortCreateWithBlock` を呼ぶ 1 行のみを `#warning("M3: MIDI 1.0 legacy API, migrate to UMP in future milestone")` で取り囲み、警告を許す形にする。

Swift では deprecated API 呼び出し抑制は `@available` 属性、または `// swiftlint:disable` 系では効かない。`#warning` で人間目視向けの注意書きにする方が現実的。

ビルドが通らない場合は、`project.yml` の `SWIFT_TREAT_WARNINGS_AS_ERRORS` を `MoireDeprecatedSourceFile` (任意の build setting) でファイル単位に外すか、`MIDIInputManager.swift` だけ `-Wno-deprecated-declarations` 相当のフラグを付ける必要があるかもしれない。**まずはそのままビルドしてみて、警告が出るかどうかを確認**してから対処方針を決める。

- [ ] **Step 3: コミット**

```bash
git add ios/Moire/MIDIInputManager.swift
git ai-commit --context "Add CoreMIDI input manager that dispatches Note On Off to closures"
```

---

### Task 5: ContentView を MIDI ピアノ UI に置き換え + AudioEngine 自動起動

**Files:**
- Modify: `ios/Moire/AudioEngine.swift` (Task 3 で残した一時的な `setFrequency(_:)` を削除)
- Modify: `ios/Moire/ContentView.swift`

- [ ] **Step 1: `AudioEngine.swift` から一時メソッド `setFrequency(_:)` を削除**

Task 3 で残した:

```swift
// Task 5 で ContentView 書き換えとともに削除する一時メソッド。
func setFrequency(_ hz: Double) {
    kernel.setFrequency(hz)
}
```

を削除する。

- [ ] **Step 2: `ContentView.swift` を以下に置き換え**

```swift
import SwiftUI

struct ContentView: View {
    @State private var engine = AudioEngine()
    @State private var midiManager = MIDIInputManager()
    @State private var lastEvent: String = "待機中"
    @State private var errorMessage: String?

    private let pianoNotes: [(label: String, midi: UInt8)] = [
        ("C4", 60), ("D4", 62), ("E4", 64), ("F4", 65),
        ("G4", 67), ("A4", 69), ("B4", 71), ("C5", 72)
    ]

    var body: some View {
        VStack(spacing: 28) {
            Text("Moire")
                .font(.largeTitle)
                .bold()

            VStack(spacing: 4) {
                Text("MIDI sources: \(midiManager.sourceCount)")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                Text(lastEvent)
                    .font(.system(size: 18, weight: .medium, design: .monospaced))
            }

            HStack(spacing: 6) {
                ForEach(pianoNotes, id: \.midi) { note in
                    PianoKey(
                        label: note.label,
                        midi: note.midi,
                        onNoteOn: { midi in
                            engine.noteOn(midi: midi, velocity: 100)
                            lastEvent = "ON  \(note.label) (\(midi))"
                        },
                        onNoteOff: { midi in
                            engine.noteOff(midi: midi)
                            lastEvent = "OFF \(note.label) (\(midi))"
                        }
                    )
                }
            }
            .padding(.horizontal)

            Button("Panic (all notes off)") {
                engine.allNotesOff()
                lastEvent = "ALL OFF"
            }
            .buttonStyle(.bordered)

            if let errorMessage {
                Text(errorMessage)
                    .foregroundStyle(.red)
                    .font(.caption)
                    .multilineTextAlignment(.center)
                    .padding(.horizontal)
            }
        }
        .padding()
        .onAppear {
            do {
                try engine.start()
            } catch {
                errorMessage = "Failed to start audio: \(error.localizedDescription)"
            }
            midiManager.onNoteOn = { midi, velocity in
                engine.noteOn(midi: midi, velocity: velocity)
                lastEvent = "MIDI ON  \(midi) v\(velocity)"
            }
            midiManager.onNoteOff = { midi in
                engine.noteOff(midi: midi)
                lastEvent = "MIDI OFF \(midi)"
            }
            midiManager.start()
        }
        .onDisappear {
            midiManager.stop()
            engine.stop()
        }
    }
}

struct PianoKey: View {
    let label: String
    let midi: UInt8
    let onNoteOn: (UInt8) -> Void
    let onNoteOff: (UInt8) -> Void

    @State private var isPressed = false

    var body: some View {
        Text(label)
            .font(.system(size: 14, weight: .medium, design: .monospaced))
            .frame(width: 44, height: 120)
            .background(isPressed ? Color.accentColor : Color(.systemGray6))
            .foregroundStyle(isPressed ? .white : .primary)
            .clipShape(RoundedRectangle(cornerRadius: 8))
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { _ in
                        if !isPressed {
                            isPressed = true
                            onNoteOn(midi)
                        }
                    }
                    .onEnded { _ in
                        if isPressed {
                            isPressed = false
                            onNoteOff(midi)
                        }
                    }
            )
    }
}

#Preview {
    ContentView()
}
```

ポイント:
- `engine.start()` を `onAppear` で実行 (自動起動)。Failure 時はエラーメッセージ表示。
- `MIDIInputManager` を `onAppear` で start、`onDisappear` で stop。
- ピアノキー: タッチで `noteOn`、リリースで `noteOff`。`DragGesture(minimumDistance: 0)` で押下/離しを検出。
- ピアノキー 8 個 (C4-C5) で 1 オクターブちょっと。テスト用途には十分。
- Panic ボタンで `allNotesOff()` を呼べる (UI で何かおかしくなったら戻せる)。

- [ ] **Step 3: ビルド + テスト**

```bash
mise run ios-build
mise run ios-test
```

Expected: build success、テスト 16 件 (MoireDSPKernelTests 7 + MIDINoteTests 9) pass。

- [ ] **Step 4: コミット**

```bash
git add ios/Moire/AudioEngine.swift ios/Moire/ContentView.swift
git ai-commit --context "Replace ContentView slider with piano keys driven by MIDI and held-notes state"
```

---

### Task 6: シミュレータで Fake MIDI ボタンの動作確認 + 実 MIDI 接続手順を README に追記

**Files:**
- Modify: `README.md`

- [ ] **Step 1: シミュレータで動作確認 (耳)**

```bash
mise run ios-run
```

シミュレータが立ち上がったら:

1. ピアノキー (C4-C5) が 8 個並んで見える
2. C4 をタップ&ホールド → C4 の音 (約 261.63Hz) が鳴る
3. リリース → 音が止まる
4. C4 を押したまま E4 を押す → E4 の音に変わる (last-note priority)
5. E4 リリース → C4 に戻る
6. C4 リリース → 無音
7. 複数キーを高速で押す/離す → 期待通りに最新のキーが鳴る
8. Panic ボタン → どんな状態でも無音に戻る

すべて確認できれば手動検証成功。

- [ ] **Step 2: 実 MIDI 接続手順を README に追記**

`README.md` の `## Build & Run (iOS app)` セクションの末尾、`## Status` の前に新しいサブセクションを追加:

```markdown
### 実機での MIDI 入力 (任意)

シミュレータでは外部 USB MIDI デバイスが見えない (CoreMIDI のシミュレータ実装が限定的) ため、実機接続をしたい場合は以下のいずれか:

1. **USB MIDI キーボード + USB-C カメラアダプタ (iPad)**: iPad の USB-C ポートに USB MIDI キーボードを直挿しすると CoreMIDI から自動で見える。アプリ起動後 `MIDI sources` の数字が増えていれば接続成功。鍵盤を弾くと Moire の音が鳴る。
2. **Mac の Audio MIDI Setup で Network MIDI Session を有効化 → シミュレータ + 同じネットワーク上の iPad に流す**: macOS の Audio MIDI Setup.app で `Network` セッションを開き、有効化 + バンジョーで Bonjour 経由でデバイスを連結。iPad/シミュレータの Moire が `MIDI sources: 1+` を表示すれば接続済み。Mac 上の DAW から Network Session に出力するとアプリに届く。

接続が確立すると、シミュレータの場合も画面上の `last event` 行に `MIDI ON 60 v100` 等が出る。
```

- [ ] **Step 3: コミット**

```bash
git add README.md
git ai-commit --context "Document real MIDI hardware and Network Session setup for Moire"
```

(動作確認はコミット対象なし。手動検証を済ませてから次へ。)

---

### Task 7: README Status 行 + CHANGE.md 先頭エントリ + 最終検証

**Files:**
- Modify: `README.md`
- Modify: `CHANGE.md`

- [ ] **Step 1: `README.md` の Status セクションで M3 を `[x]` に**

該当行を:

```markdown
- [x] M3: CoreMIDI 入力 (モノフォニック + 最後のノート優先) (`docs/superpowers/plans/2026-05-17-moire-m3-coremidi-input.md`)
```

(`Hardening` 行と `M4` 行の間にあるはず。)

- [ ] **Step 2: `CHANGE.md` の先頭に M3 エントリを追加**

イントロパラグラフ直後、既存の `## Hardening (Pre-M3)` の上に挿入:

````markdown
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
````

- [ ] **Step 3: 最終検証**

```bash
mise run clean
mise run test         # DSP 9 ケース
mise run spectrum     # FFT PASS
mise run ios-build    # build
mise run ios-test     # iOS 16 ケース (Kernel 7 + MIDINote 9)
```

すべて成功。

- [ ] **Step 4: コミット**

```bash
git add README.md CHANGE.md
git ai-commit --context "Mark M3 complete in README and CHANGE.md"
```

- [ ] **Step 5: M3 コミット履歴を確認**

```bash
git --no-pager log --oneline main..HEAD
```

7-8 コミットほどが並ぶ:

- Task 1: kernel gain
- Task 2: MIDINote
- Task 3: AudioEngine noteOn/noteOff
- Task 4: MIDIInputManager
- Task 5: ContentView piano UI
- Task 6: README MIDI 接続手順
- Task 7: README Status + CHANGE.md

---

## Self-Review チェック結果

**1. Spec coverage:**
- IDEA.md §11 step 3 (CoreMIDI でノート入力): Task 4 で CoreMIDI クライアント + ポート、Task 3 で AudioEngine 連携。
- IDEA.md §5 (RT 安全性): Task 1 で `gain` を `std::atomic<float>` 化、`memory_order_relaxed` で setFrequency と同じパターン。Hardening で確立した枠組みをそのまま使う。
- ユーザ判断 1 (mono + last-note priority): Task 2 の `HeldNotes` で実装。`testHeldNotesLastNotePriority` で挙動を XCTest。
- ユーザ判断 2 (Fake MIDI ボタン + 実 MIDI ドキュメント): Task 5 でピアノキー UI、Task 6 で README 手順。
- ユーザ判断 3 (ハードゲート): Task 1 で gain を 0/1 切り替え、envelope なし。M5 で本格的な ADSR に拡張する余地を残す。
- changelog-on-merge: Task 7 で CHANGE.md 追記。

**2. Placeholder scan:** TODO/TBD/"適切なエラー処理"/"Task N と同様" を含まない。Task 3 の一時メソッド `setFrequency(_:)` は Task 5 で確実に削除するステップを明示。

**3. Type consistency:**
- `MoireDSPKernel.setGain(_:)` は Task 1 で宣言、Task 3 (AudioEngine 内部) と Task 1 のテストで同じシグネチャで呼ぶ
- `AudioEngine.noteOn(midi:velocity:)` / `noteOff(midi:)`: Task 3 で定義、Task 5 (ContentView) で `engine.noteOn(midi: 60, velocity: 100)` の形で呼ぶ
- `MIDINote.frequency(forNoteNumber:)` の戻り値は `Double`: Task 2 で定義、Task 3 (AudioEngine内部) で `kernel.setFrequency` に渡す
- `MIDIInputManager.onNoteOn` / `onNoteOff` の closure シグネチャ (`(UInt8, UInt8) -> Void` / `(UInt8) -> Void`): Task 4 で定義、Task 5 で同じシグネチャで配線

---

## Execution Handoff

Plan complete and saved to `docs/superpowers/plans/2026-05-17-moire-m3-coremidi-input.md`. Two execution options:

1. **Subagent-Driven (recommended)** — fresh subagent per task, review between tasks
2. **Inline Execution** — executing-plans, checkpoints

Which approach?
