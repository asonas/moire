import XCTest
@testable import Moire

final class MIDINoteTests: XCTestCase {

    func testFrequencyForA4Is440Hz() {
        XCTAssertEqual(MIDINote.frequency(forNoteNumber: 69), 440.0, accuracy: 0.001)
    }

    func testFrequencyForA3Is220Hz() {
        XCTAssertEqual(MIDINote.frequency(forNoteNumber: 57), 220.0, accuracy: 0.001)
    }

    func testFrequencyForA5Is880Hz() {
        XCTAssertEqual(MIDINote.frequency(forNoteNumber: 81), 880.0, accuracy: 0.001)
    }

    func testFrequencyForC4IsAbout261Hz() {
        // 中央 C (note 60) = 261.626 Hz
        XCTAssertEqual(MIDINote.frequency(forNoteNumber: 60), 261.626, accuracy: 0.01)
    }
}
