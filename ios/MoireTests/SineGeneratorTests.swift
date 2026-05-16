import XCTest
@testable import Moire

final class SineGeneratorTests: XCTestCase {

    func testRMSofUnitAmplitudeSineAt440HzOver1Second() {
        var gen = SineGenerator(frequency: 440, sampleRate: 48000)
        var sumSq: Double = 0
        let n = 48000
        for _ in 0..<n {
            let s = gen.nextSample()
            sumSq += Double(s) * Double(s)
        }
        let rms = (sumSq / Double(n)).squareRoot()
        XCTAssertEqual(rms, 0.7071, accuracy: 0.001)
    }

    func testMeanIsApproximatelyZero() {
        var gen = SineGenerator(frequency: 440, sampleRate: 48000)
        var sum: Double = 0
        let n = 48000
        for _ in 0..<n {
            sum += Double(gen.nextSample())
        }
        let mean = sum / Double(n)
        XCTAssertLessThan(abs(mean), 1e-3)
    }

    func testZeroCrossingsAt440Hz() {
        var gen = SineGenerator(frequency: 440, sampleRate: 48000)
        var crossings = 0
        var prev = gen.nextSample()
        let n = 48000
        for _ in 1..<n {
            let cur = gen.nextSample()
            if (prev <= 0 && cur > 0) || (prev >= 0 && cur < 0) {
                crossings += 1
            }
            prev = cur
        }
        // 440Hz -> 約 880 ゼロクロス
        XCTAssertGreaterThanOrEqual(crossings, 878)
        XCTAssertLessThanOrEqual(crossings, 882)
    }

    func testSetFrequencyChangesOutput() {
        var gen = SineGenerator(frequency: 0, sampleRate: 48000)
        // 周波数 0 のときは無音
        for _ in 0..<100 {
            XCTAssertEqual(gen.nextSample(), 0.0)
        }
        gen.setFrequency(440, sampleRate: 48000)
        gen.resetPhase()
        // 周波数を上げたら非ゼロのサンプルが出る (4 サンプル目までには変動が見える)
        _ = gen.nextSample()
        var sawNonZero = false
        for _ in 0..<4 {
            if abs(gen.nextSample()) > 0.01 {
                sawNonZero = true
                break
            }
        }
        XCTAssertTrue(sawNonZero)
    }
}
