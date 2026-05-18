import CoreMIDI
import Foundation
import Observation

/// CoreMIDI クライアント + 入力ポートを所有し、検出された全ソースを購読する。
/// ノートメッセージを `onNoteOn` / `onNoteOff` クロージャ経由で MainActor に流す。
/// CoreMIDI のコールバックは MIDI thread 上で発火するため、クロージャ呼び出しは
/// `Task { @MainActor in ... }` を介して MainActor に渡す。
///
/// ホットプラグ対応: `MIDIClientCreateWithBlock` の notify block で
/// `msgObjectAdded` / `msgObjectRemoved` を捕捉し、デバイスが接続/切断されるたびに
/// `MIDIPortConnectSource` / `MIDIPortDisconnectSource` を動的に呼ぶ。
@MainActor
@Observable
final class MIDIInputManager {
    @ObservationIgnored private var client: MIDIClientRef = 0
    @ObservationIgnored private var inputPort: MIDIPortRef = 0
    @ObservationIgnored private var connectedSources: [MIDIEndpointRef: String] = [:]

    @ObservationIgnored var onNoteOn: ((UInt8, UInt8) -> Void)?
    @ObservationIgnored var onNoteOff: ((UInt8) -> Void)?

    private(set) var sourceNames: [String] = []
    private(set) var lastError: String?

    var sourceCount: Int { sourceNames.count }

    func start() {
        let clientName = "Moire MIDI Client" as CFString
        var status = MIDIClientCreateWithBlock(clientName, &client) { [weak self] notificationPtr in
            self?.handleNotification(notificationPtr)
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
        for i in 0..<count {
            connectSource(MIDIGetSource(i))
        }
    }

    func stop() {
        for (source, _) in connectedSources {
            MIDIPortDisconnectSource(inputPort, source)
        }
        connectedSources.removeAll()
        sourceNames.removeAll()
        if inputPort != 0 {
            MIDIPortDispose(inputPort)
            inputPort = 0
        }
        if client != 0 {
            MIDIClientDispose(client)
            client = 0
        }
    }

    private func connectSource(_ source: MIDIEndpointRef) {
        guard source != 0, connectedSources[source] == nil else { return }
        let status = MIDIPortConnectSource(inputPort, source, nil)
        guard status == noErr else {
            lastError = "MIDIPortConnectSource failed (\(status))"
            return
        }
        let name = Self.endpointName(source)
        connectedSources[source] = name
        refreshSourceNames()
    }

    private func disconnectSource(_ source: MIDIEndpointRef) {
        guard connectedSources[source] != nil else { return }
        MIDIPortDisconnectSource(inputPort, source)
        connectedSources.removeValue(forKey: source)
        refreshSourceNames()
    }

    private func refreshSourceNames() {
        sourceNames = connectedSources.values.sorted()
    }

    private static func endpointName(_ endpoint: MIDIEndpointRef) -> String {
        var nameRef: Unmanaged<CFString>?
        let status = MIDIObjectGetStringProperty(endpoint, kMIDIPropertyDisplayName, &nameRef)
        if status == noErr, let cf = nameRef?.takeRetainedValue() {
            let s = cf as String
            if !s.isEmpty { return s }
        }
        // フォールバック: kMIDIPropertyName
        var fallbackRef: Unmanaged<CFString>?
        let fallback = MIDIObjectGetStringProperty(endpoint, kMIDIPropertyName, &fallbackRef)
        if fallback == noErr, let cf = fallbackRef?.takeRetainedValue() {
            return cf as String
        }
        return "Unknown"
    }

    nonisolated private func handleNotification(_ notificationPtr: UnsafePointer<MIDINotification>) {
        let messageID = notificationPtr.pointee.messageID
        switch messageID {
        case .msgObjectAdded, .msgObjectRemoved:
            let info = notificationPtr.withMemoryRebound(
                to: MIDIObjectAddRemoveNotification.self,
                capacity: 1
            ) { $0.pointee }
            guard info.childType == .source else { return }
            let endpoint = info.child
            let isAdded = messageID == .msgObjectAdded
            Task { @MainActor [weak self] in
                guard let self else { return }
                if isAdded {
                    self.connectSource(endpoint)
                } else {
                    self.disconnectSource(endpoint)
                }
            }
        default:
            break
        }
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
