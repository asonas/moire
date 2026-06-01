import XCTest
@testable import Moire

final class MoireDSPKernelTests: XCTestCase {

    private func renderStereo(_ kernel: MoireDSPKernel, frames: Int) -> (left: [Float], right: [Float]) {
        var left = [Float](repeating: 0, count: frames)
        var right = [Float](repeating: 0, count: frames)
        left.withUnsafeMutableBufferPointer { lPtr in
            right.withUnsafeMutableBufferPointer { rPtr in
                kernel.renderFrames(
                    UInt32(frames),
                    intoLeft: lPtr.baseAddress!,
                    right: rPtr.baseAddress!
                )
            }
        }
        return (left, right)
    }

    private func renderBlockLeft(_ kernel: MoireDSPKernel, frames: Int) -> [Float] {
        renderStereo(kernel, frames: frames).left
    }

    private func renderBlockMid(_ kernel: MoireDSPKernel, frames: Int) -> [Float] {
        let stereo = renderStereo(kernel, frames: frames)
        return zip(stereo.left, stereo.right).map { ($0 + $1) * 0.5 }
    }

    func testNoteOnProducesNonZeroOutput() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        kernel.noteOn(midi: 69, velocity: 100)

        let samples = renderBlockLeft(kernel, frames: 1024)
        var energy: Double = 0
        for s in samples {
            energy += Double(s) * Double(s)
        }
        XCTAssertGreaterThan(energy, 0.0)
    }

    func testOsc1WarpChangesOutput() {
        func render(_ warp: Double) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setOsc1Warp(warp)
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let clean = render(0.0)
        let warped = render(0.8)
        var differs = false
        for i in 0..<min(clean.count, warped.count) where abs(clean[i] - warped[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testModMatrixOscWarpDestinationChangesOutput() {
        func render(_ routeWarp: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setLfoRate(5.0)
            kernel.setLfoPolarity(1)  // unipolar
            if routeWarp { kernel.setModSlot(0, source: 1, destination: 7, amount: 1.0) }  // Lfo -> OscWarp
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let noWarp = render(false)
        let warpMod = render(true)
        var differs = false
        for i in 0..<min(noWarp.count, warpMod.count) where abs(noWarp[i] - warpMod[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testFmAmountChangesOutput() {
        func render(_ fm: Double) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setOsc2Detune(12.0)  // osc2 を FM モジュレータに
            kernel.setFmAmount(fm)
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let clean = render(0.0)
        let fmmed = render(0.6)
        var differs = false
        for i in 0..<min(clean.count, fmmed.count) where abs(clean[i] - fmmed[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testModMatrixFmAmountDestinationChangesOutput() {
        func render(_ routeFm: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setOsc2Detune(12.0)
            kernel.setLfoRate(5.0)
            kernel.setLfoPolarity(1)  // unipolar
            if routeFm { kernel.setModSlot(0, source: 1, destination: 9, amount: 1.0) }  // Lfo -> FmAmount
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let noFm = render(false)
        let fmMod = render(true)
        var differs = false
        for i in 0..<min(noFm.count, fmMod.count) where abs(noFm[i] - fmMod[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testOsc1SyncChangesOutput() {
        func render(_ sync: Double) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setOsc1Sync(sync)
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let clean = render(0.0)
        let synced = render(0.5)
        var differs = false
        for i in 0..<min(clean.count, synced.count) where abs(clean[i] - synced[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testModMatrixOscSyncDestinationChangesOutput() {
        func render(_ routeSync: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setLfoRate(5.0)
            kernel.setLfoPolarity(1)  // unipolar
            if routeSync { kernel.setModSlot(0, source: 1, destination: 8, amount: 1.0) }  // Lfo -> OscSync
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let noSync = render(false)
        let syncMod = render(true)
        var differs = false
        for i in 0..<min(noSync.count, syncMod.count) where abs(noSync[i] - syncMod[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testDistortionChangesOutput() {
        func render(_ distort: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            if distort {
                kernel.setDistortionMode(3)  // Hard
                kernel.setDistortionDrive(1.0)
            }
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 1024)
        }
        let clean = render(false)
        let dirty = render(true)
        var differs = false
        for i in 0..<min(clean.count, dirty.count) where abs(clean[i] - dirty[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testFilterDriveChangesOutput() {
        func render(_ drive: Double) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterType(0)  // LPF
            kernel.setFilterCutoff(15000.0)
            kernel.setFilterDrive(drive)
            kernel.noteOn(midi: 69, velocity: 127)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let clean = render(0.0)
        let driven = render(1.0)
        var differs = false
        for i in 0..<min(clean.count, driven.count) where abs(clean[i] - driven[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testModMatrixFilterDriveDestinationChangesOutput() {
        func render(_ routeDrive: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterType(0)  // LPF
            kernel.setFilterCutoff(15000.0)
            kernel.setLfoRate(5.0)
            kernel.setLfoPolarity(1)  // unipolar
            if routeDrive { kernel.setModSlot(0, source: 1, destination: 6, amount: 1.0) }  // Lfo -> FilterDrive
            kernel.noteOn(midi: 69, velocity: 127)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let noDrive = render(false)
        let driveMod = render(true)
        var differs = false
        for i in 0..<min(noDrive.count, driveMod.count) where abs(noDrive[i] - driveMod[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testLfoPolarityChangesOutput() {
        func render(_ polarity: Int) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterCutoff(800.0)
            kernel.setLfoRate(5.0)
            kernel.setLfoDepth(1.0)
            kernel.setLfoDestination(2)  // Cutoff
            kernel.setLfoPolarity(Int32(polarity))
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let bipolar = render(0)
        let unipolar = render(1)
        var differs = false
        for i in 0..<min(bipolar.count, unipolar.count) where abs(bipolar[i] - unipolar[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testLfoCurvePresetChangesOutput() {
        func render(_ custom: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterCutoff(800.0)
            kernel.setLfoRate(5.0)
            kernel.setLfoDepth(1.0)
            kernel.setLfoDestination(2)  // Cutoff
            if custom { kernel.setLfoCurvePreset(2) }  // Wobble2
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let sineLfo = render(false)
        let custom = render(true)
        var differs = false
        for i in 0..<min(sineLfo.count, custom.count) where abs(sineLfo[i] - custom[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testModMatrixSecondSlotChangesOutput() {
        func render(_ addVolumeSlot: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterCutoff(800.0)
            kernel.setLfoRate(5.0)
            kernel.setModSlot(0, source: 1, destination: 2, amount: 0.7)  // Lfo -> Cutoff
            if addVolumeSlot { kernel.setModSlot(1, source: 1, destination: 3, amount: 0.8) }  // Lfo -> Volume
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let cutoffOnly = render(false)
        let cutoffPlusVol = render(true)
        var differs = false
        for i in 0..<min(cutoffOnly.count, cutoffPlusVol.count) where abs(cutoffOnly[i] - cutoffPlusVol[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testModSlotPolarityChangesOutput() {
        // グローバル polarity を bipolar 固定にしたまま、スロット polarity を bipolar/unipolar で
        // 切り替えると出力が変わる (= 接続ごとの polarity がブリッジ越しに効く)。
        func render(_ slotPolarity: Int) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterCutoff(800.0)
            kernel.setLfoRate(5.0)
            kernel.setLfoPolarity(0)  // グローバル bipolar
            kernel.setModSlot(0, source: 1, destination: 2, amount: 0.7)  // Lfo -> Cutoff
            kernel.setModSlotPolarity(0, polarity: Int32(slotPolarity))
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 2048)
        }
        let bipolar = render(0)
        let unipolar = render(1)
        var differs = false
        for i in 0..<min(bipolar.count, unipolar.count) where abs(bipolar[i] - unipolar[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testModSlotVelocitySourceChangesOutputWithVelocity() {
        // source=Velocity(2) を Cutoff へ繋ぐと、noteOn の velocity 差で出力が変わる。
        func render(_ velocity: Int) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterType(0)  // LPF
            kernel.setFilterCutoff(400.0)
            kernel.setAttack(seconds: 0.002)
            kernel.setSustain(level: 1.0)
            kernel.setModSlot(0, source: 2, destination: 2, amount: 1.0)  // Velocity -> Cutoff
            kernel.setModSlotPolarity(0, polarity: 1)  // unipolar
            kernel.noteOn(midi: 48, velocity: UInt8(velocity))
            return renderBlockLeft(kernel, frames: 4096)
        }
        let soft = render(30)
        let hard = render(120)
        var meanAbsDiff = 0.0
        for i in 0..<min(soft.count, hard.count) {
            meanAbsDiff += Double(abs(soft[i] - hard[i]))
        }
        meanAbsDiff /= Double(soft.count)
        XCTAssertGreaterThan(meanAbsDiff, 0.01)
    }

    func testModSlotLfo2SourceChangesOutput() {
        // LFO2 (source=5) を別レートで Cutoff へ繋ぐと、繋がない場合と出力が変わる。
        func render(_ routeLfo2: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterType(0)
            kernel.setFilterCutoff(800.0)
            kernel.setLfo2Rate(7.0)
            if routeLfo2 { kernel.setModSlot(0, source: 5, destination: 2, amount: 0.7) }  // LFO2 -> Cutoff
            kernel.setModSlotPolarity(0, polarity: 1)
            kernel.noteOn(midi: 69, velocity: 100)
            return renderBlockLeft(kernel, frames: 4096)
        }
        let noRoute = render(false)
        let routed = render(true)
        var differs = false
        for i in 0..<min(noRoute.count, routed.count) where abs(noRoute[i] - routed[i]) > 1e-4 {
            differs = true
            break
        }
        XCTAssertTrue(differs)
    }

    func testModSlotEnvelopeSourceChangesOutput() {
        // AmpEnv (source=3) を Cutoff へ繋ぐか否かで出力が変わる (エンベロープ設定は固定)。
        func render(_ routeEnv: Bool) -> [Float] {
            let kernel = MoireDSPKernel(sampleRate: 48000)
            kernel.setGain(1.0)
            kernel.setFilterType(0)
            kernel.setFilterCutoff(400.0)
            kernel.setAttack(seconds: 0.001)
            kernel.setDecay(seconds: 0.15)
            kernel.setSustain(level: 0.3)
            if routeEnv { kernel.setModSlot(0, source: 3, destination: 2, amount: 1.0) }  // AmpEnv -> Cutoff
            kernel.setModSlotPolarity(0, polarity: 1)
            kernel.noteOn(midi: 48, velocity: 100)
            return renderBlockLeft(kernel, frames: 8192)
        }
        let noRoute = render(false)
        let routed = render(true)
        var meanAbsDiff = 0.0
        for i in 0..<min(noRoute.count, routed.count) {
            meanAbsDiff += Double(abs(noRoute[i] - routed[i]))
        }
        meanAbsDiff /= Double(noRoute.count)
        XCTAssertGreaterThan(meanAbsDiff, 0.01)
    }

    func testNoteOffStopsOutput() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        // Release を極小にして noteOff 直後に無音となるよう envelope を短くする。
        kernel.setAttack(seconds: 0.0001)
        kernel.setDecay(seconds: 0.0001)
        kernel.setSustain(level: 1.0)
        kernel.setRelease(seconds: 0.0001)
        kernel.noteOn(midi: 69, velocity: 100)
        kernel.noteOff(midi: 69)

        let samples = renderBlockLeft(kernel, frames: 1024)
        // Release 完了後の末尾 512 sample が完全に 0 であることを確認。
        for i in 512..<1024 {
            XCTAssertEqual(samples[i], 0.0, accuracy: 1e-6)
        }
    }

    func testPolyphonicMultiNote() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        // Envelope attack/decay を短く sustain=1.0 にして、3 voice 合算の瞬間ピークが
        // 単一 voice 振幅 1.0 を超える状態を確実に作る。
        kernel.setAttack(seconds: 0.0001)
        kernel.setDecay(seconds: 0.0001)
        kernel.setSustain(level: 1.0)
        kernel.setRelease(seconds: 0.0001)
        kernel.noteOn(midi: 60, velocity: 100)
        kernel.noteOn(midi: 64, velocity: 100)
        kernel.noteOn(midi: 67, velocity: 100)

        let stereo = renderStereo(kernel, frames: 2048)
        var peak: Float = 0
        for i in 0..<2048 {
            let mid = (stereo.left[i] + stereo.right[i]) * 0.5
            peak = max(peak, abs(mid))
        }
        // 3 ボイス同時。ステレオ pan 後でも合算ピークは単一ボイス付近を超える。
        XCTAssertGreaterThan(peak, 0.9)
    }

    func testAllNotesOff() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        // Release を極小にして allNotesOff 直後に無音となるよう envelope を短くする。
        kernel.setAttack(seconds: 0.0001)
        kernel.setDecay(seconds: 0.0001)
        kernel.setSustain(level: 1.0)
        kernel.setRelease(seconds: 0.0001)
        kernel.noteOn(midi: 60, velocity: 100)
        kernel.noteOn(midi: 64, velocity: 100)
        kernel.allNotesOff()

        let samples = renderBlockLeft(kernel, frames: 1024)
        // Release 完了後の末尾 512 sample が完全に 0 であることを確認。
        for i in 512..<1024 {
            XCTAssertEqual(samples[i], 0.0, accuracy: 1e-6)
        }
    }

    func testGainZeroProducesSilenceEvenWithNoteOn() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(0.0)
        kernel.noteOn(midi: 69, velocity: 100)
        let samples = renderBlockLeft(kernel, frames: 480)
        for s in samples {
            XCTAssertEqual(s, 0.0)
        }
    }

    func testLoadWavetableFromMissingFileReturnsFalse() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        let ok = kernel.loadWavetable(fromFile: "/nonexistent/path/foo.wav")
        XCTAssertFalse(ok)
    }

    func testNumFramesIsOneAfterInit() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        XCTAssertEqual(kernel.numFrames, 1)
    }

    func testSetOsc1FramePositionDoesNotCrashOnSingleFrameKernel() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setOsc1FramePosition(0.0)
        kernel.setOsc1FramePosition(7.5)  // out of range の clamp 動作テスト
        let buf = renderBlockLeft(kernel, frames: 64)
        XCTAssertTrue(buf.allSatisfy { $0 == 0.0 })
    }

    func testNoteOn69ProducesAudibleSineRMSOver1Second() {
        // MIDI 69 = A4 = 440 Hz。ステレオ pan + mipmap 経路でも sustain 中は十分なエネルギーがある。
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        kernel.setAttack(seconds: 0.0001)
        kernel.setDecay(seconds: 0.0001)
        kernel.setSustain(level: 1.0)
        kernel.setRelease(seconds: 0.0001)
        kernel.noteOn(midi: 69, velocity: 100)

        let buf = renderBlockMid(kernel, frames: 48000)
        let sumSq = buf.reduce(0.0) { $0 + Double($1) * Double($1) }
        let rms = (sumSq / Double(buf.count)).squareRoot()
        XCTAssertGreaterThan(rms, 0.35)
        XCTAssertLessThan(rms, 0.85)
    }

    func testGainHalfHalvesAmplitudeSampleBySample() {
        // gain は Synth 出力に対するポストスカラー乗算。Synth/mipmap 経路がどうであれ
        // 同一 noteOn 状態で gain=1.0 と gain=0.5 のサンプルは正確に 1:0.5 になる。
        let kFull = MoireDSPKernel(sampleRate: 48000)
        kFull.setGain(1.0)
        // 両 kernel で同じ envelope (極短 A/D/R, sustain=1.0) を設定し、
        // 1024 sample 全域で sustain level 1.0 となるようにする。
        kFull.setAttack(seconds: 0.0001)
        kFull.setDecay(seconds: 0.0001)
        kFull.setSustain(level: 1.0)
        kFull.setRelease(seconds: 0.0001)
        kFull.noteOn(midi: 69, velocity: 100)
        let full = renderBlockLeft(kFull, frames: 1024)

        let kHalf = MoireDSPKernel(sampleRate: 48000)
        kHalf.setGain(0.5)
        kHalf.setAttack(seconds: 0.0001)
        kHalf.setDecay(seconds: 0.0001)
        kHalf.setSustain(level: 1.0)
        kHalf.setRelease(seconds: 0.0001)
        kHalf.noteOn(midi: 69, velocity: 100)
        let half = renderBlockLeft(kHalf, frames: 1024)

        for i in 0..<1024 {
            XCTAssertEqual(half[i], 0.5 * full[i], accuracy: 1e-6)
        }
    }

    func testReleaseFadesOutGradually() {
        // Release 50ms (= 2400 sample @ 48kHz) を指定し、noteOff 後しばらくは音が残り、
        // release 完了後は完全に 0 になることを確認する。
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        kernel.setAttack(seconds: 0.001)
        kernel.setDecay(seconds: 0.001)
        kernel.setSustain(level: 1.0)
        kernel.setRelease(seconds: 0.05)
        kernel.noteOn(midi: 69, velocity: 100)

        _ = renderBlockLeft(kernel, frames: 512)
        kernel.noteOff(midi: 69)

        let mid = renderBlockLeft(kernel, frames: 1024)
        let midPeak = mid.reduce(Float(0)) { max($0, abs($1)) }
        XCTAssertGreaterThan(midPeak, 0.01)  // release 中はまだ鳴っている

        let tail = renderBlockLeft(kernel, frames: 3000)
        // tail 末尾 512 sample は完全 0 (release 完了後)。
        for i in 2488..<3000 {
            XCTAssertEqual(tail[i], 0.0, accuracy: 1e-6)
        }
    }

    func testScopeOsc1TraceNonZeroAfterNoteOn() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setAttack(seconds: 0.0001)
        kernel.setRelease(seconds: 1.0)
        kernel.noteOn(midi: 69, velocity: 100)
        _ = renderBlockLeft(kernel, frames: 1024)

        let n: UInt = 512
        var osc1 = [Float](repeating: 0, count: Int(n))
        osc1.withUnsafeMutableBufferPointer { ptr in
            let copied = kernel.copyScopeSamples(trace: .osc1, into: ptr.baseAddress!, count: n)
            XCTAssertEqual(copied, n)
        }
        let peak = osc1.reduce(Float(0)) { max($0, abs($1)) }
        XCTAssertGreaterThan(peak, 0.01)
    }
}
