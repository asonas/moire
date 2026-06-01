import SwiftUI

/// Mod マトリクス。1 つのソースを複数の宛先へ amount 付きで同時ルーティングする (4 スロット)。
/// source は LFO / Velocity を選べ、接続ごとに polarity (継承 / bipolar / unipolar) を持つ。
/// dest が None のときは source も None として DSP に渡し、スロットを無効化する。
struct ModMatrixPanel: View {
    let engine: AudioEngine
    @Binding var modSource: [Int]    // 0=None,1=LFO,2=Velocity
    @Binding var modDest: [Int]
    @Binding var modAmount: [Double]
    @Binding var modPolarity: [Int]  // -1=継承,0=bipolar,1=unipolar

    private let sourceLabels = ["—", "LFO", "Vel"]
    private let destLabels = ["—", "Pitch", "Cutoff", "Volume", "Frame", "Pan", "Drive", "Warp", "Sync", "FM"]

    private func applySlot(_ i: Int) {
        let effectiveSource = modDest[i] == 0 ? 0 : modSource[i]
        engine.setModSlot(i, source: effectiveSource, destination: modDest[i], amount: modAmount[i])
        engine.setModSlotPolarity(i, polarity: modPolarity[i])
    }

    var body: some View {
        ModulePanel(title: "Matrix", subtitle: "src ×4") {
            VStack(spacing: 4) {
                ForEach(0..<4, id: \.self) { i in
                    HStack(spacing: 6) {
                        Picker("Src", selection: $modSource[i]) {
                            ForEach(0..<sourceLabels.count, id: \.self) { s in
                                Text(sourceLabels[s]).tag(s)
                            }
                        }
                        .labelsHidden()
                        .pickerStyle(.menu)
                        .controlSize(.small)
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
                        Picker("Pol", selection: $modPolarity[i]) {
                            Text("Inh").tag(-1)
                            Text("Bi").tag(0)
                            Text("Uni").tag(1)
                        }
                        .labelsHidden()
                        .pickerStyle(.menu)
                        .controlSize(.small)
                    }
                    .onChange(of: modSource[i]) { _, _ in applySlot(i) }
                    .onChange(of: modDest[i]) { _, _ in applySlot(i) }
                    .onChange(of: modAmount[i]) { _, _ in applySlot(i) }
                    .onChange(of: modPolarity[i]) { _, _ in applySlot(i) }
                }
            }
        }
    }
}
