import SwiftUI

struct ContentView: View {
    @State private var engine = AudioEngine()
    @State private var midiManager = MIDIInputManager()
    @State private var lastEvent: String = "待機中"
    @State private var errorMessage: String?

    private let pianoNotes: [(label: String, midi: UInt8)] = [
        ("C4", 60), ("D4", 62), ("E4", 64), ("F4", 65),
        ("G4", 67), ("A4", 69), ("B4", 71), ("C5", 72)
    ]

    var body: some View {
        VStack(spacing: 28) {
            Text("Moire")
                .font(.largeTitle)
                .bold()

            VStack(spacing: 4) {
                Text("MIDI sources: \(midiManager.sourceCount)")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                Text(lastEvent)
                    .font(.system(size: 18, weight: .medium, design: .monospaced))
            }

            HStack(spacing: 6) {
                ForEach(pianoNotes, id: \.midi) { note in
                    PianoKey(
                        label: note.label,
                        midi: note.midi,
                        onNoteOn: { midi in
                            engine.noteOn(midi: midi, velocity: 100)
                            lastEvent = "ON  \(note.label) (\(midi))"
                        },
                        onNoteOff: { midi in
                            engine.noteOff(midi: midi)
                            lastEvent = "OFF \(note.label) (\(midi))"
                        }
                    )
                }
            }
            .padding(.horizontal)

            Button("Panic (all notes off)") {
                engine.allNotesOff()
                lastEvent = "ALL OFF"
            }
            .buttonStyle(.bordered)

            if let errorMessage {
                Text(errorMessage)
                    .foregroundStyle(.red)
                    .font(.caption)
                    .multilineTextAlignment(.center)
                    .padding(.horizontal)
            }
        }
        .padding()
        .onAppear {
            do {
                try engine.start()
            } catch {
                errorMessage = "Failed to start audio: \(error.localizedDescription)"
            }
            midiManager.onNoteOn = { midi, velocity in
                engine.noteOn(midi: midi, velocity: velocity)
                lastEvent = "MIDI ON  \(midi) v\(velocity)"
            }
            midiManager.onNoteOff = { midi in
                engine.noteOff(midi: midi)
                lastEvent = "MIDI OFF \(midi)"
            }
            midiManager.start()
        }
        .onDisappear {
            midiManager.stop()
            engine.stop()
        }
    }
}

struct PianoKey: View {
    let label: String
    let midi: UInt8
    let onNoteOn: (UInt8) -> Void
    let onNoteOff: (UInt8) -> Void

    @State private var isPressed = false

    var body: some View {
        Text(label)
            .font(.system(size: 14, weight: .medium, design: .monospaced))
            .frame(width: 44, height: 120)
            .background(isPressed ? Color.accentColor : Color(.systemGray6))
            .foregroundStyle(isPressed ? .white : .primary)
            .clipShape(RoundedRectangle(cornerRadius: 8))
            .gesture(
                DragGesture(minimumDistance: 0)
                    .onChanged { _ in
                        if !isPressed {
                            isPressed = true
                            onNoteOn(midi)
                        }
                    }
                    .onEnded { _ in
                        if isPressed {
                            isPressed = false
                            onNoteOff(midi)
                        }
                    }
            )
    }
}

#Preview {
    ContentView()
}
