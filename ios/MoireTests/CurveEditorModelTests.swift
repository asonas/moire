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
}
