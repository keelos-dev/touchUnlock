import SwiftUI
import TouchUnlockCore

struct TouchUnlockApp: App {
    @StateObject private var model = AppModel()

    var body: some Scene {
        Window("touchUnlock", id: "main") {
            MainView()
                .environmentObject(model)
        }
        .windowResizability(.contentSize)
        .commands {
            CommandGroup(after: .appInfo) {
                Button("检查更新…") { model.checkForUpdates() }
            }
            CommandGroup(replacing: .newItem) {}
        }

        MenuBarExtra("touchUnlock", systemImage: "lock.open") {
            MenuBarMenu()
                .environmentObject(model)
        }
    }
}

struct MenuBarMenu: View {
    @EnvironmentObject private var model: AppModel
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        Button("解锁 Windows") { model.unlock() }
            .disabled(model.isWorking)
        if case .failed(let why) = model.status {
            Text(why)
        }
        Divider()
        Button("打开 touchUnlock") { showWindow() }
        Button("检查更新…") {
            showWindow()
            model.checkForUpdates()
        }
        Divider()
        Button("退出") { NSApp.terminate(nil) }
    }

    private func showWindow() {
        openWindow(id: "main")
        NSApp.activate(ignoringOtherApps: true)
    }
}

struct MainView: View {
    @EnvironmentObject private var model: AppModel
    @State private var confirmsNewKey = false

    var body: some View {
        VStack(alignment: .leading, spacing: 18) {
            step(1, "这台 Mac 的密钥") { keySection }
            step(2, "Windows 的地址") {
                TextField("例如 192.168.1.20 或 my-pc.local", text: $model.host)
                    .textFieldStyle(.roundedBorder)
                    .onSubmit { model.saveHost() }
            }
            step(3, "解锁") { unlockSection }
            Divider()
            settings
        }
        .padding(22)
        .frame(width: 460)
        .sheet(isPresented: updateSheetShown) {
            UpdateSheet()
                .environmentObject(model)
        }
        .confirmationDialog("重新生成密钥？", isPresented: $confirmsNewKey) {
            Button("重新生成", role: .destructive) { model.generateKey() }
        } message: {
            Text("旧密钥马上作废，要在 Windows 上用新公钥重新配对。")
        }
    }

    private func step<Content: View>(_ number: Int, _ title: String,
                                     @ViewBuilder content: () -> Content) -> some View {
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            Text("\(number)")
                .font(.system(size: 13, weight: .semibold, design: .rounded))
                .foregroundColor(.white)
                .frame(width: 22, height: 22)
                .background(Circle().fill(Color.accentColor))
            VStack(alignment: .leading, spacing: 8) {
                Text(title).font(.headline)
                content()
            }
        }
    }

    @ViewBuilder private var keySection: some View {
        if let key = model.publicKey {
            Text(key)
                .font(.system(size: 11, design: .monospaced))
                .lineLimit(nil)
                .fixedSize(horizontal: false, vertical: true)
                .textSelection(.enabled)
                .padding(8)
                .frame(maxWidth: .infinity, alignment: .leading)
                .background(RoundedRectangle(cornerRadius: 6).fill(Color(nsColor: .textBackgroundColor)))
                .overlay(RoundedRectangle(cornerRadius: 6).stroke(Color(nsColor: .separatorColor)))
            Text("在 Windows 的管理员终端运行配对命令，只需要做一次。")
                .font(.callout)
                .foregroundColor(.secondary)
            HStack {
                Button("拷贝配对命令") { model.copy(model.pairCommand) }
                Button("拷贝公钥") { model.copy(model.publicKey) }
                Spacer()
                Button("重新生成…") { confirmsNewKey = true }
            }
        } else {
            Text("密钥存在这台 Mac 的 Secure Enclave 里，每次使用都要按 Touch ID。")
                .font(.callout)
                .foregroundColor(.secondary)
                .fixedSize(horizontal: false, vertical: true)
            Button("生成密钥") { model.generateKey() }
        }
    }

    private var unlockSection: some View {
        VStack(alignment: .leading, spacing: 10) {
            Button {
                model.unlock()
            } label: {
                Label("用 Touch ID 解锁 Windows", systemImage: "touchid")
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 4)
            }
            .buttonStyle(.borderedProminent)
            .controlSize(.large)
            .keyboardShortcut(.defaultAction)
            .disabled(model.isWorking || model.publicKey == nil)
            statusLine
        }
    }

    @ViewBuilder private var statusLine: some View {
        switch model.status {
        case .idle:
            Text("Windows 锁屏时点这个按钮\(model.hotKeyOn && !model.hotKeyTaken ? "，或者按 \(HotKey.label)" : "")。")
                .font(.callout).foregroundColor(.secondary)
        case .working(let text):
            HStack(spacing: 6) {
                ProgressView().controlSize(.small)
                Text(text).font(.callout)
            }
        case .done(let text):
            Label(text, systemImage: "checkmark.circle.fill")
                .font(.callout).foregroundColor(.green)
        case .failed(let text):
            Label(text, systemImage: "exclamationmark.triangle.fill")
                .font(.callout).foregroundColor(.red)
                .fixedSize(horizontal: false, vertical: true)
                .textSelection(.enabled)
        }
    }

    private var settings: some View {
        VStack(alignment: .leading, spacing: 8) {
            Toggle("在任何地方按 \(HotKey.label) 解锁", isOn: Binding(get: { model.hotKeyOn }, set: model.setHotKey))
            if model.hotKeyTaken {
                Text("\(HotKey.label) 被别的程序占用了。")
                    .font(.callout).foregroundColor(.orange)
            }
            Toggle("登录时打开（留在菜单栏）", isOn: Binding(get: { model.opensAtLogin }, set: model.setOpensAtLogin))
            HStack {
                Text("版本 \(BuildInfo.version)")
                    .font(.footnote).foregroundColor(.secondary)
                    .textSelection(.enabled)
                Spacer()
                Button("检查更新…") { model.checkForUpdates() }
                    .controlSize(.small)
            }
            .padding(.top, 4)
        }
    }

    private var updateSheetShown: Binding<Bool> {
        Binding(get: {
            if case .idle = model.update { return false }
            return true
        }, set: { shown in
            if !shown { model.update = .idle }
        })
    }
}

