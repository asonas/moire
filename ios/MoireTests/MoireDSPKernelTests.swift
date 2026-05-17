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

    func testNoteOnProducesNonZeroOutput() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        kernel.noteOn(midi: 69, velocity: 100)

        let samples = renderBlock(kernel, frames: 1024)
        var energy: Double = 0
        for s in samples {
            energy += Double(s) * Double(s)
        }
        XCTAssertGreaterThan(energy, 0.0)
    }

    func testNoteOffStopsOutput() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        kernel.noteOn(midi: 69, velocity: 100)
        kernel.noteOff(midi: 69)

        let samples = renderBlock(kernel, frames: 256)
        for s in samples {
            XCTAssertEqual(s, 0.0, accuracy: 1e-6)
        }
    }

    func testPolyphonicMultiNote() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        kernel.noteOn(midi: 60, velocity: 100)
        kernel.noteOn(midi: 64, velocity: 100)
        kernel.noteOn(midi: 67, velocity: 100)

        let samples = renderBlock(kernel, frames: 2048)
        var peak: Float = 0
        for s in samples {
            peak = max(peak, abs(s))
        }
        // 3 ボイスが同時に鳴れば、瞬間ピークは単一ボイス (1.0) を超える瞬間が発生する。
        XCTAssertGreaterThan(peak, 1.0)
    }

    func testAllNotesOff() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        kernel.noteOn(midi: 60, velocity: 100)
        kernel.noteOn(midi: 64, velocity: 100)
        kernel.allNotesOff()

        let samples = renderBlock(kernel, frames: 256)
        for s in samples {
            XCTAssertEqual(s, 0.0, accuracy: 1e-6)
        }
    }

    func testGainZeroProducesSilenceEvenWithNoteOn() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(0.0)
        kernel.noteOn(midi: 69, velocity: 100)
        let samples = renderBlock(kernel, frames: 480)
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

    func testSetFramePositionDoesNotCrashOnSingleFrameKernel() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setFramePosition(0.0)
        kernel.setFramePosition(7.5)  // out of range の clamp 動作テスト
        var buf = [Float](repeating: 0, count: 64)
        buf.withUnsafeMutableBufferPointer { ptr in
            kernel.renderFrames(UInt32(ptr.count), into: ptr.baseAddress!)
        }
        // ノート未発音なので無音
        XCTAssertTrue(buf.allSatisfy { $0 == 0.0 })
    }

    func testNoteOn69ProducesUnitAmplitudeSineRMSOver1Second() {
        // MIDI 69 = A4 = 440 Hz. WavetableVoice の mipmap 経由でも 1e-3 オーダーで
        // 単位振幅サインの RMS = 1/√2 ≈ 0.7071 を保つことを確認する。
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
        kernel.noteOn(midi: 69, velocity: 100)

        var buf = [Float](repeating: 0, count: 48000)
        buf.withUnsafeMutableBufferPointer { ptr in
            kernel.renderFrames(48000, into: ptr.baseAddress!)
        }
        let sumSq = buf.reduce(0.0) { $0 + Double($1) * Double($1) }
        let rms = (sumSq / Double(buf.count)).squareRoot()
        XCTAssertEqual(rms, 0.7071, accuracy: 5e-3)
    }

    func testGainHalfHalvesAmplitudeSampleBySample() {
        // gain は Synth 出力に対するポストスカラー乗算。Synth/mipmap 経路がどうであれ
        // 同一 noteOn 状態で gain=1.0 と gain=0.5 のサンプルは正確に 1:0.5 になる。
        let kFull = MoireDSPKernel(sampleRate: 48000)
        kFull.setGain(1.0)
        kFull.noteOn(midi: 69, velocity: 100)
        var full = [Float](repeating: 0, count: 1024)
        full.withUnsafeMutableBufferPointer { ptr in
            kFull.renderFrames(1024, into: ptr.baseAddress!)
        }

        let kHalf = MoireDSPKernel(sampleRate: 48000)
        kHalf.setGain(0.5)
        kHalf.noteOn(midi: 69, velocity: 100)
        var half = [Float](repeating: 0, count: 1024)
        half.withUnsafeMutableBufferPointer { ptr in
            kHalf.renderFrames(1024, into: ptr.baseAddress!)
        }

        for i in 0..<1024 {
            XCTAssertEqual(half[i], 0.5 * full[i], accuracy: 1e-6)
        }
    }
}
