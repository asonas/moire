import SwiftUI

struct ModulationPanel: View {
    let engine: AudioEngine
    @Binding var lfoRate: Double
    @Binding var lfoWaveform: Int
    @Binding var lfoDepth: Double
    @Binding var lfoDestination: Int
    @Binding var lfoSyncEnabled: Bool
    @Binding var lfoSyncDivision: Int
    @Binding var lfoPolarity: Int
    @Binding var lfoCurvePreset: Int
    @Binding var lfoCurveModel: CurveEditorModel
    @Binding var lfo2Rate: Double
    @Binding var lfo2Waveform: Int
    @Binding var lfo2SyncEnabled: Bool
    @Binding var lfo2SyncDivision: Int
    @Binding var tempoBpm: Double
    @Binding var unisonCount: Int
    @Binding var unisonDetune: Double
    @Binding var unisonSpread: Double

    private let divisionLabels = ["1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T", "1/8D", "1/4D"]
    private let curvePresetLabels = ["Down", "Up", "Wobble2", "Pulse", "Sine~"]

    var body: some View {
        ModulePanel(title: "Mod", subtitle: "LFO / Unison") {
            // LFO / LFO2 / Unison を縦積みにして各ブロックに全幅を与える。
            // 横3分割だと幅不足で Picker ラベル ("Sine" 等) が1文字ずつ縦に潰れていた。
            VStack(alignment: .leading, spacing: 8) {
                lfoBlock
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                Divider()
                lfo2Block
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                Divider()
                unisonBlock
                    .frame(maxWidth: .infinity, alignment: .topLeading)
            }
        }
    }

