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

    var isRunning: Bool { engine.isRunning }

    init() {
        self.kernel = MoireDSPKernel(sampleRate: 48000)
        self.kernel.setAttack(seconds: 0.005)
        self.kernel.setDecay(seconds: 0.1)
        self.kernel.setSustain(level: 0.7)
        self.kernel.setRelease(seconds: 0.2)
        self.kernel.setUnisonCount(1)
        self.kernel.setUnisonDetuneCents(0.0)
        self.kernel.setUnisonSpread(0.0)
        self.kernel.setFilterCutoff(20000.0)
        self.kernel.setFilterResonance(0.707)
        self.kernel.setFilterType(0)  // LPF
        self.kernel.setFilterDrive(0.0)
        self.kernel.setFilterEnvAttack(0.005)
        self.kernel.setFilterEnvDecay(0.1)
        self.kernel.setFilterEnvSustain(0.7)
        self.kernel.setFilterEnvRelease(0.2)
        self.kernel.setFilterEnvDepth(0.0)
        self.kernel.setLfoRate(1.0)
        self.kernel.setLfoWaveform(0)  // Sine
        self.kernel.setLfoDepth(0.0)
        self.kernel.setLfoDestination(0)  // None
        self.kernel.setOsc1Detune(0.0)
        self.kernel.setOsc2Detune(0.0)
        self.kernel.setOsc1Level(1.0)
        self.kernel.setOsc2Level(0.0)
        self.kernel.setOsc2Enabled(false)
        self.kernel.setOsc1FramePosition(0.0)
        self.kernel.setOsc2FramePosition(0.0)
    }

    func start() throws {
        guard !engine.isRunning else { return }

        let session = AVAudioSession.sharedInstance()
        try session.setCategory(.playback, mode: .default, options: [])
        try session.setActive(true)

        let format = AVAudioFormat(standardFormatWithSampleRate: sampleRate, channels: 2)!

        if sourceNode == nil {
            let node = AVAudioSourceNode(format: format) { [unowned self] _, _, frameCount, audioBufferList in
                let abl = UnsafeMutableAudioBufferListPointer(audioBufferList)
                guard abl.count >= 2,
                      let rawL = abl[0].mData,
                      let rawR = abl[1].mData else { return noErr }
                let ptrL = rawL.assumingMemoryBound(to: Float.self)
                let ptrR = rawR.assumingMemoryBound(to: Float.self)
                self.kernel.renderFrames(frameCount, intoLeft: ptrL, right: ptrR)
                // Master gain: 24 voice × 2 channel のヘッドルームを 0.25 倍で確保。
                for i in 0..<Int(frameCount) {
                    ptrL[i] *= 0.25
                    ptrR[i] *= 0.25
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
    /// ポリフォニックなボイス割り当てはカーネル (Synth) 側で行う。
    func noteOn(midi: UInt8, velocity: UInt8 = 100) {
        kernel.noteOn(midi: midi, velocity: velocity)
    }

    /// MIDI Note Off。
    func noteOff(midi: UInt8) {
        kernel.noteOff(midi: midi)
    }

    /// 全ノートを停止。MIDI のオールノートオフ・パニック向け。
    func allNotesOff() {
        kernel.allNotesOff()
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

    func setOsc1FramePosition(_ position: Double) { kernel.setOsc1FramePosition(position) }
    func setOsc2FramePosition(_ position: Double) { kernel.setOsc2FramePosition(position) }

    func setOsc1Detune(_ semitones: Double) { kernel.setOsc1Detune(semitones) }
    func setOsc2Detune(_ semitones: Double) { kernel.setOsc2Detune(semitones) }
    func setOsc1Level(_ level: Double) { kernel.setOsc1Level(level) }
    func setOsc2Level(_ level: Double) { kernel.setOsc2Level(level) }
    func setOsc2Enabled(_ enabled: Bool) { kernel.setOsc2Enabled(enabled) }
    /// 位相歪み (Phase Distortion) [-1, 1]。0 = 歪みなし。
    func setOsc1Warp(_ warp: Double) { kernel.setOsc1Warp(warp) }
    func setOsc2Warp(_ warp: Double) { kernel.setOsc2Warp(warp) }
    /// ハードシンク (kSync) [0, 1]。0 = シンクなし。
    func setOsc1Sync(_ sync: Double) { kernel.setOsc1Sync(sync) }
    func setOsc2Sync(_ sync: Double) { kernel.setOsc2Sync(sync) }

    func setOsc3Enabled(_ enabled: Bool) { kernel.setOsc3Enabled(enabled) }
    func setOsc3Detune(_ semitones: Double) { kernel.setOsc3Detune(semitones) }
    func setOsc3Level(_ level: Double) { kernel.setOsc3Level(level) }
    func setOsc3Warp(_ warp: Double) { kernel.setOsc3Warp(warp) }
    func setOsc3Sync(_ sync: Double) { kernel.setOsc3Sync(sync) }
    func setOsc3FramePosition(_ position: Double) { kernel.setOsc3FramePosition(position) }
    func setNoiseLevel(_ level: Double) { kernel.setNoiseLevel(level) }
    func setSubLevel(_ level: Double) { kernel.setSubLevel(level) }
    func setSubWaveform(_ waveform: Int) { kernel.setSubWaveform(Int32(waveform)) }
    /// オシレータ間 FM (kFM_OSC2)。osc2 → osc1 [0, 1]。0 = FM なし。
    func setFmAmount(_ amount: Double) { kernel.setFmAmount(amount) }

    /// ADSR Attack 時間 (秒)。
    func setAttack(seconds: Double) {
        kernel.setAttack(seconds: seconds)
    }

    /// ADSR Decay 時間 (秒)。
    func setDecay(seconds: Double) {
        kernel.setDecay(seconds: seconds)
    }

    /// ADSR Sustain レベル [0.0, 1.0]。
    func setSustain(level: Double) {
        kernel.setSustain(level: level)
    }

    /// ADSR Release 時間 (秒)。
    func setRelease(seconds: Double) {
        kernel.setRelease(seconds: seconds)
    }

    /// Unison ボイス数 [1, 7]。
    func setUnisonCount(_ count: Int) {
        kernel.setUnisonCount(Int32(count))
    }

    /// Unison デチューン量 (cents) [0.0, 100.0]。
    func setUnisonDetuneCents(_ cents: Double) {
        kernel.setUnisonDetuneCents(cents)
    }

    /// Unison ステレオスプレッド [0.0, 1.0]。0.0 = モノ、1.0 = 最大スプレッド。
    func setUnisonSpread(_ spread: Double) {
        kernel.setUnisonSpread(spread)
    }

    /// Filter カットオフ周波数 Hz [20, 20000]。
    func setFilterCutoff(_ hz: Double) {
        kernel.setFilterCutoff(hz)
    }

    /// Filter レゾナンス [0.5, 20]。
    func setFilterResonance(_ q: Double) {
        kernel.setFilterResonance(q)
    }

    /// Filter タイプ (0=LPF, 1=HPF, 2=BPF)。
    func setFilterType(_ type: Int) {
        kernel.setFilterType(Int32(type))
    }

    /// Filter Drive [0.0, 1.0]。フィルタ入力段の飽和 (master distortion とは独立)。
    func setFilterDrive(_ drive: Double) {
        kernel.setFilterDrive(drive)
    }

    /// Filter Envelope Attack 時間 (秒)。
    func setFilterEnvAttack(_ seconds: Double) { kernel.setFilterEnvAttack(seconds) }

    /// Filter Envelope Decay 時間 (秒)。
    func setFilterEnvDecay(_ seconds: Double) { kernel.setFilterEnvDecay(seconds) }

    /// Filter Envelope Sustain レベル [0.0, 1.0]。
    func setFilterEnvSustain(_ level: Double) { kernel.setFilterEnvSustain(level) }

    /// Filter Envelope Release 時間 (秒)。
    func setFilterEnvRelease(_ seconds: Double) { kernel.setFilterEnvRelease(seconds) }

    /// Filter Envelope Depth [-1.0, 1.0]。
    func setFilterEnvDepth(_ depth: Double) { kernel.setFilterEnvDepth(depth) }

    /// LFO レート Hz [0.01, 30.0]。
    func setLfoRate(_ hz: Double) { kernel.setLfoRate(hz) }

    /// LFO 波形 (0=Sine, 1=Tri, 2=Sqr, 3=Saw)。
    func setLfoWaveform(_ wf: Int) { kernel.setLfoWaveform(Int32(wf)) }

    /// LFO Depth [0.0, 1.0]。
    func setLfoDepth(_ depth: Double) { kernel.setLfoDepth(depth) }

    /// LFO Destination (0=None, 1=Pitch, 2=Cutoff, 3=Volume, 4=Frame)。
    func setLfoDestination(_ dest: Int) { kernel.setLfoDestination(Int32(dest)) }

    /// Distortion モード (0=None, 1=Soft, 2=Asym, 3=Hard)。
    func setDistortionMode(_ mode: Int) { kernel.setDistortionMode(Int32(mode)) }

    /// Distortion Drive [0.0, 1.0]。
    func setDistortionDrive(_ drive: Double) { kernel.setDistortionDrive(drive) }

    /// Distortion Mix [0.0, 1.0]。
    func setDistortionMix(_ mix: Double) { kernel.setDistortionMix(mix) }

    /// テンポ BPM [20, 300]。
    func setTempoBpm(_ bpm: Double) { kernel.setTempoBpm(bpm) }

    /// LFO テンポ同期 ON/OFF。
    func setLfoSyncEnabled(_ enabled: Bool) { kernel.setLfoSyncEnabled(enabled) }

    /// LFO 同期 division (0=1/1 … 10=1/4D)。
    func setLfoSyncDivision(_ division: Int) { kernel.setLfoSyncDivision(Int32(division)) }

    /// LFO polarity (0=bipolar, 1=unipolar)。
    func setLfoPolarity(_ polarity: Int) { kernel.setLfoPolarity(Int32(polarity)) }

    /// LFO カスタムカーブのプリセット (0=Down,1=Up,2=Wobble2,3=Pulse,4=Sine-ish)。波形を Custom にする。
    func setLfoCurvePreset(_ preset: Int) { kernel.setLfoCurvePreset(Int32(preset)) }

    /// LFO カスタムカーブ点列 (将来の preset save / WUB パッチ供給用に保持)。
    private(set) var lfoCurveXs: [Float] = []
    private(set) var lfoCurveYs: [Float] = []
    private(set) var lfoLoopbackEnabled: Bool = false
    private(set) var lfoLoopStartX: Float = 0.0
    private(set) var lfoLoopEndX: Float = 1.0

    func setLfoCurvePoints(_ xs: [Float], _ ys: [Float]) {
        precondition(xs.count == ys.count, "xs/ys count mismatch")
        lfoCurveXs = xs
        lfoCurveYs = ys
        guard !xs.isEmpty else { return }
        xs.withUnsafeBufferPointer { xp in
            ys.withUnsafeBufferPointer { yp in
                kernel.setLfoCurvePoints(xp.baseAddress!, ys: yp.baseAddress!, count: Int32(xs.count))
            }
        }
    }

    func setLfoLoopback(enabled: Bool, start: Float, end: Float) {
        lfoLoopbackEnabled = enabled
        lfoLoopStartX = start
        lfoLoopEndX = end
        kernel.setLfoLoopback(enabled, start: start, end: end)
    }

    // 第二 LFO (mod マトリクスの source=5)。tempo BPM は LFO1 と共有。
    func setLfo2Rate(_ hz: Double) { kernel.setLfo2Rate(hz) }
    func setLfo2Waveform(_ wf: Int) { kernel.setLfo2Waveform(Int32(wf)) }
    func setLfo2CurvePreset(_ preset: Int) { kernel.setLfo2CurvePreset(Int32(preset)) }
    func setLfo2SyncEnabled(_ enabled: Bool) { kernel.setLfo2SyncEnabled(enabled) }
    func setLfo2SyncDivision(_ division: Int) { kernel.setLfo2SyncDivision(Int32(division)) }

    /// Mod スロット (index [0,4))。source: 0=None,1=Lfo,2=Velocity。dest: 0=None,1=Pitch,2=Cutoff,3=Volume,4=Frame,5=Pan,6=Drive,7=Warp,8=Sync,9=FM。amount [-1,1]。
    func setModSlot(_ index: Int, source: Int, destination: Int, amount: Double) {
        kernel.setModSlot(Int32(index), source: Int32(source), destination: Int32(destination), amount: amount)
    }

    /// Mod スロットの polarity (index [0,4))。-1=継承, 0=bipolar, 1=unipolar。
    func setModSlotPolarity(_ index: Int, polarity: Int) {
        kernel.setModSlotPolarity(Int32(index), polarity: Int32(polarity))
    }

    var numFrames: Int { Int(kernel.numFrames) }

    /// 最新の scope スナップショットを kernel からコピーする (main thread)。
    func copyScopeSnapshot() -> ScopeSnapshot {
        let sampleCount = ScopeSnapshot.bufferSize
        var outL = [Float](repeating: 0, count: sampleCount)
        var outR = [Float](repeating: 0, count: sampleCount)
        var osc1 = [Float](repeating: 0, count: sampleCount)
        var osc2 = [Float](repeating: 0, count: sampleCount)
        let copyCount = UInt(sampleCount)

        outL.withUnsafeMutableBufferPointer { ptr in
            _ = kernel.copyScopeSamples(trace: .outL, into: ptr.baseAddress!, count: copyCount)
        }
        outR.withUnsafeMutableBufferPointer { ptr in
            _ = kernel.copyScopeSamples(trace: .outR, into: ptr.baseAddress!, count: copyCount)
        }
        osc1.withUnsafeMutableBufferPointer { ptr in
            _ = kernel.copyScopeSamples(trace: .osc1, into: ptr.baseAddress!, count: copyCount)
        }
        osc2.withUnsafeMutableBufferPointer { ptr in
            _ = kernel.copyScopeSamples(trace: .osc2, into: ptr.baseAddress!, count: copyCount)
        }

        return ScopeSnapshot(outL: outL, outR: outR, osc1: osc1, osc2: osc2)
    }
}
