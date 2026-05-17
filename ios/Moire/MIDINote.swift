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

