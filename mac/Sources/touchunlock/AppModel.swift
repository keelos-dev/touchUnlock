import AppKit
import CoreGraphics
import Foundation
import ServiceManagement
import TouchUnlockCore

/// What the window and the menu bar item show and do. Everything here runs on the main
/// thread; the network and Touch ID run on `work` and report back.
final class AppModel: ObservableObject {
    enum Status: Equatable {
        case idle
        case working(String)
        case done(String)
        case failed(String)
    }

    enum UpdateState {
        case idle
        case checking
        case upToDate
        case found(Updater.Found)
        case installing(Updater.Found)
        case installed(Updater.Found)
        case failed(String)
    }

    @Published var publicKey: String?
    @Published var touchID = EnclaveKey.touchIDState()
    /// The PC this Mac unlocks, once paired (or once its address was entered by hand).
    @Published var paired: HostPort?
    @Published var pcName: String?
    /// The unpaired PCs the last search found.
    @Published var found: [Discovery.Found] = []
    @Published var searching = false
    @Published var hasSearched = false
    /// The address field of pairing by hand.
    @Published var host: String
    @Published var status: Status = .idle
    @Published var update: UpdateState = .idle
    @Published var hotKeyOn: Bool
    @Published var hotKeyTaken = false
    /// Touch ID comes up by itself when somebody is at the paired PC's lock screen.
    @Published var autoPromptOn: Bool
    @Published var opensAtLogin: Bool

    private let store = Store()
    private let work = DispatchQueue(label: "touchunlock.work")
    private var hotKey: HotKey?
    private var wakeListener: WakeListener?
    private var lastWake = Date.distantPast
    private static let hotKeyDefault = "hotKey"
    private static let autoPromptDefault = "autoPrompt"

    init() {
        UserDefaults.standard.register(defaults: [Self.hotKeyDefault: true, Self.autoPromptDefault: true])
        autoPromptOn = UserDefaults.standard.bool(forKey: Self.autoPromptDefault)
        let saved = try? store.loadHost()
        paired = saved
        pcName = store.loadName()
        host = saved.map(Self.shown) ?? ""
        hotKeyOn = UserDefaults.standard.bool(forKey: Self.hotKeyDefault)
        opensAtLogin = SMAppService.mainApp.status == .enabled
        publicKey = (try? store.loadKey()).flatMap { try? EnclaveKey.publicKey(blob: $0) }?.base64EncodedString()
        hotKey = HotKey { [weak self] in self?.unlock() }
        applyAutoPrompt()
        // (the user comes back from System Settings with a fingerprint enrolled)
        NotificationCenter.default.addObserver(forName: NSApplication.didBecomeActiveNotification,
                                               object: nil, queue: .main) { [weak self] _ in
            self?.touchID = EnclaveKey.touchIDState()
        }
        applyHotKey()
    }

    /// Without the port when it is the default one.
    static func shown(_ host: HostPort) -> String {
        host.port == HostPort.defaultPort && !host.host.contains(":") ? host.host : host.description
    }

    var isWorking: Bool {
        if case .working = status { return true }
        return false
    }

    /// Pairing makes the key when there is none, which needs Touch ID to be set up.
    var canPair: Bool {
        publicKey != nil || touchID == .ready
    }

    var pairCommand: String? {
        publicKey.map { "TouchUnlockService.exe pair \($0)" }
    }

    // MARK: Key

    /// A new key. The PC paired with the old one no longer accepts this Mac.
    func generateKey() {
        do {
            let hadKey = publicKey != nil
            let key = try EnclaveKey.generate()
            try store.saveKey(key.blob)
            publicKey = key.publicKey.base64EncodedString()
            if hadKey {
                forgetPC()
                status = .done(tr("密钥换好了。先在 Windows 的 touchUnlock 里点「删除配对」，再重新配对"))
            } else {
                status = .idle
            }
        } catch {
            status = .failed(Self.message(error))
        }
    }

