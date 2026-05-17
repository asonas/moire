import CoreMIDI
import Foundation

/// CoreMIDI クライアント + 入力ポートを所有し、検出された全ソースを購読する。
/// ノートメッセージを `onNoteOn` / `onNoteOff` クロージャ経由で MainActor に流す。
/// CoreMIDI のコールバックは MIDI thread 上で発火するため、クロージャ呼び出しは
/// `Task { @MainActor in ... }` を介して MainActor に渡す。
@MainActor
final class MIDIInputManager {
    private var client: MIDIClientRef = 0
    private var inputPort: MIDIPortRef = 0
    private var connectedSources: [MIDIEndpointRef] = []

    var onNoteOn: ((UInt8, UInt8) -> Void)?
    var onNoteOff: ((UInt8) -> Void)?

    private(set) var sourceCount: Int = 0
    private(set) var lastError: String?

    func start() {
        let clientName = "Moire MIDI Client" as CFString
        var status = MIDIClientCreateWithBlock(clientName, &client) { [weak self] _ in
            _ = self
        }
        guard status == noErr else {
            lastError = "MIDIClientCreate failed (\(status))"
            return
        }

        let portName = "Moire Input" as CFString
        status = MIDIInputPortCreateWithBlock(client, portName, &inputPort) { [weak self] packetList, _ in
            self?.parsePacketList(packetList)
        }
        guard status == noErr else {
            lastError = "MIDIInputPortCreate failed (\(status))"
            return
        }

        let count = MIDIGetNumberOfSources()
        sourceCount = count
        for i in 0..<count {
            let source = MIDIGetSource(i)
            let connectStatus = MIDIPortConnectSource(inputPort, source, nil)
            if connectStatus == noErr {
                connectedSources.append(source)
            }
        }
    }

    func stop() {
        for source in connectedSources {
            MIDIPortDisconnectSource(inputPort, source)
        }
        connectedSources.removeAll()
        if inputPort != 0 {
            MIDIPortDispose(inputPort)
            inputPort = 0
        }
        if client != 0 {
            MIDIClientDispose(client)
            client = 0
        }
        sourceCount = 0
    }

    nonisolated private func parsePacketList(_ packetList: UnsafePointer<MIDIPacketList>) {
        var packet = packetList.pointee.packet
        let numPackets = packetList.pointee.numPackets
        for _ in 0..<numPackets {
            withUnsafePointer(to: packet.data) { dataPtr in
                let raw = UnsafeRawPointer(dataPtr).assumingMemoryBound(to: UInt8.self)
                let length = Int(packet.length)
                var i = 0
                while i < length {
                    let status = raw[i] & 0xF0
                    if status == 0x90 && i + 2 < length {
                        let note = raw[i + 1]
                        let velocity = raw[i + 2]
                        if velocity == 0 {
                            self.dispatchNoteOff(note)
                        } else {
                            self.dispatchNoteOn(note, velocity: velocity)
                        }
                        i += 3
                    } else if status == 0x80 && i + 2 < length {
                        let note = raw[i + 1]
                        self.dispatchNoteOff(note)
                        i += 3
                    } else if status == 0xC0 || status == 0xD0 {
                        i += 2
                    } else {
                        i += 3
                    }
                }
            }
            packet = MIDIPacketNext(&packet).pointee
        }
    }

    nonisolated private func dispatchNoteOn(_ note: UInt8, velocity: UInt8) {
        Task { @MainActor [weak self] in
            self?.onNoteOn?(note, velocity)
        }
    }

    nonisolated private func dispatchNoteOff(_ note: UInt8) {
        Task { @MainActor [weak self] in
            self?.onNoteOff?(note)
        }
    }
}
