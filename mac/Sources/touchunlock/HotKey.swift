import Carbon.HIToolbox

/// The system-wide shortcut ⌃⌥U (Carbon's hot keys need no permission from the user).
final class HotKey {
    static let label = "⌃⌥U"
    private static var action: (() -> Void)?

    private var hotKey: EventHotKeyRef?
    private var handler: EventHandlerRef?

    init(action: @escaping () -> Void) {
        HotKey.action = action
    }

    var isRegistered: Bool { hotKey != nil }

    /// False when another program holds the shortcut.
    @discardableResult
    func register() -> Bool {
        guard hotKey == nil else { return true }
        if handler == nil {
            var spec = EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyPressed))
            InstallEventHandler(GetApplicationEventTarget(), { _, _, _ in
                HotKey.action?()
                return noErr
            }, 1, &spec, nil, &handler)
        }
        let id = EventHotKeyID(signature: OSType(0x5455_4E4C), id: 1)  // 'TUNL'
        let status = RegisterEventHotKey(UInt32(kVK_ANSI_U), UInt32(controlKey | optionKey), id,
                                         GetApplicationEventTarget(), 0, &hotKey)
        return status == noErr && hotKey != nil
    }

    func unregister() {
        if let hotKey {
            UnregisterEventHotKey(hotKey)
        }
        hotKey = nil
    }
}
