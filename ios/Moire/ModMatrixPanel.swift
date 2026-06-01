import SwiftUI

/// Mod マトリクス。1 つの LFO を複数の宛先へ amount 付きで同時ルーティングする (4 スロット)。
/// source は当面 LFO 固定。dest が None のときは source も None として DSP に渡す。
struct ModMatrixPanel: View {
    let engine: AudioEngine
    @Binding var modDest: [Int]
    @Binding var modAmount: [Double]

    private let destLabels = ["—", "Pitch", "Cutoff", "Volume", "Frame", "Pan", "Drive", "Warp", "Sync", "FM"]

    var body: some View {
        ModulePanel(title: "Matrix", subtitle: "LFO ×4") {
            VStack(spacing: 4) {
                ForEach(0..<4, id: \.self) { i in
                    HStack(spacing: 6) {
                        Text("LFO")
                            .font(.caption2.monospaced())
                            .foregroundStyle(.secondary)
                        Picker("Dest", selection: $modDest[i]) {
                            ForEach(0..<destLabels.count, id: \.self) { d in
                                Text(destLabels[d]).tag(d)
                            }
                        }
                        .labelsHidden()
                        .pickerStyle(.menu)
                        .controlSize(.small)
                        KnobControl(title: "Amt", value: $modAmount[i], range: -1.0...1.0, defaultValue: 0.0, size: 40) {
                            String(format: "%+.2f", $0)
                        }
                    }
                    .onChange(of: modDest[i]) { _, v in
                        engine.setModSlot(i, source: v == 0 ? 0 : 1, destination: v, amount: modAmount[i])
                    }
                    .onChange(of: modAmount[i]) { _, v in
                        engine.setModSlot(i, source: modDest[i] == 0 ? 0 : 1, destination: modDest[i], amount: v)
                    }
                }
            }
        }
    }
}
