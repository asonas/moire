import SwiftUI

/// 点ベースのカスタムカーブエディタ。ドラッグで移動、タップで追加、ダブルタップで削除、
/// 上端の旗ハンドルで loop 区間 (最寄り点スナップ) を指定する。
struct CurveEditorView: View {
    @Binding var model: CurveEditorModel
    var onChange: (CurveEditorModel) -> Void

    @State private var dragIndex: Int?
    @State private var startedEmpty = false
    private let hitRadius: CGFloat = 24

    var body: some View {
        GeometryReader { geo in
            let w = geo.size.width
            let h = geo.size.height
            ZStack {
                Rectangle().fill(Color.black.opacity(0.85))

                if model.loopEnabled {
                    let x0 = CGFloat(model.loopStartX) * w
                    let x1 = CGFloat(model.loopEndX) * w
                    Rectangle()
                        .fill(Color.green.opacity(0.12))
                        .frame(width: max(0, x1 - x0))
                        .position(x: (x0 + x1) / 2, y: h / 2)
                }

                curvePath(w: w, h: h)
                    .stroke(Color.green, lineWidth: 2)

                ForEach(Array(model.points.enumerated()), id: \.offset) { _, p in
                    Circle()
                        .strokeBorder(Color.green, lineWidth: 2)
                        .background(Circle().fill(Color.black))
                        .frame(width: 12, height: 12)
                        .position(x: CGFloat(p.x) * w, y: (1 - CGFloat(p.y)) * h)
                }

                if model.loopEnabled {
                    loopHandle(x: CGFloat(model.loopStartX) * w, h: h, isStart: true, w: w)
                    loopHandle(x: CGFloat(model.loopEndX) * w, h: h, isStart: false, w: w)
                }
            }
            .contentShape(Rectangle())
            // ダブルタップ削除を最優先で拾い、残りのドラッグで移動/追加する。
            .highPriorityGesture(
                SpatialTapGesture(count: 2)
                    .onEnded { value in handleDoubleTap(at: value.location, w: w, h: h) }
            )
            .gesture(dragGesture(w: w, h: h))
        }
        .frame(height: 160)
    }

    private func curvePath(w: CGFloat, h: CGFloat) -> Path {
        Path { path in
            for (i, p) in model.points.enumerated() {
                let pt = CGPoint(x: CGFloat(p.x) * w, y: (1 - CGFloat(p.y)) * h)
                if i == 0 { path.move(to: pt) } else { path.addLine(to: pt) }
            }
        }
    }

    private func loopHandle(x: CGFloat, h: CGFloat, isStart: Bool, w: CGFloat) -> some View {
        // 視覚は 2pt の線、ヒット領域は 24pt の透明帯にする。
        ZStack {
            Rectangle().fill(Color.clear).frame(width: 24, height: h)
            Rectangle().fill(Color.blue).frame(width: 2, height: h)
        }
        .contentShape(Rectangle())
        .position(x: x, y: h / 2)
        .gesture(
            DragGesture(minimumDistance: 0)
                .onChanged { value in
                    let nx = Float(min(max(value.location.x / w, 0), 1))
                    if isStart { model.setLoopStart(toNearestX: nx) }
                    else { model.setLoopEnd(toNearestX: nx) }
                }
                .onEnded { _ in onChange(model) }
        )
    }

    private func dragGesture(w: CGFloat, h: CGFloat) -> some Gesture {
        DragGesture(minimumDistance: 0)
            .onChanged { value in
                if dragIndex == nil && !startedEmpty {
                    if let hit = nearestHit(to: value.startLocation, w: w, h: h) {
                        dragIndex = hit
                    } else {
                        startedEmpty = true
                    }
                }
                if let idx = dragIndex {
                    model.movePoint(at: idx,
                                    toX: Float(value.location.x / w),
                                    y: Float(1 - value.location.y / h))
                }
            }
            .onEnded { value in
                if dragIndex != nil {
                    onChange(model)
                } else if startedEmpty {
                    let moved = hypot(value.translation.width, value.translation.height)
                    if moved < 10 {
                        if model.addPoint(x: Float(value.startLocation.x / w),
                                          y: Float(1 - value.startLocation.y / h)) != nil {
                            onChange(model)
                        }
                    }
                }
                dragIndex = nil
                startedEmpty = false
            }
    }

    private func nearestHit(to location: CGPoint, w: CGFloat, h: CGFloat) -> Int? {
        var best: Int?
        var bestDist = hitRadius
        for (i, p) in model.points.enumerated() {
            let pt = CGPoint(x: CGFloat(p.x) * w, y: (1 - CGFloat(p.y)) * h)
            let d = hypot(pt.x - location.x, pt.y - location.y)
            if d < bestDist { bestDist = d; best = i }
        }
        return best
    }

    private func handleDoubleTap(at location: CGPoint, w: CGFloat, h: CGFloat) {
        if let idx = nearestHit(to: location, w: w, h: h), model.deletePoint(at: idx) {
            onChange(model)
        }
    }
}

#Preview {
    struct Wrap: View {
        @State var model = CurveEditorModel(
            points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.25, y: 1),
                     CurvePoint(x: 0.5, y: 0.2), CurvePoint(x: 0.75, y: 0.9),
                     CurvePoint(x: 1, y: 0.1)],
            loopEnabled: true, loopStartIndex: 2, loopEndIndex: 4)
        var body: some View { CurveEditorView(model: $model, onChange: { _ in }).padding() }
    }
    return Wrap()
}
