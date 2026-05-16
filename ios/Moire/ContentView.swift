import SwiftUI

struct ContentView: View {
    @State private var engine = AudioEngine()
    @State private var isPlaying = false
    @State private var frequency: Double = 440
    @State private var errorMessage: String?

    var body: some View {
        VStack(spacing: 32) {
            Text("Moire")
                .font(.largeTitle)
                .bold()

            VStack(spacing: 8) {
                Text("\(Int(frequency)) Hz")
                    .font(.system(size: 48, weight: .medium, design: .monospaced))
                Slider(value: $frequency, in: 110...1760, step: 1) {
                    Text("Frequency")
                } onEditingChanged: { _ in
                    engine.setFrequency(frequency)
                }
                .padding(.horizontal)
            }

            Button(action: togglePlay) {
                Text(isPlaying ? "Stop" : "Play")
                    .font(.title2)
                    .frame(width: 160, height: 60)
                    .background(isPlaying ? Color.red : Color.accentColor)
                    .foregroundStyle(.white)
                    .clipShape(RoundedRectangle(cornerRadius: 14))
            }

            if let errorMessage {
                Text(errorMessage)
                    .foregroundStyle(.red)
                    .font(.caption)
                    .multilineTextAlignment(.center)
                    .padding(.horizontal)
            }
        }
        .padding()
    }

    private func togglePlay() {
        if isPlaying {
            engine.stop()
            isPlaying = false
        } else {
            do {
                engine.setFrequency(frequency)
                try engine.start()
                isPlaying = true
                errorMessage = nil
            } catch {
                errorMessage = "Failed to start audio: \(error.localizedDescription)"
            }
        }
    }
}

#Preview {
    ContentView()
}
