import SwiftUI

struct ModulationPanel: View {
    let engine: AudioEngine
    @Binding var lfoRate: Double
    @Binding var lfoWaveform: Int
    @Binding var lfoDepth: Double
    @Binding var lfoDestination: Int
    @Binding var unisonCount: Int
    @Binding var unisonDetune: Double
    @Binding var unisonSpread: Double

    var body: some View {
        ModulePanel(title: "Mod", subtitle: "LFO / Unison") {
            HStack(alignment: .top, spacing: 8) {
                lfoBlock
                    .frame(maxWidth: .infinity, alignment: .topLeading)
                Divider()
                unisonBlock
                    .frame(maxWidth: .infinity, alignment: .topLeading)
            }
        }
        .onChange(of: lfoRate) { _, v in engine.setLfoRate(v) }
        .onChange(of: lfoWaveform) { _, v in engine.setLfoWaveform(v) }
        .onChange(of: lfoDepth) { _, v in engine.setLfoDepth(v) }
        .onChange(of: lfoDestination) { _, v in engine.setLfoDestination(v) }
        .onChange(of: unisonCount) { _, v in engine.setUnisonCount(v) }
        .onChange(of: unisonDetune) { _, v in engine.setUnisonDetuneCents(v) }
        .onChange(of: unisonSpread) { _, v in engine.setUnisonSpread(v) }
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
                }
                .labelsHidden()
                .pickerStyle(.menu)
                .controlSize(.small)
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

            HStack(spacing: 6) {
                KnobControl(title: "Rate", value: $lfoRate, range: 0.01...30.0, defaultValue: 1.0, size: 46) {
                    String(format: "%.2fHz", $0)
                }
                KnobControl(title: "Depth", value: $lfoDepth, range: 0.0...1.0, defaultValue: 0.0, size: 46) {
                    String(format: "%.2f", $0)
                }
            }
        }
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
    }
}
