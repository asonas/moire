import SwiftUI

enum KnobDensity {
    case compact
    case regular
    case large
}

struct KnobControl: View {
    let title: String
    @Binding var value: Double
    let range: ClosedRange<Double>
    let defaultValue: Double
    var unit: String = ""
    var size: CGFloat = 48
    var sensitivity: Double = 1.0
    var density: KnobDensity = .compact
    var showsValueAlways = false
    var formatter: ((Double) -> String)?

    @State private var dragStartValue: Double?
    @State private var isEditing = false

    var body: some View {
        VStack(spacing: density == .compact ? 1 : 3) {
            ZStack {
                Circle()
                    .fill(
                        LinearGradient(
                            colors: [Color(.systemGray3), Color(.systemGray6)],
                            startPoint: .topLeading,
                            endPoint: .bottomTrailing
                        )
                    )
                    .overlay(Circle().stroke(Color.secondary.opacity(0.35), lineWidth: 1))
                    .shadow(color: .black.opacity(0.22), radius: 5, y: 3)

                Circle()
                    .trim(from: 0, to: normalizedValue * 0.78)
                    .stroke(Color.accentColor, style: StrokeStyle(lineWidth: max(3, size * 0.055), lineCap: .round))
                    .rotationEffect(.degrees(140))
                    .padding(size * 0.08)

                Capsule()
                    .fill(.primary)
                    .frame(width: max(2, size * 0.045), height: size * 0.26)
                    .offset(y: -size * 0.22)
                    .rotationEffect(.degrees(pointerAngle))
            }
            .frame(width: size, height: size)
            .contentShape(Rectangle())
            .gesture(dragGesture)
            .onTapGesture(count: 2) {
                value = clamped(defaultValue)
            }

            Text(title)
                .font(.caption2.monospaced())
                .foregroundStyle(.secondary)
                .lineLimit(1)

            Text(valueText)
                .font(.caption2.monospaced())
                .foregroundStyle(isEditing ? Color.accentColor : Color.primary)
                .lineLimit(1)
                .minimumScaleFactor(0.7)
                .opacity(showsValueAlways || isEditing || density != .compact ? 1 : 0)
        }
        .frame(width: max(size + 6, density == .compact ? 48 : 58))
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(title)
        .accessibilityValue(valueText)
    }

    private var dragGesture: some Gesture {
        DragGesture(minimumDistance: 0)
            .onChanged { gesture in
                if dragStartValue == nil {
                    dragStartValue = value
                    isEditing = true
                }
                let span = range.upperBound - range.lowerBound
                let base = dragStartValue ?? value
                let delta = -gesture.translation.height * span / 180.0 * sensitivity
                value = clamped(base + delta)
            }
            .onEnded { _ in
                dragStartValue = nil
                isEditing = false
            }
    }

    private var normalizedValue: Double {
        guard range.upperBound > range.lowerBound else { return 0 }
        return (clamped(value) - range.lowerBound) / (range.upperBound - range.lowerBound)
    }

    private var pointerAngle: Double {
        -140.0 + normalizedValue * 280.0
    }

    private var valueText: String {
        if let formatter {
            return formatter(value)
        }
        if abs(value) >= 10 {
            return "\(Int(value.rounded()))\(unit)"
        }
        return String(format: "%.2f%@", value, unit)
    }

    private func clamped(_ v: Double) -> Double {
        min(range.upperBound, max(range.lowerBound, v))
    }
}
