import SwiftUI

struct EnvelopePanel: View {
    let engine: AudioEngine
    @Binding var attack: Double
    @Binding var decay: Double
    @Binding var sustain: Double
    @Binding var release: Double
    @Binding var filterEnvAttack: Double
    @Binding var filterEnvDecay: Double
    @Binding var filterEnvSustain: Double
    @Binding var filterEnvRelease: Double

    var body: some View {
        ModulePanel(title: "Envelope", subtitle: "Amp / Filter") {
            HStack(alignment: .top, spacing: 8) {
                envelopeBlock(title: "Amp", attack: $attack, decay: $decay, sustain: $sustain, release: $release)
                Divider()
                envelopeBlock(title: "Filter", attack: $filterEnvAttack, decay: $filterEnvDecay, sustain: $filterEnvSustain, release: $filterEnvRelease)
            }
        }
        .onChange(of: attack) { _, v in engine.setAttack(seconds: v) }
        .onChange(of: decay) { _, v in engine.setDecay(seconds: v) }
        .onChange(of: sustain) { _, v in engine.setSustain(level: v) }
        .onChange(of: release) { _, v in engine.setRelease(seconds: v) }
        .onChange(of: filterEnvAttack) { _, v in engine.setFilterEnvAttack(v) }
        .onChange(of: filterEnvDecay) { _, v in engine.setFilterEnvDecay(v) }
        .onChange(of: filterEnvSustain) { _, v in engine.setFilterEnvSustain(v) }
        .onChange(of: filterEnvRelease) { _, v in engine.setFilterEnvRelease(v) }
    }

    private func envelopeBlock(
        title: String,
        attack: Binding<Double>,
        decay: Binding<Double>,
        sustain: Binding<Double>,
        release: Binding<Double>
    ) -> some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack {
                Text(title)
                    .font(.caption2.bold())
                Spacer()
                ADSRShape(
                    attack: attack.wrappedValue,
                    decay: decay.wrappedValue,
                    sustain: sustain.wrappedValue,
                    release: release.wrappedValue
                )
                .frame(width: 84, height: 30)
            }

            HStack(spacing: 3) {
                envKnob("A", attack, 0.001...2.0, 0.005) { String(format: "%.3fs", $0) }
                envKnob("D", decay, 0.001...2.0, 0.1) { String(format: "%.3fs", $0) }
                envKnob("S", sustain, 0.0...1.0, 0.7) { String(format: "%.2f", $0) }
                envKnob("R", release, 0.001...3.0, 0.2) { String(format: "%.3fs", $0) }
            }
        }
        .frame(maxWidth: .infinity, alignment: .topLeading)
    }

    private func envKnob(
        _ title: String,
        _ value: Binding<Double>,
        _ range: ClosedRange<Double>,
        _ defaultValue: Double,
        _ formatter: @escaping (Double) -> String
    ) -> some View {
        KnobControl(
            title: title,
            value: value,
            range: range,
            defaultValue: defaultValue,
            size: 42,
            formatter: formatter
        )
    }
}

private struct ADSRShape: View {
    let attack: Double
    let decay: Double
    let sustain: Double
    let release: Double

    var body: some View {
        Canvas { context, size in
            let a = min(0.25, 0.08 + attack / 10.0)
            let d = min(0.25, 0.08 + decay / 10.0)
            let r = min(0.25, 0.08 + release / 12.0)
            let sY = size.height * (1.0 - CGFloat(sustain))
            let points = [
                CGPoint(x: 0, y: size.height),
                CGPoint(x: size.width * a, y: 2),
                CGPoint(x: size.width * (a + d), y: sY),
                CGPoint(x: size.width * (1.0 - r), y: sY),
                CGPoint(x: size.width, y: size.height)
            ]
            var path = Path()
            path.move(to: points[0])
            points.dropFirst().forEach { path.addLine(to: $0) }
            context.stroke(path, with: .color(.accentColor), lineWidth: 1.7)
        }
        .background(Color(.tertiarySystemBackground))
        .clipShape(RoundedRectangle(cornerRadius: 6))
    }
}
