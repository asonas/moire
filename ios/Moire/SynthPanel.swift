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
            let totalHeight = proxy.size.height
            let topHeight: CGFloat = 48
            let gap: CGFloat = 6
            let availableRows = max(0, totalHeight - topHeight - gap)
            let upperHeight = floor(availableRows * 0.51)
            let lowerHeight = availableRows - upperHeight - gap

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

                if proxy.size.width < 900 {
                    compactLayout
                } else {
                    VStack(spacing: gap) {
                        upperRow
                            .frame(height: upperHeight)
                        lowerRow
                            .frame(height: lowerHeight)
                    }
                }
            }
        }
    }

    private var upperRow: some View {
        HStack(spacing: 6) {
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
            .frame(maxWidth: .infinity)
            .layoutPriority(2)

            ModulePanel(title: "Scope", subtitle: showOsc2 ? "All / Output / Osc" : "All / Output / Osc 1") {
                ScopePollingContainer(engine: engine, showOsc2: showOsc2)
            }
            .frame(maxWidth: .infinity)
            .layoutPriority(4)

            FilterPanel(
                engine: engine,
                filterCutoff: $filterCutoff,
                filterResonance: $filterResonance,
                filterType: $filterType,
                filterEnvDepth: $filterEnvDepth,
                filterDrive: $filterDrive
            )
            .frame(maxWidth: .infinity)
            .layoutPriority(2)
        }
    }

    private var lowerRow: some View {
        HStack(spacing: 6) {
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
            .frame(maxWidth: .infinity)
            .layoutPriority(3)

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
            .frame(maxWidth: .infinity)
            .layoutPriority(4)

            ModMatrixPanel(engine: engine, modSource: $modSource, modDest: $modDest, modAmount: $modAmount, modPolarity: $modPolarity)
                .frame(maxWidth: .infinity)
                .layoutPriority(3)

            DistortionPanel(
                engine: engine,
                distortionMode: $distortionMode,
                distortionDrive: $distortionDrive,
                distortionMix: $distortionMix
            )
            .frame(maxWidth: .infinity)
            .layoutPriority(2)
        }
    }

    private var compactLayout: some View {
        ScrollView {
            VStack(spacing: 6) {
                ModulePanel(title: "Scope") {
                    ScopePollingContainer(engine: engine, showOsc2: showOsc2)
                        .frame(height: 230)
                }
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
                FilterPanel(engine: engine, filterCutoff: $filterCutoff, filterResonance: $filterResonance, filterType: $filterType, filterEnvDepth: $filterEnvDepth, filterDrive: $filterDrive)
                EnvelopePanel(engine: engine, attack: $attack, decay: $decay, sustain: $sustain, release: $release, filterEnvAttack: $filterEnvAttack, filterEnvDecay: $filterEnvDecay, filterEnvSustain: $filterEnvSustain, filterEnvRelease: $filterEnvRelease)
                ModulationPanel(engine: engine, lfoRate: $lfoRate, lfoWaveform: $lfoWaveform, lfoDepth: $lfoDepth, lfoDestination: $lfoDestination, lfoSyncEnabled: $lfoSyncEnabled, lfoSyncDivision: $lfoSyncDivision, lfoPolarity: $lfoPolarity, lfoCurvePreset: $lfoCurvePreset, lfoCurveModel: $lfoCurveModel, lfo2Rate: $lfo2Rate, lfo2Waveform: $lfo2Waveform, lfo2SyncEnabled: $lfo2SyncEnabled, lfo2SyncDivision: $lfo2SyncDivision, tempoBpm: $tempoBpm, unisonCount: $unisonCount, unisonDetune: $unisonDetune, unisonSpread: $unisonSpread)
                ModMatrixPanel(engine: engine, modSource: $modSource, modDest: $modDest, modAmount: $modAmount, modPolarity: $modPolarity)
                DistortionPanel(engine: engine, distortionMode: $distortionMode, distortionDrive: $distortionDrive, distortionMix: $distortionMix)
            }
        }
    }
}
