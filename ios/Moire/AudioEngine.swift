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
