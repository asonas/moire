import XCTest
@testable import Moire

final class QwertyKeyboardMapTests: XCTestCase {

    func testAMapsToC4WhenBaseOctaveIs4() {
        XCTAssertEqual(QwertyKeyboardMap.midiNote(forKey: "a", baseOctave: 4), 60)
    }

    func testKMapsToC5WhenBaseOctaveIs4() {
        XCTAssertEqual(QwertyKeyboardMap.midiNote(forKey: "k", baseOctave: 4), 72)
    }

    func testWhiteKeysCoverCMajorScale() {
        // a s d f g h j k → C D E F G A B C
        let expected: [(Character, UInt8)] = [
            ("a", 60), ("s", 62), ("d", 64), ("f", 65),
            ("g", 67), ("h", 69), ("j", 71), ("k", 72)
        ]
        for (key, midi) in expected {
            XCTAssertEqual(QwertyKeyboardMap.midiNote(forKey: key, baseOctave: 4), midi,
                           "key '\(key)' should map to MIDI \(midi)")
        }
    }

    func testBlackKeysCoverSharps() {
        // w e t y u → C# D# F# G# A#
        let expected: [(Character, UInt8)] = [
            ("w", 61), ("e", 63), ("t", 66), ("y", 68), ("u", 70)
        ]
        for (key, midi) in expected {
            XCTAssertEqual(QwertyKeyboardMap.midiNote(forKey: key, baseOctave: 4), midi,
                           "key '\(key)' should map to MIDI \(midi)")
        }
    }

    func testUppercaseKeyIsTreatedAsLowercase() {
        XCTAssertEqual(QwertyKeyboardMap.midiNote(forKey: "A", baseOctave: 4), 60)
    }

    func testUnmappedKeyReturnsNil() {
        XCTAssertNil(QwertyKeyboardMap.midiNote(forKey: "q", baseOctave: 4))
        XCTAssertNil(QwertyKeyboardMap.midiNote(forKey: "z", baseOctave: 4))
    }

    func testBaseOctaveShiftsAllKeysBy12Semitones() {
        XCTAssertEqual(QwertyKeyboardMap.midiNote(forKey: "a", baseOctave: 3), 48)
        XCTAssertEqual(QwertyKeyboardMap.midiNote(forKey: "a", baseOctave: 5), 72)
    }

    func testOutOfRangeOctaveReturnsNil() {
        // C(-1) = 0 なのでこれは OK、C10 = 132 は範囲外
        XCTAssertNil(QwertyKeyboardMap.midiNote(forKey: "k", baseOctave: 10))
        XCTAssertNil(QwertyKeyboardMap.midiNote(forKey: "a", baseOctave: -2))
    }
}