struct UpdateSheet: View {
    @EnvironmentObject private var model: AppModel

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 12) {
                Image(nsImage: NSApp.applicationIconImage)
                    .resizable().frame(width: 48, height: 48)
                Text(title).font(.headline)
            }
            detail
            HStack {
                Spacer()
                buttons
            }
        }
        .padding(20)
        .frame(width: 420)
    }

    private var title: String {
        switch model.update {
        case .idle, .checking: return "正在检查更新…"
        case .upToDate: return "已经是最新版"
        case .found: return "有新版本"
        case .installing: return "正在升级…"
        case .installed: return "升级好了"
        case .failed: return "没有成功"
        }
    }

    @ViewBuilder private var detail: some View {
        switch model.update {
        case .idle, .checking:
            ProgressView().controlSize(.small)
        case .upToDate:
            Text("版本 \(BuildInfo.version)").foregroundColor(.secondary)
        case .found(let found), .installing(let found):
            Text("\(found.version)\n现在是 \(BuildInfo.version)")
                .font(.callout).foregroundColor(.secondary)
            if !found.changes.isEmpty {
                ScrollView {
                    VStack(alignment: .leading, spacing: 4) {
                        ForEach(Array(found.changes.enumerated()), id: \.offset) { _, change in
                            Text("· \(change)").font(.callout)
                        }
                        if found.more {
                            Text("· ……").font(.callout)
                        }
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                }
                .frame(maxHeight: 160)
            }
            if case .installing = model.update {
                HStack(spacing: 6) {
                    ProgressView().controlSize(.small)
                    Text("下载并检查签名…").font(.callout)
                }
            }
        case .installed(let found):
            Text("\(found.version) 已经装好，重新打开后生效。")
                .font(.callout)
        case .failed(let why):
            Text(why).font(.callout).textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    @ViewBuilder private var buttons: some View {
        switch model.update {
        case .idle, .checking, .installing:
            EmptyView()
        case .upToDate, .failed:
            Button("好") { model.update = .idle }.keyboardShortcut(.defaultAction)
        case .found(let found):
            Button("以后再说") { model.update = .idle }.keyboardShortcut(.cancelAction)
            Button("升级") { model.install(found) }.keyboardShortcut(.defaultAction)
        case .installed:
            Button("以后再说") { model.update = .idle }.keyboardShortcut(.cancelAction)
            Button("重新打开") { model.restart() }.keyboardShortcut(.defaultAction)
        }
    }
}
