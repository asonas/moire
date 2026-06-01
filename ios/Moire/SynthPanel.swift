import SwiftUI

struct ModulePanel<Content: View>: View {
    let title: String
    var subtitle: String? = nil
    @ViewBuilder var content: Content

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            HStack(alignment: .firstTextBaseline, spacing: 6) {
                Text(title)
                    .font(.caption2.bold())
                    .textCase(.uppercase)
                Spacer(minLength: 4)
                if let subtitle {
                    Text(subtitle)
                        .font(.caption2.monospaced())
                        .foregroundStyle(.secondary)
                        .lineLimit(1)
                }
            }
            content
        }
        .padding(7)
        .frame(maxWidth: .infinity, maxHeight: .infinity, alignment: .topLeading)
        .background(Color(.secondarySystemBackground).opacity(0.88))
        .clipShape(RoundedRectangle(cornerRadius: 12))
    }
}

struct TopControlBar: View {
    let isRunning: Bool
    let midiSummary: String
    let lastEvent: String
    let onPlay: () -> Void
    let onPanic: () -> Void
    let onSettings: () -> Void
    let onLoadWub: () -> Void

    var body: some View {
        HStack(spacing: 8) {
            VStack(alignment: .leading, spacing: -1) {
                Text("Moire")
                    .font(.system(size: 22, weight: .bold, design: .rounded))
                Text("Wavetable Synth")
                    .font(.caption2.monospaced())
                    .foregroundStyle(.secondary)
            }
            .frame(width: 142, alignment: .leading)

            VStack(alignment: .leading, spacing: 1) {
                Text(midiSummary)
                    .font(.caption2.monospaced())
                    .foregroundStyle(.secondary)
                    .lineLimit(1)
                Text(lastEvent)
                    .font(.caption2.monospaced())
                    .lineLimit(1)
            }

            Spacer()

            Button(isRunning ? "Running" : "Start", action: onPlay)
                .buttonStyle(.borderedProminent)
                .controlSize(.small)
            Button("WUB", action: onLoadWub)
                .buttonStyle(.bordered)
                .controlSize(.small)
            Button("Panic", action: onPanic)
                .buttonStyle(.bordered)
                .controlSize(.small)
            Button("Settings", action: onSettings)
                .buttonStyle(.bordered)
                .controlSize(.small)
        }
        .padding(.horizontal, 8)
        .padding(.vertical, 5)
        .frame(height: 48)
        .background(Color(.secondarySystemBackground).opacity(0.88))
        .clipShape(RoundedRectangle(cornerRadius: 14))
    }
}

struct SynthPanel: View {
    let engine: AudioEngine
    let midiSummary: String
    let lastEvent: String
    let isRunning: Bool
    let showOsc2: Bool
    let onPlay: () -> Void
    let onPanic: () -> Void
    let onSettings: () -> Void
    let onLoadWub: () -> Void
    let onWavetableChange: (String) -> Void

    @Binding var selectedWavetable: String
    let wavetablePresets: [String]
    @Binding var osc1FramePosition: Double
    @Binding var osc2FramePosition: Double
    @Binding var osc1Detune: Double
    @Binding var osc2Detune: Double
    @Binding var osc1Level: Double
    @Binding var osc2Level: Double
    @Binding var osc2Enabled: Bool
    @Binding var osc1Warp: Double
    @Binding var osc2Warp: Double
    @Binding var osc1Sync: Double
    @Binding var osc2Sync: Double
    @Binding var fmAmount: Double
    @Binding var osc3Enabled: Bool
    @Binding var osc3Detune: Double
    @Binding var osc3Level: Double
    @Binding var osc3FramePosition: Double
    @Binding var osc3Warp: Double
    @Binding var osc3Sync: Double
    @Binding var noiseLevel: Double
    @Binding var subLevel: Double
    @Binding var subWaveform: Int
    let frameMax: Double
    @Binding var attack: Double
    @Binding var decay: Double
    @Binding var sustain: Double
    @Binding var release: Double
    @Binding var filterCutoff: Double
    @Binding var filterResonance: Double
    @Binding var filterType: Int
    @Binding var filterEnvAttack: Double
    @Binding var filterEnvDecay: Double
    @Binding var filterEnvSustain: Double
    @Binding var filterEnvRelease: Double
    @Binding var filterEnvDepth: Double
    @Binding var filterDrive: Double
    @Binding var lfoRate: Double
    @Binding var lfoWaveform: Int
    @Binding var lfoDepth: Double
    @Binding var lfoDestination: Int
    @Binding var lfoSyncEnabled: Bool
    @Binding var lfoSyncDivision: Int
    @Binding var lfoPolarity: Int
    @Binding var lfoCurvePreset: Int
    @Binding var lfoCurveModel: CurveEditorModel
    @Binding var lfo2Rate: Double
    @Binding var lfo2Waveform: Int
    @Binding var lfo2SyncEnabled: Bool
    @Binding var lfo2SyncDivision: Int
    @Binding var modSource: [Int]
    @Binding var modDest: [Int]
    @Binding var modAmount: [Double]
    @Binding var modPolarity: [Int]
    @Binding var tempoBpm: Double
    @Binding var unisonCount: Int
    @Binding var unisonDetune: Double
    @Binding var unisonSpread: Double
    @Binding var distortionMode: Int
    @Binding var distortionDrive: Double
    @Binding var distortionMix: Double