    private var lfoBlock: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Text("LFO")
                    .font(.caption2.bold())
                Spacer()
                Picker("Wave", selection: $lfoWaveform) {
                    Text("Sine").tag(0)
                    Text("Tri").tag(1)
                    Text("Sqr").tag(2)
                    Text("Saw").tag(3)
                    Text("Custom").tag(4)
                }
                .labelsHidden()
                .pickerStyle(.menu)
                .controlSize(.small)
            }

            if lfoWaveform == 4 {
                HStack {
                    Text("Curve")
                        .font(.caption2.monospaced())
                        .foregroundStyle(.secondary)
                    Picker("Curve", selection: $lfoCurvePreset) {
                        ForEach(Array(curvePresetLabels.enumerated()), id: \.offset) { idx, label in
                            Text(label).tag(idx)
                        }
                    }
                    .labelsHidden()
                    .pickerStyle(.menu)
                    .controlSize(.small)
                }
            }

            if lfoWaveform == 4 {
                CurveEditorView(model: $lfoCurveModel) { m in
                    engine.setLfoCurvePoints(m.xs, m.ys)
                    engine.setLfoLoopback(enabled: m.loopEnabled, start: m.loopStartX, end: m.loopEndX)
                }
                Toggle("Loop", isOn: $lfoCurveModel.loopEnabled)
                    .font(.caption2)
                    .controlSize(.small)
                    .onChange(of: lfoCurveModel.loopEnabled) { _, _ in
                        engine.setLfoCurvePoints(lfoCurveModel.xs, lfoCurveModel.ys)
                        engine.setLfoLoopback(enabled: lfoCurveModel.loopEnabled,
                                              start: lfoCurveModel.loopStartX,
                                              end: lfoCurveModel.loopEndX)
                    }
            }

            HStack {
                Text("Dest")
                    .font(.caption2.monospaced())
                    .foregroundStyle(.secondary)
                Picker("Destination", selection: $lfoDestination) {
                    Text("None").tag(0)
                    Text("Pitch").tag(1)
                    Text("Cutoff").tag(2)
                    Text("Volume").tag(3)
                    Text("Frame").tag(4)
                    Text("Pan").tag(5)
                }
                .labelsHidden()
                .pickerStyle(.menu)
                .controlSize(.small)
            }

            HStack {
                Toggle("Sync", isOn: $lfoSyncEnabled)
                    .toggleStyle(.button)
                    .controlSize(.small)
                    .font(.caption2)
                Spacer()
                Picker("Polarity", selection: $lfoPolarity) {
                    Text("Bi").tag(0)
                    Text("Uni").tag(1)
                }
                .labelsHidden()
                .pickerStyle(.segmented)
                .controlSize(.small)
                .frame(width: 84)
            }

            if lfoSyncEnabled {
                HStack {
                    Text("Div")
                        .font(.caption2.monospaced())
                        .foregroundStyle(.secondary)
                    Picker("Division", selection: $lfoSyncDivision) {
                        ForEach(Array(divisionLabels.enumerated()), id: \.offset) { idx, label in
                            Text(label).tag(idx)
                        }
                    }
                    .labelsHidden()
                    .pickerStyle(.menu)
                    .controlSize(.small)
                }
            }

            HStack(spacing: 6) {
                if lfoSyncEnabled {
                    KnobControl(title: "BPM", value: $tempoBpm, range: 20.0...300.0, defaultValue: 120.0, size: 46) {
                        "\(Int($0))"
                    }
                } else {
                    KnobControl(title: "Rate", value: $lfoRate, range: 0.01...30.0, defaultValue: 1.0, size: 46) {
                        String(format: "%.2fHz", $0)
                    }
                }
                KnobControl(title: "Depth", value: $lfoDepth, range: 0.0...1.0, defaultValue: 0.0, size: 46) {
                    String(format: "%.2f", $0)
                }
            }
        }
        .onChange(of: lfoRate) { _, v in engine.setLfoRate(v) }
        .onChange(of: lfoWaveform) { _, v in
            // Custom (4) を選んだら現在のカーブプリセットを適用する。
            // Custom 以外へ切り替えるときは loopback (Envelope モード) を解除する。
            if v == 4 {
                engine.setLfoCurvePreset(lfoCurvePreset)
            } else {
                engine.setLfoWaveform(v)
                if lfoCurveModel.loopEnabled {
                    lfoCurveModel.loopEnabled = false
                    engine.setLfoLoopback(enabled: false, start: lfoCurveModel.loopStartX, end: lfoCurveModel.loopEndX)
                }
            }
        }
        .onChange(of: lfoDepth) { _, v in engine.setLfoDepth(v) }
        .onChange(of: lfoDestination) { _, v in engine.setLfoDestination(v) }
        .onChange(of: lfoSyncEnabled) { _, v in engine.setLfoSyncEnabled(v) }
        .onChange(of: lfoSyncDivision) { _, v in engine.setLfoSyncDivision(v) }
        .onChange(of: lfoPolarity) { _, v in engine.setLfoPolarity(v) }
        .onChange(of: lfoCurvePreset) { _, v in engine.setLfoCurvePreset(v) }
        .onChange(of: tempoBpm) { _, v in engine.setTempoBpm(v) }
    }

    private var lfo2Block: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Text("LFO2")
                    .font(.caption2.bold())
                Spacer()
                Picker("Wave2", selection: $lfo2Waveform) {
                    Text("Sine").tag(0)
                    Text("Tri").tag(1)
                    Text("Sqr").tag(2)
                    Text("Saw").tag(3)
                }
                .labelsHidden()
                .pickerStyle(.menu)
                .controlSize(.small)
            }

            Toggle("Sync", isOn: $lfo2SyncEnabled)
                .toggleStyle(.button)
                .controlSize(.small)
                .font(.caption2)

            if lfo2SyncEnabled {
                HStack {
                    Text("Div")
                        .font(.caption2.monospaced())
                        .foregroundStyle(.secondary)
                    Picker("Division2", selection: $lfo2SyncDivision) {
                        ForEach(Array(divisionLabels.enumerated()), id: \.offset) { idx, label in
                            Text(label).tag(idx)
                        }
                    }
                    .labelsHidden()
                    .pickerStyle(.menu)
                    .controlSize(.small)
                }
            } else {
                KnobControl(title: "Rate", value: $lfo2Rate, range: 0.01...30.0, defaultValue: 1.0, size: 46) {
                    String(format: "%.2fHz", $0)
                }
            }

            Text("source=LFO2")
                .font(.caption2.monospaced())
                .foregroundStyle(.secondary)
        }
        .onChange(of: lfo2Rate) { _, v in engine.setLfo2Rate(v) }
        .onChange(of: lfo2Waveform) { _, v in engine.setLfo2Waveform(v) }
        .onChange(of: lfo2SyncEnabled) { _, v in engine.setLfo2SyncEnabled(v) }
        .onChange(of: lfo2SyncDivision) { _, v in engine.setLfo2SyncDivision(v) }
    }

    private var unisonBlock: some View {
        VStack(alignment: .leading, spacing: 6) {
            Text("Unison")
                .font(.caption2.bold())

            HStack(spacing: 6) {
                KnobControl(
                    title: "Count",
                    value: Binding(
                        get: { Double(unisonCount) },
                        set: { unisonCount = Int($0.rounded()) }
                    ),
                    range: 1.0...7.0,
                    defaultValue: 1.0,
                    size: 46
                ) {
                    "\(Int($0.rounded()))"
                }
                KnobControl(title: "Detune", value: $unisonDetune, range: 0.0...100.0, defaultValue: 0.0, size: 46) {
                    "\(Int($0))¢"
                }
                KnobControl(title: "Spread", value: $unisonSpread, range: 0.0...1.0, defaultValue: 0.0, size: 46) {
                    String(format: "%.2f", $0)
                }
            }
        }
        .onChange(of: unisonCount) { _, v in engine.setUnisonCount(v) }
        .onChange(of: unisonDetune) { _, v in engine.setUnisonDetuneCents(v) }
        .onChange(of: unisonSpread) { _, v in engine.setUnisonSpread(v) }
    }
}
