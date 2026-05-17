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

    func testMeanIsApproximatelyZero() {
        let kernel = MoireDSPKernel(sampleRate: 48000)
        kernel.setGain(1.0)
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
        kernel.setGain(1.0)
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
        kernel.setGain(1.0)
        kernel.setFrequency(0)
        kernel.resetPhase()

        // 周波数 0 → 無音 (band-limit FFT/IFFT 丸め誤差で 1e-6 程度の非ゼロ値は許容)
        let silent = renderBlock(kernel, frames: 100)
        for s in silent {
            XCTAssertEqual(s, 0.0, accuracy: 1e-6)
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
        // num_frames=1, gain=0 (default) なので無音
        XCTAssertTrue(buf.allSatisfy { $0 == 0.0 })
    }
}
