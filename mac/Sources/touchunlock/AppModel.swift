import AppKit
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
    @Published var host: String
    @Published var status: Status = .idle
    @Published var update: UpdateState = .idle
    @Published var hotKeyOn: Bool
    @Published var hotKeyTaken = false
    @Published var opensAtLogin: Bool

    private let store = Store()
    private let work = DispatchQueue(label: "touchunlock.work")
    private var hotKey: HotKey?
    private static let hotKeyDefault = "hotKey"

    init() {
        UserDefaults.standard.register(defaults: [Self.hotKeyDefault: true])
        host = (try? store.loadHost()).map(Self.shown) ?? ""
        hotKeyOn = UserDefaults.standard.bool(forKey: Self.hotKeyDefault)
        opensAtLogin = SMAppService.mainApp.status == .enabled
        publicKey = (try? store.loadKey()).flatMap { try? EnclaveKey.publicKey(blob: $0) }?.base64EncodedString()
        hotKey = HotKey { [weak self] in self?.unlock() }
        applyHotKey()
    }

    /// Without the port when it is the default one.
    private static func shown(_ host: HostPort) -> String {
        host.port == HostPort.defaultPort && !host.host.contains(":") ? host.host : host.description
    }

    var isWorking: Bool {
        if case .working = status { return true }
        return false
    }

    var pairCommand: String? {
        publicKey.map { "TouchUnlockService.exe pair \($0)" }
    }

    // MARK: Key

    func generateKey() {
        do {
            let key = try EnclaveKey.generate()
            try store.saveKey(key.blob)
            publicKey = key.publicKey.base64EncodedString()
            status = .done("密钥已生成。把公钥拿到 Windows 上配对")
        } catch {
            status = .failed(Self.message(error))
        }
    }

    func copy(_ text: String?) {
        guard let text else { return }
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(text, forType: .string)
        status = .done("已拷贝")
    }

    // MARK: Unlock

    /// Saves the address when it reads as one. Returns it.
    @discardableResult
    func saveHost() -> HostPort? {
        let text = host.trimmingCharacters(in: .whitespaces)
        guard !text.isEmpty else { return nil }
        do {
            let parsed = try HostPort(parsing: text)
            try store.saveHost(parsed)
            return parsed
        } catch {
            status = .failed(Self.message(error))
            return nil
        }
    }

    func unlock() {
        guard !isWorking else { return }
        guard publicKey != nil, let blob = try? store.loadKey() else {
            status = .failed("还没有密钥：先生成密钥并在 Windows 上配对")
            return
        }
        guard !host.trimmingCharacters(in: .whitespaces).isEmpty else {
            status = .failed("先填 Windows 的地址")
            return
        }
        guard let target = saveHost() else { return }
        status = .working("正在连接 \(target.host)…")
        work.async {
            let result: Status
            do {
                try Unlock.run(target: target) { message in
                    DispatchQueue.main.async { self.status = .working("请按 Touch ID") }
                    return try EnclaveKey.sign(message, blob: blob, reason: "解锁 Windows (\(target.host))")
                }
                result = .done("已解锁")
            } catch {
                result = .failed(Self.message(error))
            }
            DispatchQueue.main.async { self.status = result }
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
            status = .failed("设置登录时打开失败：\(error.localizedDescription)")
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
        let relaunch = Process()
        relaunch.executableURL = URL(fileURLWithPath: "/bin/sh")
        relaunch.arguments = ["-c", "sleep 1; /usr/bin/open \"$0\"", app.path]
        try? relaunch.run()
        NSApp.terminate(nil)
    }

    private static func message(_ error: Error) -> String {
        (error as? TUError)?.message ?? error.localizedDescription
    }
}
