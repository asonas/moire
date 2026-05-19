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
    @State private var lfoRate: Double = 1.0
    @State private var lfoWaveform: Int = 0
    @State private var lfoDepth: Double = 0.0
    @State private var lfoDestination: Int = 0
    @State private var baseOctave: Int = 4
    @State private var heldKeys: [Character: UInt8] = [:]

    private let pianoNotes: [(label: String, midi: UInt8)] = [
        ("C4", 60), ("D4", 62), ("E4", 64), ("F4", 65),
        ("G4", 67), ("A4", 69), ("B4", 71), ("C5", 72)
    ]

    private let wavetablePresets: [String] = [
        "(internal sine)",
        "sine_to_saw",
        "saw_to_square"
    ]

    var body: some View {
        ScrollView {
            VStack(spacing: 24) {
            Text("Moire")
                .font(.largeTitle)
                .bold()

            VStack(spacing: 4) {
                if midiManager.sourceNames.isEmpty {
                    Text("MIDI sources: 0 (no devices)")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                } else {
                    Text("MIDI sources (\(midiManager.sourceCount)): \(midiManager.sourceNames.joined(separator: ", "))")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .multilineTextAlignment(.center)
                        .lineLimit(2)
                }
                Text(lastEvent)
                    .font(.system(size: 18, weight: .medium, design: .monospaced))
            }

            ScopePollingContainer(engine: engine, showOsc2: osc2Enabled)
                .padding(.horizontal)

            VStack(spacing: 8) {
                Picker("Wavetable", selection: $selectedWavetable) {
                    ForEach(wavetablePresets, id: \.self) { name in
                        Text(name).tag(name)
                    }
                }
                .pickerStyle(.segmented)
                .onChange(of: selectedWavetable) { _, new in
                    applyWavetable(new)
                }

            }
            .padding(.horizontal)

            let columns = [
                GridItem(.flexible(), spacing: 16),
                GridItem(.flexible(), spacing: 16),
            ]
            LazyVGrid(columns: columns, alignment: .leading, spacing: 16) {
                GroupBox(label: Text("ADSR")) {
                    VStack(alignment: .leading, spacing: 4) {
                        HStack {
                            Text("A").font(.caption.monospaced()).frame(width: 16)
                            Slider(value: $attack, in: 0.001...2.0)
                            Text(String(format: "%.3fs", attack))
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                        HStack {
                            Text("D").font(.caption.monospaced()).frame(width: 16)
                            Slider(value: $decay, in: 0.001...2.0)
                            Text(String(format: "%.3fs", decay))
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                        HStack {
                            Text("S").font(.caption.monospaced()).frame(width: 16)
                            Slider(value: $sustain, in: 0.0...1.0)
                            Text(String(format: "%.2f", sustain))
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                        HStack {
                            Text("R").font(.caption.monospaced()).frame(width: 16)
                            Slider(value: $release, in: 0.001...3.0)
                            Text(String(format: "%.3fs", release))
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                    }
                }
                .onChange(of: attack) { _, newValue in engine.setAttack(seconds: newValue) }
                .onChange(of: decay) { _, newValue in engine.setDecay(seconds: newValue) }
                .onChange(of: sustain) { _, newValue in engine.setSustain(level: newValue) }
                .onChange(of: release) { _, newValue in engine.setRelease(seconds: newValue) }

                GroupBox(label: Text("Filter")) {
                    VStack(alignment: .leading, spacing: 4) {
                        Picker("Type", selection: $filterType) {
                            Text("LPF").tag(0)
                            Text("HPF").tag(1)
                            Text("BPF").tag(2)
                        }
                        .pickerStyle(.segmented)
                        .onChange(of: filterType) { _, newValue in
                            engine.setFilterType(newValue)
                        }

                        HStack {
                            Text("Cutoff").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                            Slider(value: Binding(
                                get: { cutoffHzToSlider(filterCutoff) },
                                set: { filterCutoff = cutoffSliderToHz($0) }
                            ), in: 0...1)
                            Text(filterCutoff >= 1000 ? "\(Int(filterCutoff / 1000)) kHz" : "\(Int(filterCutoff)) Hz")
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                        .onChange(of: filterCutoff) { _, newValue in
                            engine.setFilterCutoff(newValue)
                        }

                        HStack {
                            Text("Reso").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                            Slider(value: $filterResonance, in: 0.5...20)
                            Text(String(format: "%.1f", filterResonance))
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                        .onChange(of: filterResonance) { _, newValue in
                            engine.setFilterResonance(newValue)
                        }
                    }
                }

                GroupBox(label: Text("Unison")) {
                    VStack(alignment: .leading, spacing: 4) {
                        HStack {
                            Text("Count").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                            Slider(value: Binding(
                                get: { Double(unisonCount) },
                                set: { unisonCount = Int($0) }
                            ), in: 1...7, step: 1)
                            Text("\(unisonCount)")
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                        .onChange(of: unisonCount) { _, newValue in
                            engine.setUnisonCount(newValue)
                        }
                        HStack {
                            Text("Detune").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                            Slider(value: $unisonDetune, in: 0...100)
                            Text("\(Int(unisonDetune)) ¢")
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                        .onChange(of: unisonDetune) { _, newValue in
                            engine.setUnisonDetuneCents(newValue)
                        }
                        HStack {
                            Text("Spread")
                                .font(.caption.monospaced())
                                .frame(width: 50, alignment: .leading)
                            Slider(value: $unisonSpread, in: 0.0...1.0)
                            Text(String(format: "%.2f", unisonSpread))
                                .font(.caption.monospaced())
                                .frame(width: 70, alignment: .trailing)
                        }
                        .onChange(of: unisonSpread) { _, v in engine.setUnisonSpread(v) }
                    }
                }

                GroupBox(label: Text("Filter Env")) {
                    filterEnvContent
                }
                GroupBox(label: Text("LFO")) {
                    lfoContent
                }
                GroupBox(label: Text("Oscillators")) {
                    VStack(alignment: .leading, spacing: 8) {
                        // Osc 1 section
                        VStack(alignment: .leading, spacing: 4) {
                            Text("Osc 1").font(.caption.bold())
                            HStack {
                                Text("Detune").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                                Slider(value: $osc1Detune, in: -24.0...24.0)
                                Text(String(format: "%+.1f st", osc1Detune)).font(.caption.monospaced()).frame(width: 70, alignment: .trailing)
                            }
                            .onChange(of: osc1Detune) { _, v in engine.setOsc1Detune(v) }
                            HStack {
                                Text("Level").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                                Slider(value: $osc1Level, in: 0.0...1.0)
                                Text(String(format: "%.2f", osc1Level)).font(.caption.monospaced()).frame(width: 70, alignment: .trailing)
                            }
                            .onChange(of: osc1Level) { _, v in engine.setOsc1Level(v) }
                            HStack {
                                Text("Frame").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                                Slider(value: $osc1FramePosition, in: 0.0...max(0.001, frameMax))
                                    .disabled(frameMax <= 0)
                                Text(String(format: "%.2f / %.0f", osc1FramePosition, frameMax)).font(.caption.monospaced()).frame(width: 70, alignment: .trailing)
                            }
                            .onChange(of: osc1FramePosition) { _, v in engine.setOsc1FramePosition(v) }
                        }

                        Divider()

                        // Osc 2 section
                        VStack(alignment: .leading, spacing: 4) {
                            Toggle("Osc 2", isOn: $osc2Enabled).font(.caption.bold())
                                .onChange(of: osc2Enabled) { _, v in engine.setOsc2Enabled(v) }
                            HStack {
                                Text("Detune").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                                Slider(value: $osc2Detune, in: -24.0...24.0).disabled(!osc2Enabled)
                                Text(String(format: "%+.1f st", osc2Detune)).font(.caption.monospaced()).frame(width: 70, alignment: .trailing)
                            }
                            .onChange(of: osc2Detune) { _, v in engine.setOsc2Detune(v) }
                            HStack {
                                Text("Level").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                                Slider(value: $osc2Level, in: 0.0...1.0).disabled(!osc2Enabled)
                                Text(String(format: "%.2f", osc2Level)).font(.caption.monospaced()).frame(width: 70, alignment: .trailing)
                            }
                            .onChange(of: osc2Level) { _, v in engine.setOsc2Level(v) }
                            HStack {
                                Text("Frame").font(.caption.monospaced()).frame(width: 50, alignment: .leading)
                                Slider(value: $osc2FramePosition, in: 0.0...max(0.001, frameMax))
                                    .disabled(!osc2Enabled || frameMax <= 0)
                                Text(String(format: "%.2f / %.0f", osc2FramePosition, frameMax)).font(.caption.monospaced()).frame(width: 70, alignment: .trailing)
                            }
                            .onChange(of: osc2FramePosition) { _, v in engine.setOsc2FramePosition(v) }
                        }
                    }
                }
            }
            .padding(.horizontal)

            VStack(spacing: 4) {
                Text("Hardware keyboard: a s d f g h j k = white / w e t y u = black / z x = octave -+")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
                Text("Base octave: C\(baseOctave)")
                    .font(.caption.monospaced())
                    .foregroundStyle(.secondary)
            }
            .padding(.horizontal)

            HStack(spacing: 6) {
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
            .padding(.horizontal)

            Button("Panic (all notes off)") {
                engine.allNotesOff()
                lastEvent = "ALL OFF"
            }
            .buttonStyle(.bordered)

            if let errorMessage {
                Text(errorMessage)
                    .foregroundStyle(.red)
                    .font(.caption)
                    .multilineTextAlignment(.center)
                    .padding(.horizontal)
            }
        }
        .padding()
        .background(
            HardwareKeyboardCapture(
                onKeyDown: { handleKeyDown($0) },
                onKeyUp: { handleKeyUp($0) }
            )
            .frame(width: 0, height: 0)
            .allowsHitTesting(false)
        )
        .onAppear {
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
        .onDisappear {
            midiManager.stop()
            engine.stop()
        }
        }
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

    private var filterEnvContent: some View {
        VStack(alignment: .leading, spacing: 4) {
            HStack {
                Text("Attack")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $filterEnvAttack, in: 0.001...2.0)
                Text(String(format: "%.3fs", filterEnvAttack))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: filterEnvAttack) { _, v in engine.setFilterEnvAttack(v) }
            HStack {
                Text("Decay")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $filterEnvDecay, in: 0.001...2.0)
                Text(String(format: "%.3fs", filterEnvDecay))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: filterEnvDecay) { _, v in engine.setFilterEnvDecay(v) }
            HStack {
                Text("Sustain")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $filterEnvSustain, in: 0.0...1.0)
                Text(String(format: "%.2f", filterEnvSustain))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: filterEnvSustain) { _, v in engine.setFilterEnvSustain(v) }
            HStack {
                Text("Release")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $filterEnvRelease, in: 0.001...3.0)
                Text(String(format: "%.3fs", filterEnvRelease))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: filterEnvRelease) { _, v in engine.setFilterEnvRelease(v) }
            HStack {
                Text("Depth")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $filterEnvDepth, in: -1.0...1.0)
                Text(String(format: "%+.2f", filterEnvDepth))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: filterEnvDepth) { _, v in engine.setFilterEnvDepth(v) }
        }
    }

    private var lfoContent: some View {
        VStack(alignment: .leading, spacing: 4) {
            Picker("Waveform", selection: $lfoWaveform) {
                Text("Sine").tag(0)
                Text("Tri").tag(1)
                Text("Sqr").tag(2)
                Text("Saw").tag(3)
            }
            .pickerStyle(.segmented)
            .onChange(of: lfoWaveform) { _, v in engine.setLfoWaveform(v) }

            Picker("Destination", selection: $lfoDestination) {
                Text("None").tag(0)
                Text("Pitch").tag(1)
                Text("Cutoff").tag(2)
                Text("Volume").tag(3)
                Text("Frame").tag(4)
                Text("Pan").tag(5)
            }
            .pickerStyle(.segmented)
            .onChange(of: lfoDestination) { _, v in engine.setLfoDestination(v) }

            HStack {
                Text("Rate")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $lfoRate, in: 0.01...30.0)
                Text(String(format: "%.2f Hz", lfoRate))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: lfoRate) { _, v in engine.setLfoRate(v) }

            HStack {
                Text("Depth")
                    .font(.caption.monospaced())
                    .frame(width: 50, alignment: .leading)
                Slider(value: $lfoDepth, in: 0.0...1.0)
                Text(String(format: "%.2f", lfoDepth))
                    .font(.caption.monospaced())
                    .frame(width: 70, alignment: .trailing)
            }
            .onChange(of: lfoDepth) { _, v in engine.setLfoDepth(v) }
        }
    }

    private func cutoffSliderToHz(_ v: Double) -> Double {
        return 20.0 * pow(1000.0, v)  // 20Hz -> 20kHz (log scale)
    }

    private func cutoffHzToSlider(_ hz: Double) -> Double {
        return log(hz / 20.0) / log(1000.0)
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
            .frame(width: 44, height: 120)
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

private struct ScopePollingContainer: View {
    let engine: AudioEngine
    let showOsc2: Bool

    var body: some View {
        TimelineView(.animation(minimumInterval: 1.0 / 30.0)) { _ in
            WaveformVisualizerView(
                snapshot: engine.copyScopeSnapshot(),
                showOsc2: showOsc2
            )
        }
    }
}

#Preview {
    ContentView()
}