    /// The key's public half, made first if there is none yet (that takes no Touch ID).
    private func ensureKey() throws -> Data {
        if publicKey == nil {
            let key = try EnclaveKey.generate()
            try store.saveKey(key.blob)
            publicKey = key.publicKey.base64EncodedString()
        }
        return try EnclaveKey.publicKey(blob: store.loadKey())
    }

    func openTouchIDSettings() {
        // System Settings > Touch ID & Password
        if let url = URL(string: "x-apple.systempreferences:com.apple.Touch-ID-Settings.extension") {
            NSWorkspace.shared.open(url)
        }
    }

    // MARK: Find and pair

    func search() {
        guard !searching else { return }
        searching = true
        work.async {
            let found = Discovery.unpaired()
            DispatchQueue.main.async {
                self.found = found
                self.searching = false
                self.hasSearched = true
            }
        }
    }

    func pair(with pc: Discovery.Found) {
        pair(target: HostPort(host: pc.address), name: pc.name)
    }

    /// Pairing with the address typed in by hand.
    func pairWithTypedAddress() {
        do {
            pair(target: try HostPort(parsing: host), name: nil)
        } catch {
            status = .failed(Self.message(error))
        }
    }

    private func pair(target: HostPort, name: String?) {
        guard !isWorking else { return }
        let publicKey: Data
        do {
            publicKey = try ensureKey()
        } catch {
            status = .failed(Self.message(error))
            return
        }
        let shownName = name ?? target.host
        let code = Discovery.code(of: publicKey)
        let macName = Host.current().localizedName ?? "Mac"
        status = .working(tr("正在连接 \(shownName)…"))
        work.async {
            var result: Result<Void, Error> = .success(())
            do {
                try Pairing.run(target: target, publicKey: publicKey, macName: macName) {
                    DispatchQueue.main.async {
                        self.status = .working(tr("请在 \(shownName) 上点「确定」。配对码 \(code)"))
                    }
                }
            } catch {
                result = .failure(error)
            }
            DispatchQueue.main.async {
                switch result {
                case .success:
                    self.remember(target, name: name)
                    self.status = .done(tr("配对好了。\(shownName) 锁屏后就可以用 Touch ID 解锁"))
                case .failure(let error):
                    self.status = .failed(Self.message(error))
                }
            }
        }
    }

    private func remember(_ target: HostPort, name: String?) {
        do {
            try store.saveHost(target)
            try store.saveName(name)
            paired = target
            pcName = name
            host = Self.shown(target)
            found = []
        } catch {
            status = .failed(Self.message(error))
        }
    }

    /// For a PC that was paired by the command on Windows: only its address is kept.
    func useTypedAddress() {
        do {
            remember(try HostPort(parsing: host), name: nil)
            status = .idle
        } catch {
            status = .failed(Self.message(error))
        }
    }

    /// Forgets the PC on this Mac. (The PC keeps the key until `unpair` is run there.)
    func forgetPC() {
        store.clearHost()
        paired = nil
        pcName = nil
        host = ""
        hasSearched = false
        status = .idle
    }

    func copy(_ text: String?) {
        guard let text else { return }
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(text, forType: .string)
        status = .done(tr("已拷贝"))
    }

    // MARK: Unlock

    // MARK: Touch ID by itself

    func setAutoPrompt(_ on: Bool) {
        autoPromptOn = on
        UserDefaults.standard.set(on, forKey: Self.autoPromptDefault)
        applyAutoPrompt()
    }

    private func applyAutoPrompt() {
        if autoPromptOn {
            if wakeListener == nil {
                wakeListener = WakeListener { [weak self] keyID in self?.woken(by: keyID) }
            }
        } else {
            wakeListener = nil
        }
    }

    /// Somebody is at a PC's lock screen. Touch ID comes up only for the PC paired with this
    /// Mac's key, while this Mac itself is in use.
    private func woken(by keyID: String) {
        guard paired != nil, !isWorking, Date().timeIntervalSince(lastWake) > 3,
              let key = publicKey.flatMap({ Data(base64Encoded: $0) }),
              keyID == Discovery.keyID(of: key),
              !Self.screenIsLocked() else {
            return
        }
        lastWake = Date()
        unlock(asked: false)
    }

