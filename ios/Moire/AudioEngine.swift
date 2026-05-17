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

    /// Bundle に同梱された wavetable .wav をロードする。失敗時は false。
    /// `named` は拡張子なしのファイル名 (例: "sine_to_saw")。
    @discardableResult
    func loadWavetable(named name: String) -> Bool {
        guard let url = Bundle.main.url(
                forResource: name,
                withExtension: "wav",
                subdirectory: "wavetables")
        else { return false }
        return kernel.loadWavetable(fromFile: url.path)
    }

    /// Frame Position [0.0, numFrames - 1]。範囲外は clamp。
    func setFramePosition(_ position: Double) {
        kernel.setFramePosition(position)
    }

    var numFrames: Int { Int(kernel.numFrames) }

    // NOTE: temporary last-note-priority mono routing for Task 5.
    // Task 6 will replace this with proper noteOn/noteOff event diffing for true polyphony.
    private func applyHeldNotesToKernel() {
        kernel.allNotesOff()
        if let note = held.current {
            kernel.noteOn(midi: note, velocity: 100)
            kernel.setGain(1.0)
        } else {
            kernel.setGain(0.0)
        }
    }
}
