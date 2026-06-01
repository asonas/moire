import XCTest
@testable import Moire

final class CurveEditorModelTests: XCTestCase {
    func testInitNormalizesEndpoints() {
        let m = CurveEditorModel(points: [CurvePoint(x: 0.3, y: 0.5), CurvePoint(x: 0.7, y: 0.2)])
        XCTAssertEqual(m.points.first?.x, 0.0)
        XCTAssertEqual(m.points.last?.x, 1.0)
        XCTAssertEqual(m.points.count, 2)
    }

    func testAddPointInsertsInXOrder() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 1)])
        let idx = m.addPoint(x: 0.5, y: 0.4)
        XCTAssertEqual(idx, 1)
        XCTAssertEqual(m.points.map { $0.x }, [0.0, 0.5, 1.0])
    }

    func testAddPointStopsAtMax() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 1)], maxPoints: 2)
        XCTAssertNil(m.addPoint(x: 0.5, y: 0.5))
        XCTAssertEqual(m.points.count, 2)
    }

    func testDeletePointRefusesEndpoints() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)])
        XCTAssertFalse(m.deletePoint(at: 0))
        XCTAssertFalse(m.deletePoint(at: 2))
        XCTAssertEqual(m.points.count, 3)
    }

    func testDeletePointRemovesInterior() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)])
        XCTAssertTrue(m.deletePoint(at: 1))
        XCTAssertEqual(m.points.map { $0.x }, [0.0, 1.0])
    }

    func testMovePointLocksEndpointX() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 1)])
        m.movePoint(at: 0, toX: 0.4, y: 0.7)
        XCTAssertEqual(m.points[0].x, 0.0)
        XCTAssertEqual(m.points[0].y, 0.7, accuracy: 1e-6)
        m.movePoint(at: 1, toX: 0.4, y: 0.2)
        XCTAssertEqual(m.points[1].x, 1.0)
    }

    func testMovePointClampsInteriorBetweenNeighbors() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 0.5), CurvePoint(x: 1, y: 1)])
        m.movePoint(at: 1, toX: 2.0, y: 0.3)  // 右隣 1.0 を越えない
        XCTAssertLessThan(m.points[1].x, 1.0)
        XCTAssertGreaterThan(m.points[1].x, 0.0)
    }

    func testNearestPointIndex() {
        let m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)])
        XCTAssertEqual(m.nearestPointIndex(toX: 0.45), 1)
        XCTAssertEqual(m.nearestPointIndex(toX: 0.95), 2)
    }

    func testSetLoopSnapsAndKeepsOrder() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)])
        m.setLoopEnd(toNearestX: 0.95)
        m.setLoopStart(toNearestX: 0.55)  // end(=2) より手前にスナップ
        XCTAssertLessThan(m.loopStartIndex, m.loopEndIndex)
        XCTAssertEqual(m.loopEndIndex, 2)
    }

    func testAddPointRejectsNonFinite() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 1)])
        XCTAssertNil(m.addPoint(x: .nan, y: 0.5))
        XCTAssertNil(m.addPoint(x: 0.5, y: .infinity))
        XCTAssertEqual(m.points.count, 2)
    }

    func testAddPointRejectsDuplicateNearEndpoint() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 1, y: 1)])
        XCTAssertNil(m.addPoint(x: 1.0, y: 0.5))  // 端点に重なる
        XCTAssertEqual(m.points.count, 2)
    }

    func testAddPointShiftsLoopIndices() {
        var m = CurveEditorModel(
            points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)],
            loopEnabled: true, loopStartIndex: 1, loopEndIndex: 2)
        // 先頭寄りに点を足すと loop インデックスが繰り上がる。
        _ = m.addPoint(x: 0.2, y: 0.5)
        XCTAssertEqual(m.loopStartIndex, 2)
        XCTAssertEqual(m.loopEndIndex, 3)
    }

    func testDeleteToTwoPointsKeepsLoopValid() {
        var m = CurveEditorModel(
            points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 1), CurvePoint(x: 1, y: 0)],
            loopEnabled: true, loopStartIndex: 0, loopEndIndex: 2)
        XCTAssertTrue(m.deletePoint(at: 1))
        XCTAssertEqual(m.points.count, 2)
        XCTAssertEqual(m.loopStartIndex, 0)
        XCTAssertEqual(m.loopEndIndex, 1)
        XCTAssertLessThan(m.loopStartIndex, m.loopEndIndex)
    }

    func testMovePointWithCrowdedNeighborsKeepsXMonotonic() {
        // init に近接した中間点を直接渡す (addPoint の minGap を経由しない経路)。
        var m = CurveEditorModel(points: [
            CurvePoint(x: 0, y: 0), CurvePoint(x: 0.4995, y: 0.5),
            CurvePoint(x: 0.5005, y: 0.5), CurvePoint(x: 1, y: 0)])
        m.movePoint(at: 1, toX: 0.9, y: 0.5)  // 右隣を越えようとする
        let xs = m.xs
        for i in 1..<xs.count { XCTAssertLessThanOrEqual(xs[i - 1], xs[i]) }
    }

    func testMovePointIgnoresNonFinite() {
        var m = CurveEditorModel(points: [CurvePoint(x: 0, y: 0), CurvePoint(x: 0.5, y: 0.5), CurvePoint(x: 1, y: 1)])
        let before = m.points[1]
        m.movePoint(at: 1, toX: .nan, y: .nan)
        XCTAssertTrue(m.points[1].x.isFinite)
        XCTAssertTrue(m.points[1].y.isFinite)
        XCTAssertEqual(m.points[1].x, before.x, accuracy: 1e-6)  // x 据え置き
    }
}
