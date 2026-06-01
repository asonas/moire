import SwiftUI

struct ContentView: View {
    @State private var engine = AudioEngine()
    @State private var midiManager = MIDIInputManager()
    @State private var lastEvent: String = "待機中"
    @State private var errorMessage: String?
    @State private var selectedWavetable: String = "(internal sine)"
    @State private var osc1FramePosition: Double = 0.0
    @State private var osc2FramePosition: Double = 0.0
    @State private var osc1Detune: Double = 0.0
    @State private var osc2Detune: Double = 0.0
    @State private var osc1Level: Double = 1.0
    @State private var osc2Level: Double = 0.0
    @State private var osc2Enabled: Bool = false
    @State private var osc1Warp: Double = 0.0
    @State private var osc2Warp: Double = 0.0
    @State private var osc1Sync: Double = 0.0
    @State private var osc2Sync: Double = 0.0
    @State private var fmAmount: Double = 0.0
    @State private var osc3Enabled: Bool = false
    @State private var osc3Detune: Double = 0.0
    @State private var osc3Level: Double = 0.0
    @State private var osc3FramePosition: Double = 0.0
    @State private var osc3Warp: Double = 0.0
    @State private var osc3Sync: Double = 0.0
    @State private var noiseLevel: Double = 0.0
    @State private var subLevel: Double = 0.0
    @State private var subWaveform: Int = 0
    @State private var frameMax: Double = 0.0
    @State private var attack: Double = 0.005
    @State private var decay: Double = 0.1
    @State private var sustain: Double = 0.7
    @State private var release: Double = 0.2
    @State private var unisonCount: Int = 1
    @State private var unisonDetune: Double = 0.0
    @State private var unisonSpread: Double = 0.0
    @State private var filterCutoff: Double = 20000.0
    @State private var filterResonance: Double = 0.707
    @State private var filterType: Int = 0
    @State private var filterEnvAttack: Double = 0.005
    @State private var filterEnvDecay: Double = 0.1
    @State private var filterEnvSustain: Double = 0.7
    @State private var filterEnvRelease: Double = 0.2
    @State private var filterEnvDepth: Double = 0.0
    @State private var filterDrive: Double = 0.0
    @State private var lfoRate: Double = 1.0
    @State private var lfoWaveform: Int = 0
    @State private var lfoDepth: Double = 0.0
    @State private var lfoDestination: Int = 0
    @State private var lfoSyncEnabled: Bool = false
    @State private var lfoSyncDivision: Int = 2  // 1/4
    @State private var lfoPolarity: Int = 0  // bipolar
    @State private var lfoCurvePreset: Int = 2  // Wobble2
    @State private var lfoCurveModel = CurveEditorModel(
        points: [CurvePoint(x: 0, y: 1), CurvePoint(x: 0.25, y: 0),
                 CurvePoint(x: 0.5, y: 1), CurvePoint(x: 0.75, y: 0),
                 CurvePoint(x: 1, y: 1)])
    @State private var lfo2Rate: Double = 1.0
    @State private var lfo2Waveform: Int = 0  // Sine
    @State private var lfo2SyncEnabled: Bool = false
    @State private var lfo2SyncDivision: Int = 2  // 1/4
    // mod マトリクス 8 スロット。source: 0=None,1=LFO1,2=Velocity,3=AmpEnv,4=FilterEnv,5=LFO2
    @State private var modSource: [Int] = Array(repeating: 1, count: 8)
    @State private var modDest: [Int] = Array(repeating: 0, count: 8)      // 0=None,1=Pitch,2=Cutoff...
    @State private var modAmount: [Double] = Array(repeating: 0, count: 8)  // [-1,1]
    @State private var modPolarity: [Int] = Array(repeating: -1, count: 8)  // -1=継承,0=bipolar,1=unipolar
    @State private var tempoBpm: Double = 120.0
    @State private var distortionMode: Int = 0
    @State private var distortionDrive: Double = 0.0
    @State private var distortionMix: Double = 1.0
    @State private var baseOctave: Int = 4
    @State private var heldKeys: [Character: UInt8] = [:]
    @State private var isSettingsPresented = false

    private let pianoNotes: [(label: String, midi: UInt8)] = [
        ("C4", 60), ("D4", 62), ("E4", 64), ("F4", 65),
        ("G4", 67), ("A4", 69), ("B4", 71), ("C5", 72)
    ]

