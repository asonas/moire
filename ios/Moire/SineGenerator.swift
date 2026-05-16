import Foundation

/// 単一周波数のサイン波サンプルを 1 サンプルずつ生成する。
/// `AVFoundation` 非依存。テスト可能。M2 で C++ DSP コア呼び出しに置き換える前提のアダプタ層。
struct SineGenerator {
    private var phase: Double = 0
    private var phaseIncrement: Double

    init(frequency: Double, sampleRate: Double) {
        precondition(sampleRate > 0, "sampleRate must be positive")
        self.phaseIncrement = max(0, frequency) / sampleRate
    }

    mutating func setFrequency(_ frequency: Double, sampleRate: Double) {
        precondition(sampleRate > 0, "sampleRate must be positive")
        self.phaseIncrement = max(0, frequency) / sampleRate
    }

    mutating func resetPhase() {
        phase = 0
    }

    mutating func nextSample() -> Float {
        let s = Float(sin(2 * .pi * phase))
        phase += phaseIncrement
        if phase >= 1.0 {
            phase -= 1.0
        }
        return s
    }
}
