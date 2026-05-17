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

    func testHeldNotesEmpty() {
        let held = HeldNotes()
        XCTAssertNil(held.current)
        XCTAssertFalse(held.isPlaying)
    }

    func testHeldNotesLastNotePriority() {
        var held = HeldNotes()
        held.noteOn(60)
        XCTAssertEqual(held.current, 60)

        held.noteOn(64)
        XCTAssertEqual(held.current, 64)

        held.noteOff(64)
        XCTAssertEqual(held.current, 60)

        held.noteOff(60)
        XCTAssertNil(held.current)
    }

    func testHeldNotesIgnoresMissingNoteOff() {
        var held = HeldNotes()
        held.noteOn(60)
        held.noteOff(72)
        XCTAssertEqual(held.current, 60)
    }

    func testHeldNotesSameNoteTwice() {
        var held = HeldNotes()
        held.noteOn(60)
        held.noteOn(60)
        XCTAssertEqual(held.stack.count, 1)
        held.noteOff(60)
        XCTAssertNil(held.current)
    }

    func testHeldNotesReset() {
        var held = HeldNotes()
        held.noteOn(60)
        held.noteOn(64)
        held.noteOn(67)
        held.reset()
        XCTAssertNil(held.current)
        XCTAssertTrue(held.stack.isEmpty)
    }
}
