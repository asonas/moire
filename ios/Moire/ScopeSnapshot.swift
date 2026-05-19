import Foundation

struct ScopeSnapshot: Equatable {
    static let bufferSize: Int = 512

    var outL: [Float]
    var outR: [Float]
    var osc1: [Float]
    var osc2: [Float]

    static let silent = ScopeSnapshot(
        outL: [Float](repeating: 0, count: bufferSize),
        outR: [Float](repeating: 0, count: bufferSize),
        osc1: [Float](repeating: 0, count: bufferSize),
        osc2: [Float](repeating: 0, count: bufferSize)
    )
}
