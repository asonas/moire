import SwiftUI

struct WaveformVisualizerView: View {
    let snapshot: ScopeSnapshot
    let showOsc2: Bool

    var body: some View {
        Grid(horizontalSpacing: 6, verticalSpacing: 6) {
            GridRow {
                ScopeTracePane(title: "Out L", samples: snapshot.outL, color: .blue)
                ScopeTracePane(title: "Out R", samples: snapshot.outR, color: .orange)
            }
            GridRow {
                ScopeTracePane(title: "Osc 1", samples: snapshot.osc1, color: .green)
                ScopeTracePane(
                    title: showOsc2 ? "Osc 2" : "Osc 2 Off",
                    samples: showOsc2 ? snapshot.osc2 : [],
                    color: .purple
                )
                .opacity(showOsc2 ? 1.0 : 0.45)
            }
        }
    }
}

private struct ScopeTracePane: View {
    let title: String
    let samples: [Float]
    let color: Color

    var body: some View {
        ZStack(alignment: .topLeading) {
            ScopeTraceCanvas(samples: samples, color: color)
                .background(Color(.tertiarySystemBackground))
                .clipShape(RoundedRectangle(cornerRadius: 8))

            Text(title)
                .font(.caption2.monospaced())
                .foregroundStyle(.secondary)
                .padding(.horizontal, 6)
                .padding(.vertical, 3)
                .background(.ultraThinMaterial)
                .clipShape(RoundedRectangle(cornerRadius: 6))
                .padding(5)
        }
        .frame(maxWidth: .infinity, maxHeight: .infinity)
    }
}

private struct ScopeTraceCanvas: View {
    let samples: [Float]
    let color: Color

    var body: some View {
        Canvas { context, size in
            drawGrid(context: &context, size: size)
            drawTrace(context: &context, size: size)
        }
    }

    private func drawGrid(context: inout GraphicsContext, size: CGSize) {
        var mid = Path()
        mid.move(to: CGPoint(x: 0, y: size.height * 0.5))
        mid.addLine(to: CGPoint(x: size.width, y: size.height * 0.5))
        context.stroke(mid, with: .color(.secondary.opacity(0.25)), lineWidth: 0.5)
    }

    private func drawTrace(context: inout GraphicsContext, size: CGSize) {
        guard samples.count >= 2 else { return }
        let peak = samples.reduce(0.0 as Float) { max($0, abs($1)) }
        let scale = peak > 1e-6 ? 0.44 / peak : 1.0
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
        context.stroke(path, with: .color(color.opacity(0.95)), lineWidth: 1.2)
    }
}

struct ScopePollingContainer: View {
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