    private let wavetablePresets: [String] = [
        "(internal sine)",
        "sine_to_saw",
        "saw_to_square",
        "thick_bass",
        "sub_bass",
        "growl_bass"
    ]

    var body: some View {
        ZStack {
            LinearGradient(
                colors: [Color(.systemBackground), Color(.secondarySystemBackground)],
                startPoint: .topLeading,
                endPoint: .bottomTrailing
            )
            .ignoresSafeArea()

            VStack(spacing: 6) {
                SynthPanel(
                    engine: engine,
                    midiSummary: midiSummary,
                    lastEvent: lastEvent,
                    isRunning: engine.isRunning,
                    showOsc2: osc2Enabled,
                    onPlay: toggleAudio,
                    onPanic: panic,
                    onSettings: { isSettingsPresented = true },
                    onLoadWub: applyWubPreset,
                    onWavetableChange: applyWavetable,
                    selectedWavetable: $selectedWavetable,
                    wavetablePresets: wavetablePresets,
                    osc1FramePosition: $osc1FramePosition,
                    osc2FramePosition: $osc2FramePosition,
                    osc1Detune: $osc1Detune,
                    osc2Detune: $osc2Detune,
                    osc1Level: $osc1Level,
                    osc2Level: $osc2Level,
                    osc2Enabled: $osc2Enabled,
                    osc1Warp: $osc1Warp,
                    osc2Warp: $osc2Warp,
                    osc1Sync: $osc1Sync,
                    osc2Sync: $osc2Sync,
                    fmAmount: $fmAmount,
                    osc3Enabled: $osc3Enabled,
                    osc3Detune: $osc3Detune,
                    osc3Level: $osc3Level,
                    osc3FramePosition: $osc3FramePosition,
                    osc3Warp: $osc3Warp,
                    osc3Sync: $osc3Sync,
                    noiseLevel: $noiseLevel,
                    subLevel: $subLevel,
                    subWaveform: $subWaveform,
                    frameMax: frameMax,
                    attack: $attack,
                    decay: $decay,
                    sustain: $sustain,
                    release: $release,
                    filterCutoff: $filterCutoff,
                    filterResonance: $filterResonance,
                    filterType: $filterType,
                    filterEnvAttack: $filterEnvAttack,
                    filterEnvDecay: $filterEnvDecay,
                    filterEnvSustain: $filterEnvSustain,
                    filterEnvRelease: $filterEnvRelease,
                    filterEnvDepth: $filterEnvDepth,
                    filterDrive: $filterDrive,
                    lfoRate: $lfoRate,
                    lfoWaveform: $lfoWaveform,
                    lfoDepth: $lfoDepth,
                    lfoDestination: $lfoDestination,
                    lfoSyncEnabled: $lfoSyncEnabled,
                    lfoSyncDivision: $lfoSyncDivision,
                    lfoPolarity: $lfoPolarity,
                    lfoCurvePreset: $lfoCurvePreset,
                    lfoCurveModel: $lfoCurveModel,
                    lfo2Rate: $lfo2Rate,
                    lfo2Waveform: $lfo2Waveform,
                    lfo2SyncEnabled: $lfo2SyncEnabled,
                    lfo2SyncDivision: $lfo2SyncDivision,
                    modSource: $modSource,
                    modDest: $modDest,
                    modAmount: $modAmount,
                    modPolarity: $modPolarity,
                    tempoBpm: $tempoBpm,
                    unisonCount: $unisonCount,
                    unisonDetune: $unisonDetune,
                    unisonSpread: $unisonSpread,
                    distortionMode: $distortionMode,
                    distortionDrive: $distortionDrive,
                    distortionMix: $distortionMix
                )
                .frame(maxHeight: .infinity)

                performanceStrip
                    .frame(height: 58)

                if let errorMessage {
                    Text(errorMessage)
                        .foregroundStyle(.red)
                        .font(.caption)
                        .lineLimit(2)
                }
            }
            .padding(10)
        }
        .background(
            HardwareKeyboardCapture(
                onKeyDown: { handleKeyDown($0) },
                onKeyUp: { handleKeyUp($0) }
            )
            .frame(width: 0, height: 0)
            .allowsHitTesting(false)
        )
        .sheet(isPresented: $isSettingsPresented) {
            SettingsView(
                midiManager: midiManager,
                isRunning: engine.isRunning,
                lastEvent: lastEvent,
                baseOctave: $baseOctave,
                onPanic: panic
            )
        }
        .onAppear(perform: startApp)
        .onDisappear {
            midiManager.stop()
            engine.stop()
        }
    }

