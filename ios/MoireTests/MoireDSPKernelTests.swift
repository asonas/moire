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
}
