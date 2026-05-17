import Foundation

/// MIDI ノート番号 (0-127) と周波数の変換。
enum MIDINote {
    /// ノート番号から周波数 (Hz) を計算する。
    /// 440Hz = A4 = note 69 を基準に半音 = 2^(1/12) の指数で換算。
    static func frequency(forNoteNumber note: UInt8) -> Double {
        let semitonesFromA4 = Double(Int(note) - 69)
        return 440.0 * pow(2.0, semitonesFromA4 / 12.0)
    }
}

/// モノフォニックシンセ用 last-note priority のホールドスタック。
/// `noteOn` で stack の末尾に積み (同じノートがあれば取り除いてから積み直す)、
/// `noteOff` で取り除く。`current` は最後に積まれたノート (なければ nil)。
struct HeldNotes {
    private(set) var stack: [UInt8] = []

    var current: UInt8? { stack.last }
    var isPlaying: Bool { !stack.isEmpty }

    mutating func noteOn(_ note: UInt8) {
        stack.removeAll { $0 == note }
        stack.append(note)
    }

    mutating func noteOff(_ note: UInt8) {
        stack.removeAll { $0 == note }
    }

    mutating func reset() {
        stack.removeAll()
    }
}
