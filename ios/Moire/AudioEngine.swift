import AVFoundation
import Foundation

/// AVAudioEngine + AVAudioSourceNode + AVAudioSession の所有者。
/// UI スレッド (`@MainActor`) から `start()` / `stop()` を呼ぶ。
/// SourceNode のレンダリングコールバックは AudioUnit のレンダリングスレッド上で走る。
@MainActor
final class AudioEngine {
    private let engine = AVAudioEngine()
    private let sampleRate: Double = 48000
    private var sourceNode: AVAudioSourceNode?
    /// `generator` は SourceNode コールバック (非 MainActor スレッド) から
    /// 排他的に読み書きされる。MainActor からは start/stop 経由でしか触らない。
    private var generator = SineGenerator(frequency: 440, sampleRate: 48000)

    var isRunning: Bool { engine.isRunning }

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
                for frame in 0..<Int(frameCount) {
                    ptr[frame] = self.generator.nextSample() * 0.5  // -6 dB ヘッドルーム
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
        generator.setFrequency(hz, sampleRate: sampleRate)
    }
}
