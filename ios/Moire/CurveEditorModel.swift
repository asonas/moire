import Foundation

/// 正規化座標 (x,y ∈ [0,1]) の制御点。
struct CurvePoint: Equatable {
    var x: Float
    var y: Float
}

/// カスタムカーブの点操作を担う純ロジック。SwiftUI に依存しない。
struct CurveEditorModel: Equatable {
    private(set) var points: [CurvePoint]
    let maxPoints: Int
    var loopEnabled: Bool
    private(set) var loopStartIndex: Int
    private(set) var loopEndIndex: Int

    init(points: [CurvePoint], maxPoints: Int = 16,
         loopEnabled: Bool = false, loopStartIndex: Int = 0, loopEndIndex: Int = 1) {
        var pts = points.sorted { $0.x < $1.x }
        if pts.count < 2 {
            pts = [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 0)]
        }
        pts[0].x = 0.0
        pts[pts.count - 1].x = 1.0
        self.points = pts
        self.maxPoints = max(2, maxPoints)
        self.loopEnabled = loopEnabled
        let last = pts.count - 1
        let s = min(max(0, loopStartIndex), last - 1)
        self.loopStartIndex = s
        self.loopEndIndex = min(max(s + 1, loopEndIndex), last)
    }

    var xs: [Float] { points.map { $0.x } }
    var ys: [Float] { points.map { $0.y } }
    var loopStartX: Float { points[loopStartIndex].x }
    var loopEndX: Float { points[loopEndIndex].x }

    /// x 昇順を保って点を挿入する。最大点数・非有限入力・既存点への近接時は nil。
    @discardableResult
    mutating func addPoint(x: Float, y: Float) -> Int? {
        guard points.count < maxPoints else { return nil }
        guard x.isFinite, y.isFinite else { return nil }
        let cx = min(max(x, 0.0), 1.0)
        let cy = min(max(y, 0.0), 1.0)
        // 既存点に近すぎる x は弾く (端点との重複や極端な密集による不正な並びを防ぐ)。
        let minGap: Float = 0.002
        if points.contains(where: { abs($0.x - cx) < minGap }) { return nil }
        var insertAt = points.count - 1
        for i in 1..<points.count where points[i].x >= cx {
            insertAt = i
            break
        }
        points.insert(CurvePoint(x: cx, y: cy), at: insertAt)
        if insertAt <= loopStartIndex { loopStartIndex += 1 }
        if insertAt <= loopEndIndex { loopEndIndex += 1 }
        return insertAt
    }

    /// 中間点のみ削除する。両端 (index 0 / 末尾) は削除不可。
    @discardableResult
    mutating func deletePoint(at index: Int) -> Bool {
        guard index > 0, index < points.count - 1 else { return false }
        points.remove(at: index)
        let last = points.count - 1
        if loopEndIndex >= index { loopEndIndex = max(1, loopEndIndex - 1) }
        if loopStartIndex >= index { loopStartIndex = max(0, loopStartIndex - 1) }
        loopEndIndex = min(loopEndIndex, last)
        loopStartIndex = min(loopStartIndex, loopEndIndex - 1)
        return true
    }

    /// 点を移動する。両端は x 固定 (y のみ)、中間点は隣接点間に x をクランプする。
    /// 非有限入力は無視し、隣接点が極端に近接して下限>上限になる場合は中点へ寄せる。
    mutating func movePoint(at index: Int, toX x: Float, y: Float) {
        guard index >= 0, index < points.count else { return }
        let safeY = y.isFinite ? y : points[index].y
        let cy = min(max(safeY, 0.0), 1.0)
        if index == 0 || index == points.count - 1 {
            points[index].y = cy
            return
        }
        let safeX = x.isFinite ? x : points[index].x
        let eps: Float = 0.001
        let lo = points[index - 1].x + eps
        let hi = points[index + 1].x - eps
        points[index].x = lo > hi
            ? (points[index - 1].x + points[index + 1].x) / 2
            : min(max(safeX, lo), hi)
        points[index].y = cy
    }

    /// x に最も近い制御点の index。
    func nearestPointIndex(toX x: Float) -> Int {
        var best = 0
        var bestDist = Float.greatestFiniteMagnitude
        for (i, p) in points.enumerated() {
            let d = abs(p.x - x)
            if d < bestDist { bestDist = d; best = i }
        }
        return best
    }

    /// loop 開始を最寄り点にスナップ。end より手前を保証する。
    mutating func setLoopStart(toNearestX x: Float) {
        let idx = nearestPointIndex(toX: x)
        loopStartIndex = min(idx, loopEndIndex - 1)
    }

    /// loop 終了を最寄り点にスナップ。start より後ろを保証する。
    mutating func setLoopEnd(toNearestX x: Float) {
        let idx = nearestPointIndex(toX: x)
        loopEndIndex = max(idx, loopStartIndex + 1)
    }
}