    private var midiSummary: String {
        if midiManager.sourceNames.isEmpty {
            return "MIDI: no devices"
        }
        return "MIDI: \(midiManager.sourceNames.joined(separator: ", "))"
    }

    private var performanceStrip: some View {
        HStack(spacing: 10) {
            Text("C\(baseOctave)")
                .font(.caption.monospaced())
                .foregroundStyle(.secondary)
                .frame(width: 36)

            HStack(spacing: 5) {
                ForEach(pianoNotes, id: \.midi) { note in
                    PianoKey(
                        label: note.label,
                        midi: note.midi,
                        onNoteOn: { midi in
                            engine.noteOn(midi: midi, velocity: 100)
                            lastEvent = "ON  \(note.label) (\(midi))"
                        },
                        onNoteOff: { midi in
                            engine.noteOff(midi: midi)
                            lastEvent = "OFF \(note.label) (\(midi))"
                        }
                    )
                }
            }

            Text(lastEvent)
                .font(.caption2.monospaced())
                .lineLimit(1)

            Spacer(minLength: 6)

            Text("a s d f g h j k / z x")
                .font(.caption2.monospaced())
                .foregroundStyle(.secondary)
                .lineLimit(1)
        }
        .padding(.horizontal, 8)
        .padding(.vertical, 5)
        .background(Color(.secondarySystemBackground).opacity(0.86))
        .clipShape(RoundedRectangle(cornerRadius: 13))
    }

    private func startApp() {
        do {
            try engine.start()
        } catch {
            errorMessage = "Failed to start audio: \(error.localizedDescription)"
        }
        midiManager.onNoteOn = { midi, velocity in
            engine.noteOn(midi: midi, velocity: velocity)
            lastEvent = "MIDI ON  \(midi) v\(velocity)"
        }
        midiManager.onNoteOff = { midi in
            engine.noteOff(midi: midi)
            lastEvent = "MIDI OFF \(midi)"
        }
        midiManager.start()
        applyWavetable(selectedWavetable)
    }

    private func toggleAudio() {
        if engine.isRunning {
            engine.stop()
            lastEvent = "STOP"
            return
        }
        do {
            try engine.start()
            lastEvent = "START"
        } catch {
            errorMessage = "Failed to start audio: \(error.localizedDescription)"
        }
    }

    private func panic() {
        engine.allNotesOff()
        releaseAllHeldKeys()
        lastEvent = "ALL OFF"
    }

    private func handleKeyDown(_ characters: String) {
        guard let raw = characters.lowercased().first else { return }

        if raw == "z" {
            releaseAllHeldKeys()
            baseOctave = max(-1, baseOctave - 1)
            lastEvent = "Octave: C\(baseOctave)"
            return
        }
        if raw == "x" {
            releaseAllHeldKeys()
            baseOctave = min(9, baseOctave + 1)
            lastEvent = "Octave: C\(baseOctave)"
            return
        }
        guard heldKeys[raw] == nil,
              let midi = QwertyKeyboardMap.midiNote(forKey: raw, baseOctave: baseOctave)
        else {
            return
        }
        heldKeys[raw] = midi
        engine.noteOn(midi: midi, velocity: 100)
        lastEvent = "KEY ON  \(raw) → \(midi)"
    }

    private func handleKeyUp(_ characters: String) {
        guard let raw = characters.lowercased().first else { return }
        guard let midi = heldKeys.removeValue(forKey: raw) else { return }
        engine.noteOff(midi: midi)
        lastEvent = "KEY OFF \(raw) → \(midi)"
    }

    private func releaseAllHeldKeys() {
        for (_, midi) in heldKeys {
            engine.noteOff(midi: midi)
        }
        heldKeys.removeAll()
    }