    var body: some View {
        GeometryReader { proxy in
            let gap: CGFloat = 6
            // 幅に応じて列数を決める。固定高はやめ、中身に追従させてスクロールで吸収する。
            // これで右端クリップ・MOD のラベル縦潰れ・Osc の高さあふれを構造的に解消する。
            let columns = columnCount(for: proxy.size.width)

            VStack(spacing: gap) {
                TopControlBar(
                    isRunning: isRunning,
                    midiSummary: midiSummary,
                    lastEvent: lastEvent,
                    onPlay: onPlay,
                    onPanic: onPanic,
                    onSettings: onSettings,
                    onLoadWub: onLoadWub
                )

                ScrollView {
                    panelMasonry(columns: columns, gap: gap)
                        .padding(.bottom, 8)
                }
            }
        }
    }

    private func columnCount(for width: CGFloat) -> Int {
        if width < 760 { return 1 }
        if width < 1180 { return 2 }
        return 3
    }

    // パネルを列数ぶんの縦スタックへラウンドロビンで振り分ける簡易マソンリー。
    // 各パネルは列幅いっぱい・中身に応じた高さになり、はみ出しは縦スクロールで吸収する。
    private func panelMasonry(columns: Int, gap: CGFloat) -> some View {
        let items = orderedPanels
        return HStack(alignment: .top, spacing: gap) {
            ForEach(0..<columns, id: \.self) { col in
                VStack(spacing: gap) {
                    ForEach(Array(items.enumerated()), id: \.offset) { idx, panel in
                        if idx % columns == col {
                            panel
                        }
                    }
                }
                .frame(maxWidth: .infinity, alignment: .top)
            }
        }
    }

    // 論理順のパネル一覧。AnyView で型を揃え、ラウンドロビン分配で各列へ振り分ける。
    private var orderedPanels: [AnyView] {
        [
            AnyView(oscPanel),
            AnyView(scopePanel),
            AnyView(filterPanel),
            AnyView(envelopePanel),
            AnyView(modulationPanel),
            AnyView(matrixPanel),
            AnyView(distortionPanel)
        ]
    }

    private var oscPanel: some View {
        OscillatorPanel(
            engine: engine,
            selectedWavetable: $selectedWavetable,
            wavetablePresets: wavetablePresets,
            osc1FramePosition: $osc1FramePosition,
            osc2FramePosition: $osc2FramePosition,
            osc1Detune: $osc1Detune,
            osc2Detune: $osc2Detune,
            osc1Level: $osc1Level,
            osc2Level: $osc2Level,
            osc2Enabled: $osc2Enabled,
            osc1Warp: $osc1Warp,
            osc2Warp: $osc2Warp,
            osc1Sync: $osc1Sync,
            osc2Sync: $osc2Sync,
            fmAmount: $fmAmount,
            osc3Enabled: $osc3Enabled,
            osc3Detune: $osc3Detune,
            osc3Level: $osc3Level,
            osc3FramePosition: $osc3FramePosition,
            osc3Warp: $osc3Warp,
            osc3Sync: $osc3Sync,
            noiseLevel: $noiseLevel,
            subLevel: $subLevel,
            subWaveform: $subWaveform,
            frameMax: frameMax,
            onWavetableChange: onWavetableChange
        )
    }

    private var scopePanel: some View {
        ModulePanel(title: "Scope", subtitle: showOsc2 ? "All / Output / Osc" : "All / Output / Osc 1") {
            ScopePollingContainer(engine: engine, showOsc2: showOsc2)
                .frame(height: 200)
        }
    }

    private var filterPanel: some View {
        FilterPanel(
            engine: engine,
            filterCutoff: $filterCutoff,
            filterResonance: $filterResonance,
            filterType: $filterType,
            filterEnvDepth: $filterEnvDepth,
            filterDrive: $filterDrive
        )
    }

    private var envelopePanel: some View {
        EnvelopePanel(
            engine: engine,
            attack: $attack,
            decay: $decay,
            sustain: $sustain,
            release: $release,
            filterEnvAttack: $filterEnvAttack,
            filterEnvDecay: $filterEnvDecay,
            filterEnvSustain: $filterEnvSustain,
            filterEnvRelease: $filterEnvRelease
        )
    }

    private var modulationPanel: some View {
        ModulationPanel(
            engine: engine,
            lfoRate: $lfoRate,
            lfoWaveform: $lfoWaveform,
            lfoDepth: $lfoDepth,
            lfoDestination: $lfoDestination,
            lfoSyncEnabled: $lfoSyncEnabled,
            lfoSyncDivision: $lfoSyncDivision,
            lfoPolarity: $lfoPolarity,
            lfoCurvePreset: $lfoCurvePreset,
            lfoCurveModel: $lfoCurveModel,
            lfo2Rate: $lfo2Rate,
            lfo2Waveform: $lfo2Waveform,
            lfo2SyncEnabled: $lfo2SyncEnabled,
            lfo2SyncDivision: $lfo2SyncDivision,
            tempoBpm: $tempoBpm,
            unisonCount: $unisonCount,
            unisonDetune: $unisonDetune,
            unisonSpread: $unisonSpread
        )
    }

    private var matrixPanel: some View {
        ModMatrixPanel(engine: engine, modSource: $modSource, modDest: $modDest, modAmount: $modAmount, modPolarity: $modPolarity)
    }

    private var distortionPanel: some View {
        DistortionPanel(
            engine: engine,
            distortionMode: $distortionMode,
            distortionDrive: $distortionDrive,
            distortionMix: $distortionMix
        )
    }
}
