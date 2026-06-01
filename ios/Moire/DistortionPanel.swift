import SwiftUI

struct DistortionPanel: View {
    let engine: AudioEngine
    @Binding var distortionMode: Int
    @Binding var distortionDrive: Double
    @Binding var distortionMix: Double

    var body: some View {
        ModulePanel(title: "Drive", subtitle: "Distortion") {
            Picker("Mode", selection: $distortionMode) {
                Text("Off").tag(0)
                Text("Soft").tag(1)
                Text("Asym").tag(2)
                Text("Hard").tag(3)
            }
            .pickerStyle(.segmented)
            .onChange(of: distortionMode) { _, v in engine.setDistortionMode(v) }

            HStack(spacing: 10) {
                KnobControl(title: "Drive", value: $distortionDrive, range: 0.0...1.0, defaultValue: 0.0, size: 46) {
                    String(format: "%.2f", $0)
                }
                KnobControl(title: "Mix", value: $distortionMix, range: 0.0...1.0, defaultValue: 1.0, size: 46) {
                    String(format: "%.2f", $0)
                }
            }
        }
        .onChange(of: distortionDrive) { _, v in engine.setDistortionDrive(v) }
        .onChange(of: distortionMix) { _, v in engine.setDistortionMix(v) }
    }
}
