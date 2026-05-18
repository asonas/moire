import SwiftUI
import UIKit

/// 外部キーボードのキー押下/離しを `pressesBegan` / `pressesEnded` で捕捉する UIView ホスト。
/// SwiftUI の `.onKeyPress` は iPadOS では Full Keyboard Access が有効でないとイベントが流れないため、
/// UIResponder 系の API を直接使うことで設定に依存せず動作させる。
struct HardwareKeyboardCapture: UIViewRepresentable {
    var onKeyDown: (String) -> Void
    var onKeyUp: (String) -> Void

    func makeUIView(context: Context) -> KeyCaptureView {
        let view = KeyCaptureView()
        view.onKeyDown = onKeyDown
        view.onKeyUp = onKeyUp
        return view
    }

    func updateUIView(_ view: KeyCaptureView, context: Context) {
        view.onKeyDown = onKeyDown
        view.onKeyUp = onKeyUp
    }
}

final class KeyCaptureView: UIView {
    var onKeyDown: ((String) -> Void)?
    var onKeyUp: ((String) -> Void)?

    override var canBecomeFirstResponder: Bool { true }

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = .clear
        isUserInteractionEnabled = true
    }

    required init?(coder: NSCoder) {
        super.init(coder: coder)
    }

    override func didMoveToWindow() {
        super.didMoveToWindow()
        if window != nil {
            DispatchQueue.main.async { [weak self] in
                self?.becomeFirstResponder()
            }
        }
    }

    override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        let handled = dispatch(presses, isDown: true)
        if !handled {
            super.pressesBegan(presses, with: event)
        }
    }

    override func pressesEnded(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        let handled = dispatch(presses, isDown: false)
        if !handled {
            super.pressesEnded(presses, with: event)
        }
    }

    override func pressesCancelled(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        // キャンセルは noteOff 扱いにしてハングノートを防ぐ
        _ = dispatch(presses, isDown: false)
        super.pressesCancelled(presses, with: event)
    }

    private func dispatch(_ presses: Set<UIPress>, isDown: Bool) -> Bool {
        var handled = false
        for press in presses {
            guard let key = press.key else { continue }
            let chars = key.charactersIgnoringModifiers
            guard !chars.isEmpty else { continue }
            if isDown {
                onKeyDown?(chars)
            } else {
                onKeyUp?(chars)
            }
            handled = true
        }
        return handled
    }
}
