import SwiftUI

struct ScopeTraceView: View {
    let title: String
    let samples: [Float]
    var strokeColor: Color = .accentColor

    var body: some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title)
                .font(.caption.monospaced())
                .foregroundStyle(.secondary)
            Canvas { context, size in
                drawTrace(context: &context, size: size)
            }
            .frame(height: 56)
            .background(Color(.secondarySystemBackground))
            .clipShape(RoundedRectangle(cornerRadius: 6))
        }
    }

    private func drawTrace(context: inout GraphicsContext, size: CGSize) {
        guard samples.count >= 2 else { return }

        let peak = samples.reduce(0.0 as Float) { max($0, abs($1)) }
        let scale = peak > 1e-6 ? 0.45 / peak : 1.0
        let midY = size.height * 0.5
        let stepX = size.width / CGFloat(samples.count - 1)

        var path = Path()
        for (i, sample) in samples.enumerated() {
            let x = CGFloat(i) * stepX
            let y = midY - CGFloat(sample * scale) * midY
            if i == 0 {
                path.move(to: CGPoint(x: x, y: y))
            } else {
                path.addLine(to: CGPoint(x: x, y: y))
            }
        }

        var zeroLine = Path()
        zeroLine.move(to: CGPoint(x: 0, y: midY))
        zeroLine.addLine(to: CGPoint(x: size.width, y: midY))
        context.stroke(zeroLine, with: .color(.secondary.opacity(0.35)), lineWidth: 0.5)
        context.stroke(path, with: .color(strokeColor), lineWidth: 1.5)
    }
}

struct WaveformVisualizerView: View {
    let snapshot: ScopeSnapshot
    let showOsc2: Bool

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("Scope")
                .font(.headline)

            GroupBox(label: Text("Output")) {
                VStack(spacing: 6) {
                    ScopeTraceView(title: "L", samples: snapshot.outL, strokeColor: .blue)
                    ScopeTraceView(title: "R", samples: snapshot.outR, strokeColor: .orange)
                }
            }

            GroupBox(label: Text("Oscillators")) {
                VStack(spacing: 6) {
                    ScopeTraceView(title: "Osc 1", samples: snapshot.osc1, strokeColor: .green)
                    if showOsc2 {
                        ScopeTraceView(title: "Osc 2", samples: snapshot.osc2, strokeColor: .purple)
                    }
                }
            }
        }
    }
}