    private static func screenIsLocked() -> Bool {
        let session = CGSessionCopyCurrentDictionary() as? [String: Any]
        return session?["CGSSessionScreenIsLocked"] as? Bool ?? false
    }

    /// `asked`: the user asked for it here. Otherwise the PC did (`woken`), and what is no
    /// news to the user is not shown: the PC not locked (any more), not reachable, or tired
    /// of waiting for a Touch ID nobody gave.
    func unlock(asked: Bool = true) {
        guard !isWorking else { return }
        guard let target = paired, let blob = try? store.loadKey() else {
            if asked {
                status = .failed(tr("还没有配对：先打开 touchUnlock 选一台 Windows 配对"))
            }
            return
        }
        let before = status
        let shownName = pcName ?? target.host
        status = .working(tr("正在连接 \(shownName)…"))
        work.async {
            let result: Status
            do {
                try Unlock.run(store: self.store) { message, cancellation in
                    DispatchQueue.main.async { self.status = .working(tr("请按 Touch ID")) }
                    return try EnclaveKey.sign(message, blob: blob, reason: tr("解锁 \(shownName)"),
                                            cancellation: cancellation)
                }
                result = .done(tr("已解锁"))
            } catch let error as TUError where !asked && (error.unreachable || error == TUError.server(code: "not-locked")
                                                       || error == TUError.server(code: "bad-request")) {
                result = before
            } catch {
                result = .failed(Self.message(error))
            }
            DispatchQueue.main.async {
                // (the address may have been found anew)
                self.paired = (try? self.store.loadHost()) ?? self.paired
                self.status = result
            }
        }
    }

    // MARK: Settings

    func setHotKey(_ on: Bool) {
        hotKeyOn = on
        UserDefaults.standard.set(on, forKey: Self.hotKeyDefault)
        applyHotKey()
    }

    private func applyHotKey() {
        if hotKeyOn {
            hotKeyTaken = hotKey?.register() == false
        } else {
            hotKey?.unregister()
            hotKeyTaken = false
        }
    }

    func setOpensAtLogin(_ on: Bool) {
        do {
            if on {
                try SMAppService.mainApp.register()
            } else {
                try SMAppService.mainApp.unregister()
            }
        } catch {
            status = .failed(tr("设置登录时打开失败：\(error.localizedDescription)"))
        }
        opensAtLogin = SMAppService.mainApp.status == .enabled
    }

    // MARK: Updates

    func checkForUpdates() {
        if case .checking = update { return }
        if case .installing = update { return }
        update = .checking
        work.async {
            let state: UpdateState
            do {
                state = try Updater.check(pre: false).map(UpdateState.found) ?? .upToDate
            } catch {
                state = .failed(Self.message(error))
            }
            DispatchQueue.main.async { self.update = state }
        }
    }

    func install(_ found: Updater.Found) {
        update = .installing(found)
        work.async {
            let state: UpdateState
            do {
                try Updater.install(found)
                state = .installed(found)
            } catch {
                state = .failed(Self.message(error))
            }
            DispatchQueue.main.async { self.update = state }
        }
    }

    /// Starts the app that is in this one's place now, and ends this one.
    func restart() {
        guard let app = try? Updater.runningApp() else { return }
        // A helper waits until this process is gone, then opens the app: opened while this
        // one still runs, the system would only bring this one to the front.
        let relaunch = Process()
        relaunch.executableURL = URL(fileURLWithPath: "/bin/sh")
        relaunch.arguments = ["-c", "while /bin/kill -0 \"$1\" 2>/dev/null; do /bin/sleep 0.2; done; /usr/bin/open \"$0\"",
                              app.path, String(getpid())]
        do {
            try relaunch.run()
        } catch {
            update = .failed(tr("没能重新打开：\(error.localizedDescription)。请手动退出再打开"))
            return
        }
        // Not NSApp.terminate: with the update's sheet up, AppKit ignores it (0.2 stayed
        // open, user 2026-12-09). There is nothing to save.
        exit(0)
    }

    private static func message(_ error: Error) -> String {
        (error as? TUError)?.message ?? error.localizedDescription
    }
}
