import Foundation

/// PC キーボードからピアノ鍵盤へのマッピング。
/// Ableton Live / GarageBand と同じ配列:
///   白鍵: a s d f g h j k
///   黒鍵: w e   t y u
/// `baseOctave` は 'a' に割り当てる C のオクターブ番号。'a' = C\(baseOctave)。
enum QwertyKeyboardMap {
    /// 'a' を 0 半音とした、各キーの C からの半音オフセット。
    static let keyToSemitone: [Character: Int] = [
        "a": 0,  "w": 1,  "s": 2,  "e": 3,  "d": 4,
        "f": 5,  "t": 6,  "g": 7,  "y": 8,  "h": 9,
        "u": 10, "j": 11, "k": 12
    ]

    /// 指定キーと baseOctave から MIDI ノート番号を返す。
    /// 範囲外 (0...127) のキーは nil。
    static func midiNote(forKey key: Character, baseOctave: Int) -> UInt8? {
        let lower = Character(String(key).lowercased())
        guard let semi = keyToSemitone[lower] else { return nil }
        // MIDI C\(N) = (N + 1) * 12。C4 = 60。
        let midi = (baseOctave + 1) * 12 + semi
        guard (0...127).contains(midi) else { return nil }
        return UInt8(midi)
    }
}
