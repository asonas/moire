import SwiftUI

/// Mod マトリクス。複数のソースを複数の宛先へ amount 付きで同時ルーティングする (8 スロット)。
/// source は LFO1 / Velocity / AmpEnv / FilterEnv / LFO2 を選べ、接続ごとに polarity
/// (継承 / bipolar / unipolar) を持つ。dest が None のときは source も None として渡し無効化する。
struct ModMatrixPanel: View {
    let engine: AudioEngine
    @Binding var modSource: [Int]    // 0=None,1=LFO1,2=Velocity,3=AmpEnv,4=FilterEnv,5=LFO2
    @Binding var modDest: [Int]
    @Binding var modAmount: [Double]
    @Binding var modPolarity: [Int]  // -1=継承,0=bipolar,1=unipolar

    private let sourceLabels = ["—", "LFO", "Vel", "AEnv", "FEnv", "LFO2"]
    private let destLabels = ["—", "Pitch", "Cutoff", "Volume", "Frame", "Pan", "Drive", "Warp", "Sync", "FM"]

    private func applySlot(_ i: Int) {
        let effectiveSource = modDest[i] == 0 ? 0 : modSource[i]
        engine.setModSlot(i, source: effectiveSource, destination: modDest[i], amount: modAmount[i])
        engine.setModSlotPolarity(i, polarity: modPolarity[i])
    }

    var body: some View {
        ModulePanel(title: "Matrix", subtitle: "src ×\(modDest.count)") {
            ScrollView {
                VStack(spacing: 4) {
                    ForEach(0..<modDest.count, id: \.self) { i in
                        slotRow(i)
                    }
                }
            }
        }
    }

    @ViewBuilder
    private func slotRow(_ i: Int) -> some View {
        HStack(spacing: 6) {
            menuPicker(selection: $modSource[i], labels: sourceLabels)
            menuPicker(selection: $modDest[i], labels: destLabels)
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

    private func menuPicker(selection: Binding<Int>, labels: [String]) -> some View {
        Picker("", selection: selection) {
            ForEach(0..<labels.count, id: \.self) { idx in
                Text(labels[idx]).tag(idx)
            }
        }
        .labelsHidden()
        .pickerStyle(.menu)
        .controlSize(.small)
    }
}