    /// Serum "WUB_Emerge Bass" を範とした moire 版ワブルベースのパッチを適用する。
    /// 太い wavetable + テンポ同期カスタムカーブ LFO による cutoff 開閉 + ディストーション。
    private func applyWubPreset() {
        // 太いベース wavetable + 1 オクターブ下げてサブ寄りに。
        selectedWavetable = "thick_bass"
        applyWavetable("thick_bass")
        osc1Detune = -12.0
        engine.setOsc1Detune(-12.0)
        osc2Enabled = false
        engine.setOsc2Enabled(false)
        // 位相歪みで倍音を足す土台。LFO でさらに揺らす (下の mod スロット 1)。
        osc1Warp = 0.3
        engine.setOsc1Warp(0.3)
        // ハードシンクで倍音をさらに足し、LFO でスイープさせる (下の mod スロット 2)。
        osc1Sync = 0.2
        engine.setOsc1Sync(0.2)
        // osc2 を 1 オクターブ上の FM モジュレータにする (osc2 自体は鳴らさず FM ソースのみ)。
        // 控えめに掛けつつ LFO でスイープ (下の mod スロット 3)。
        osc2Detune = 12.0
        engine.setOsc2Detune(12.0)
        fmAmount = 0.15
        engine.setFmAmount(0.15)

        // 立ち上がりの速いサステイン系エンベロープ。
        attack = 0.002; decay = 0.08; sustain = 0.85; release = 0.12
        engine.setAttack(seconds: 0.002); engine.setDecay(seconds: 0.08)
        engine.setSustain(level: 0.85); engine.setRelease(seconds: 0.12)

        // ローパス + やや高めのレゾナンスで開閉を目立たせる。フィルタ自体にも軽くドライブを掛ける。
        filterType = 0; filterCutoff = 500.0; filterResonance = 5.0; filterEnvDepth = 0.0
        filterDrive = 0.4
        engine.setFilterType(0); engine.setFilterCutoff(500.0)
        engine.setFilterResonance(5.0); engine.setFilterEnvDepth(0.0)
        engine.setFilterDrive(0.4)

        // ワブルの核: テンポ同期カスタムカーブ LFO → cutoff。原音に倣い cutoff は
        // bipolar で基準から上下に振らす (接続ごとの polarity)。振り幅が過大にならないよう
        // depth はやや控えめにする。
        tempoBpm = 140.0; engine.setTempoBpm(140.0)
        lfoSyncEnabled = true; engine.setLfoSyncEnabled(true)
        lfoSyncDivision = 3; engine.setLfoSyncDivision(3)  // 1/8 (loop 区間で実効周期は短くなる。試聴で調整)
        lfoDepth = 0.6; engine.setLfoDepth(0.6)
        lfoDestination = 2; engine.setLfoDestination(2)  // Cutoff
        lfoPolarity = 0; engine.setLfoPolarity(0)  // bipolar (cutoff は単一 dest 経路 = global polarity)
        // ワブルの形状: 9 点の手描きカーブ + loop 区間 (Envelope モード)。原音 LFO0 を範に、
        // intro を一度通ってから末尾の 1 山をループさせる。値はコード上の初期値で、実機試聴で詰める前提。
        lfoWaveform = 4  // Custom
        let wubXs: [Float] = [0.0, 0.12, 0.25, 0.38, 0.5, 0.62, 0.75, 0.88, 1.0]
        let wubYs: [Float] = [0.0, 1.0, 0.3, 0.9, 0.2, 0.85, 0.15, 0.8, 0.1]
        lfoCurveModel = CurveEditorModel(
            points: zip(wubXs, wubYs).map { CurvePoint(x: $0, y: $1) },
            loopEnabled: true, loopStartIndex: 6, loopEndIndex: 8)
        engine.setLfoCurvePoints(wubXs, wubYs)
        engine.setLfoLoopback(enabled: true, start: wubXs[6], end: wubXs[8])

        // mod スロットは全て同じ LFO ソースだが、drive/warp/sync/FM は加算方向のみ意味を持つため
        // 接続ごとに unipolar を明示する (cutoff だけ bipolar、他は unipolar に分離できる)。
        // 配列は必ず 8 スロット分を確保する。短いリテラルで上書きすると ModMatrixPanel の
        // ForEach(0..<8) が範囲外 subscript でクラッシュする (旧 4 スロット時代の名残)。
        // 下で使う 0-3 以外 (4-7) は dest=None / amount=0 の inert 状態にしておく。
        modSource = Array(repeating: 1, count: 8)
        modDest = Array(repeating: 0, count: 8)
        modAmount = Array(repeating: 0.0, count: 8)
        modPolarity = Array(repeating: 1, count: 8)

        // 同じ LFO を mod スロット経由でフィルタドライブにも送り、カットオフ開閉に同期して
        // グロウルが増減するようにする (drive は base 0.4 から最大 +0.4 まで揺れる)。
        modDest[0] = 6; modAmount[0] = 0.4  // Lfo -> FilterDrive
        engine.setModSlot(0, source: 1, destination: 6, amount: 0.4)
        engine.setModSlotPolarity(0, polarity: 1)

        // さらに同じ LFO を osc1 の位相歪みにも送り、カットオフ開閉に同期して倍音が動く。
        modDest[1] = 7; modAmount[1] = 0.4  // Lfo -> OscWarp
        engine.setModSlot(1, source: 1, destination: 7, amount: 0.4)
        engine.setModSlotPolarity(1, polarity: 1)

        // ハードシンクも同じ LFO でスイープさせ、シンク特有の倍音がワブルに乗る。
        modDest[2] = 8; modAmount[2] = 0.3  // Lfo -> OscSync
        engine.setModSlot(2, source: 1, destination: 8, amount: 0.3)
        engine.setModSlotPolarity(2, polarity: 1)

        // FM 量も同じ LFO でスイープさせ、金属的な倍音がワブルに同期して動く。
        modDest[3] = 9; modAmount[3] = 0.2  // Lfo -> FmAmount
        engine.setModSlot(3, source: 1, destination: 9, amount: 0.2)
        engine.setModSlotPolarity(3, polarity: 1)

        // 土台の底上げ: 控えめな Sine サブ (-1oct) とホワイトノイズを足す。値は試聴で調整。
        subWaveform = 0; engine.setSubWaveform(0)  // Sine
        subLevel = 0.5; engine.setSubLevel(0.5)
        noiseLevel = 0.06; engine.setNoiseLevel(0.06)
        // osc3 は既定 off のまま (osc2 を FM ソースに使う現構成を尊重)。
        osc3Enabled = false; engine.setOsc3Enabled(false)

        // グロウルのためのディストーション。
        distortionMode = 2; distortionDrive = 0.55; distortionMix = 1.0
        engine.setDistortionMode(2); engine.setDistortionDrive(0.55); engine.setDistortionMix(1.0)

        lastEvent = "WUB Bass パッチを適用"
    }

