import SwiftUI

struct OscillatorPanel: View {
    let engine: AudioEngine
    @Binding var selectedWavetable: String
    let wavetablePresets: [String]
    @Binding var osc1FramePosition: Double
    @Binding var osc2FramePosition: Double
    @Binding var osc1Detune: Double
    @Binding var osc2Detune: Double
    @Binding var osc1Level: Double
    @Binding var osc2Level: Double
    @Binding var osc2Enabled: Bool
    @Binding var osc1Warp: Double
    @Binding var osc2Warp: Double
    @Binding var osc1Sync: Double
    @Binding var osc2Sync: Double
    @Binding var fmAmount: Double
    let frameMax: Double
    let onWavetableChange: (String) -> Void

    var body: some View {
        ModulePanel(title: "Oscillators", subtitle: "Wavetable") {
            Picker("Wavetable", selection: $selectedWavetable) {
                ForEach(wavetablePresets, id: \.self) { name in
                    Text(name).tag(name)
                }
            }
            .pickerStyle(.menu)
            .onChange(of: selectedWavetable) { _, newValue in
                onWavetableChange(newValue)
            }

            oscillatorRow(
                title: "Osc 1",
                enabled: .constant(true),
                detune: $osc1Detune,
                level: $osc1Level,
                frame: $osc1FramePosition,
                warp: $osc1Warp,
                sync: $osc1Sync,
                isToggleVisible: false
            )

            Divider()

            oscillatorRow(
                title: "Osc 2",
                enabled: $osc2Enabled,
                detune: $osc2Detune,
                level: $osc2Level,
                frame: $osc2FramePosition,
                warp: $osc2Warp,
                sync: $osc2Sync,
                isToggleVisible: true
            )
            .opacity(osc2Enabled ? 1.0 : 0.55)

            Divider()

            HStack {
                Text("FM 2→1")
                    .font(.caption2.monospaced())
                    .foregroundStyle(.secondary)
                Spacer()
                KnobControl(title: "FM", value: $fmAmount, range: 0.0...1.0, defaultValue: 0.0, size: 58) {
                    String(format: "%.0f%%", $0 * 100.0)
                }
            }
        }
        .onChange(of: osc1Detune) { _, v in engine.setOsc1Detune(v) }
        .onChange(of: osc2Detune) { _, v in engine.setOsc2Detune(v) }
        .onChange(of: osc1Level) { _, v in engine.setOsc1Level(v) }
        .onChange(of: osc2Level) { _, v in engine.setOsc2Level(v) }
        .onChange(of: osc2Enabled) { _, v in engine.setOsc2Enabled(v) }
        .onChange(of: osc1FramePosition) { _, v in engine.setOsc1FramePosition(v) }
        .onChange(of: osc2FramePosition) { _, v in engine.setOsc2FramePosition(v) }
        .onChange(of: osc1Warp) { _, v in engine.setOsc1Warp(v) }
        .onChange(of: osc2Warp) { _, v in engine.setOsc2Warp(v) }
        .onChange(of: osc1Sync) { _, v in engine.setOsc1Sync(v) }
        .onChange(of: osc2Sync) { _, v in engine.setOsc2Sync(v) }
        .onChange(of: fmAmount) { _, v in engine.setFmAmount(v) }
    }

    private func oscillatorRow(
        title: String,
        enabled: Binding<Bool>,
        detune: Binding<Double>,
        level: Binding<Double>,
        frame: Binding<Double>,
        warp: Binding<Double>,
        sync: Binding<Double>,
        isToggleVisible: Bool
    ) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack {
                Text(title)
                    .font(.caption.bold())
                Spacer()
                if isToggleVisible {
                    Toggle("On", isOn: enabled)
                        .labelsHidden()
                }
            }

            HStack(spacing: 8) {
                KnobControl(title: "Level", value: level, range: 0.0...1.0, defaultValue: title == "Osc 1" ? 1.0 : 0.0, size: 58)
                    .disabled(!enabled.wrappedValue)
                KnobControl(title: "Detune", value: detune, range: -24.0...24.0, defaultValue: 0.0, unit: "st", size: 58) {
                    String(format: "%+.1f st", $0)
                }
                .disabled(!enabled.wrappedValue)
                KnobControl(title: "Frame", value: frame, range: 0.0...max(0.001, frameMax), defaultValue: 0.0, size: 58) {
                    String(format: "%.1f", $0)
                }
                .disabled(!enabled.wrappedValue || frameMax <= 0)
                KnobControl(title: "Warp", value: warp, range: -1.0...1.0, defaultValue: 0.0, size: 58) {
                    String(format: "%+.0f%%", $0 * 100.0)
                }
                .disabled(!enabled.wrappedValue)
                KnobControl(title: "Sync", value: sync, range: 0.0...1.0, defaultValue: 0.0, size: 58) {
                    String(format: "%.0f%%", $0 * 100.0)
                }
                .disabled(!enabled.wrappedValue)
            }
        }
    }
}
