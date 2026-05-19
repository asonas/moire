import SwiftUI

struct SettingsView: View {
    let midiManager: MIDIInputManager
    let isRunning: Bool
    let lastEvent: String
    @Binding var baseOctave: Int
    let onPanic: () -> Void

    @Environment(\.dismiss) private var dismiss

    var body: some View {
        NavigationStack {
            Form {
                Section("Audio") {
                    LabeledContent("Engine", value: isRunning ? "Running" : "Stopped")
                    LabeledContent("Format", value: "48 kHz / Stereo")
                }

                Section("MIDI") {
                    if midiManager.sourceNames.isEmpty {
                        Text("No MIDI sources")
                            .foregroundStyle(.secondary)
                    } else {
                        ForEach(midiManager.sourceNames, id: \.self) { name in
                            Text(name)
                        }
                    }
                    if let error = midiManager.lastError {
                        Text(error)
                            .foregroundStyle(.red)
                    }
                }

                Section("Performance") {
                    Stepper("Base octave: C\(baseOctave)", value: $baseOctave, in: -1...9)
                    LabeledContent("Last event", value: lastEvent)
                    Button("Panic (all notes off)", role: .destructive, action: onPanic)
                }

                Section("Keyboard") {
                    Text("White keys: a s d f g h j k")
                    Text("Black keys: w e t y u")
                    Text("Octave: z / x")
                }
            }
            .navigationTitle("Settings")
            .toolbar {
                ToolbarItem(placement: .topBarTrailing) {
                    Button("Done") { dismiss() }
                }
            }
        }
    }
}