    private func applyWavetable(_ name: String) {
        if name == "(internal sine)" {
            // 内蔵サイン波: kernel は init 状態 (num_frames=1) に戻せない (load API しかない)。
            // 代替: 単一フレームの sine_to_saw を frame 0 で使う形でも代替可だが、
            // ここは "プリセット切替時に loadWavetable に失敗したらそのまま" の挙動でよい。
            osc1FramePosition = 0.0
            osc2FramePosition = 0.0
            frameMax = 0.0
            engine.setOsc1FramePosition(0.0)
            engine.setOsc2FramePosition(0.0)
            return
        }
        let ok = engine.loadWavetable(named: name)
        if !ok {
            errorMessage = "Failed to load \(name).wav"
            return
        }
        errorMessage = nil
        frameMax = Double(max(engine.numFrames - 1, 0))
        osc1FramePosition = 0.0
        osc2FramePosition = 0.0
        engine.setOsc1FramePosition(0.0)
        engine.setOsc2FramePosition(0.0)
    }
}

struct PianoKey: View {
    let label: String
    let midi: UInt8
    let onNoteOn: (UInt8) -> Void
    let onNoteOff: (UInt8) -> Void

    @State private var isPressed = false

    var body: some View {
        Text(label)
            .font(.system(size: 14, weight: .medium, design: .monospaced))
            .frame(width: 34, height: 44)
            .background(isPressed ? Color.accentColor : Color(.systemGray6))
            .foregroundStyle(isPressed ? .white : .primary)
            .clipShape(RoundedRectangle(cornerRadius: 8))
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { _ in
                        if !isPressed {
                            isPressed = true
                            onNoteOn(midi)
                        }
                    }
                    .onEnded { _ in
                        if isPressed {
                            isPressed = false
                            onNoteOff(midi)
                        }
                    }
            )
    }
}

#Preview {
    ContentView()
}
