import SwiftUI

struct FilterPanel: View {
    let engine: AudioEngine
    @Binding var filterCutoff: Double
    @Binding var filterResonance: Double
    @Binding var filterType: Int
    @Binding var filterEnvDepth: Double
    @Binding var filterDrive: Double

    var body: some View {
        ModulePanel(title: "Filter", subtitle: "TPT SVF") {
            Picker("Type", selection: $filterType) {
                Text("LPF").tag(0)
                Text("HPF").tag(1)
                Text("BPF").tag(2)
            }
            .pickerStyle(.segmented)
            .onChange(of: filterType) { _, v in engine.setFilterType(v) }

            HStack(spacing: 10) {
                KnobControl(
                    title: "Cutoff",
                    value: Binding(
                        get: { cutoffHzToSlider(filterCutoff) },
                        set: { filterCutoff = cutoffSliderToHz($0) }
                    ),
                    range: 0.0...1.0,
                    defaultValue: cutoffHzToSlider(20000.0),
                    size: 86
                ) { _ in
                    filterCutoff >= 1000
                    ? String(format: "%.1f kHz", filterCutoff / 1000.0)
                    : "\(Int(filterCutoff)) Hz"
                }

                VStack(spacing: 8) {
                    KnobControl(title: "Reso", value: $filterResonance, range: 0.5...20.0, defaultValue: 0.707, size: 58) {
                        String(format: "%.1f", $0)
                    }
                    KnobControl(title: "Env", value: $filterEnvDepth, range: -1.0...1.0, defaultValue: 0.0, size: 58) {
                        String(format: "%+.2f", $0)
                    }
                }

                KnobControl(title: "Drive", value: $filterDrive, range: 0.0...1.0, defaultValue: 0.0, size: 58) {
                    String(format: "%.0f%%", $0 * 100.0)
                }
            }
        }
        .onChange(of: filterCutoff) { _, v in engine.setFilterCutoff(v) }
        .onChange(of: filterResonance) { _, v in engine.setFilterResonance(v) }
        .onChange(of: filterEnvDepth) { _, v in engine.setFilterEnvDepth(v) }
        .onChange(of: filterDrive) { _, v in engine.setFilterDrive(v) }
    }

    private func cutoffSliderToHz(_ v: Double) -> Double {
        20.0 * pow(1000.0, v)
    }

    private func cutoffHzToSlider(_ hz: Double) -> Double {
        log(hz / 20.0) / log(1000.0)
    }
}
