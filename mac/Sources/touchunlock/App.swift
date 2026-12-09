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
    @State private var confirmsForget = false
    @State private var showsManual = false

    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            if let message = model.touchID.message {
                touchIDNotice(message)
            }
            if let paired = model.paired {
                pairedSection(paired)
            } else {
                findSection
            }
            statusLine
            Divider()
            settings
        }
        .padding(22)
        .frame(width: 460)
        .fixedSize(horizontal: false, vertical: true)
        .onAppear {
            if model.paired == nil && !model.hasSearched { model.search() }
        }
        .sheet(isPresented: updateSheetShown) {
            UpdateSheet()
                .environmentObject(model)
        }
        .confirmationDialog("重新生成密钥？", isPresented: $confirmsNewKey) {
            Button("重新生成", role: .destructive) { model.generateKey() }
        } message: {
            Text("旧密钥马上作废。已配对的 Windows 上要先运行 TouchUnlockService.exe unpair，再重新配对。")
        }
        .confirmationDialog("换一台 Windows？", isPresented: $confirmsForget) {
            Button("忘掉这台", role: .destructive) { model.forgetPC() }
        } message: {
            Text("这台 Mac 会忘掉现在这台 Windows。那台 Windows 上还留着这台 Mac 的密钥，要重新配对它得先在上面运行 TouchUnlockService.exe unpair。")
        }
    }

    /// Touch ID is not usable: says why, and for a missing fingerprint leads to the settings.
    private func touchIDNotice(_ message: String) -> some View {
        HStack(alignment: .top, spacing: 10) {
            Image(systemName: "touchid")
                .font(.system(size: 22))
                .foregroundColor(.orange)
            VStack(alignment: .leading, spacing: 8) {
                Text(message)
                    .font(.callout)
                    .fixedSize(horizontal: false, vertical: true)
                if let detail = model.touchID.detail {
                    Text(detail)
                        .font(.caption)
                        .foregroundColor(.secondary)
                        .textSelection(.enabled)
                }
                if model.touchID == .notEnrolled {
                    Button("打开 Touch ID 设置…") { model.openTouchIDSettings() }
                        .controlSize(.small)
                }
            }
            Spacer(minLength: 0)
        }
        .padding(12)
        .background(RoundedRectangle(cornerRadius: 8).fill(Color.orange.opacity(0.12)))
        .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color.orange.opacity(0.35)))
    }

    // MARK: Paired

    private func pairedSection(_ paired: HostPort) -> some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 12) {
                Image(systemName: "pc")
                    .font(.system(size: 30))
                    .foregroundColor(.accentColor)
                VStack(alignment: .leading, spacing: 2) {
                    Text(model.pcName ?? AppModel.shown(paired)).font(.title3.weight(.semibold))
                    if model.pcName != nil {
                        Text(AppModel.shown(paired)).font(.callout).foregroundColor(.secondary)
                    }
                }
                Spacer()
                Button("换一台…") { confirmsForget = true }
                    .controlSize(.small)
            }
            Button {
                model.unlock()
            } label: {
                Label("用 Touch ID 解锁", systemImage: "touchid")
                    .frame(maxWidth: .infinity)
                    .padding(.vertical, 4)
            }
            .buttonStyle(.borderedProminent)
            .controlSize(.large)
            .keyboardShortcut(.defaultAction)
            .disabled(model.isWorking)
        }
    }

    // MARK: Not paired yet

    private var findSection: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack {
                Text("选择要解锁的 Windows").font(.title3.weight(.semibold))
                Spacer()
                if model.searching {
                    ProgressView().controlSize(.small)
                } else {
                    Button {
                        model.search()
                    } label: {
                        Label("重新查找", systemImage: "arrow.clockwise")
                    }
                    .controlSize(.small)
                }
            }
            if model.found.isEmpty {
                Text(model.searching || !model.hasSearched
                     ? "正在查找同一网络里还没有配对的 Windows…"
                     : "没有找到。Windows 上要装好 touchUnlock、有人登录并且没锁屏，和这台 Mac 在同一个网络里。第一次查找时 macOS 会问是否允许访问本地网络，要点允许。")
                    .font(.callout)
                    .foregroundColor(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
                    .padding(.vertical, 6)
            } else {
                VStack(spacing: 0) {
                    ForEach(model.found) { pc in
                        HStack(spacing: 10) {
                            Image(systemName: "pc").font(.system(size: 20)).foregroundColor(.accentColor)
                            VStack(alignment: .leading, spacing: 1) {
                                Text(pc.name)
                                Text(pc.address).font(.caption).foregroundColor(.secondary)
                            }
                            Spacer()
                            Button("配对") { model.pair(with: pc) }
                                .disabled(model.isWorking || !model.canPair)
                        }
                        .padding(.horizontal, 10)
                        .padding(.vertical, 8)
                        if pc != model.found.last {
                            Divider().padding(.leading, 40)
                        }
                    }
                }
                .background(RoundedRectangle(cornerRadius: 8).fill(Color(nsColor: .textBackgroundColor)))
                .overlay(RoundedRectangle(cornerRadius: 8).stroke(Color(nsColor: .separatorColor)))
                Text("点「配对」后，到那台 Windows 上核对配对码并点「确定」。")
                    .font(.callout)
                    .foregroundColor(.secondary)
            }
            // (not a DisclosureGroup: the window did not grow when one opened, and the
            // content was cut off; user 2026-12-09)
            Button {
                showsManual.toggle()
            } label: {
                HStack(spacing: 4) {
                    Image(systemName: showsManual ? "chevron.down" : "chevron.right")
                        .font(.caption.weight(.semibold))
                        .frame(width: 12)
                    Text("找不到？手动填地址")
                }
                .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .font(.callout)
            if showsManual {
                manualSection.font(.callout)
            }
        }
    }

    private var manualSection: some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack {
                TextField("例如 192.168.1.20 或 my-pc.local", text: $model.host)
                    .textFieldStyle(.roundedBorder)
                    .onSubmit { model.pairWithTypedAddress() }
                Button("配对") { model.pairWithTypedAddress() }
                    .disabled(model.isWorking || !model.canPair || model.host.trimmingCharacters(in: .whitespaces).isEmpty)
            }
            if let key = model.publicKey {
                Text("或者在 Windows 管理员终端用命令配对，然后点「只保存地址」：")
                    .foregroundColor(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
                Text(key)
                    .font(.system(size: 10, design: .monospaced))
                    .lineLimit(nil)
                    .fixedSize(horizontal: false, vertical: true)
                    .textSelection(.enabled)
                HStack {
                    Button("拷贝配对命令") { model.copy(model.pairCommand) }
                    Button("只保存地址") { model.useTypedAddress() }
                        .disabled(model.host.trimmingCharacters(in: .whitespaces).isEmpty)
                }
                .controlSize(.small)
            }
        }
    }

    @ViewBuilder private var statusLine: some View {
        switch model.status {
        case .idle:
            if model.paired != nil {
                Text("Windows 锁屏时点这个按钮\(model.hotKeyOn && !model.hotKeyTaken ? "，或者按 \(HotKey.label)" : "")。")
                    .font(.callout).foregroundColor(.secondary)
            }
        case .working(let text):
            HStack(spacing: 6) {
                ProgressView().controlSize(.small)
                Text(text).font(.callout.weight(.medium))
            }
        case .done(let text):
            Label(text, systemImage: "checkmark.circle.fill")
                .font(.callout).foregroundColor(.green)
                .fixedSize(horizontal: false, vertical: true)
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
            Toggle("Windows 锁屏界面有人按键时，自动弹出 Touch ID", isOn: Binding(get: { model.autoPromptOn }, set: model.setAutoPrompt))
            Toggle("登录时打开（留在菜单栏）", isOn: Binding(get: { model.opensAtLogin }, set: model.setOpensAtLogin))
            HStack {
                if model.publicKey != nil {
                    Button("重新生成密钥…") { confirmsNewKey = true }
                        .controlSize(.small)
                }
                Spacer()
            }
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
            VStack(alignment: .leading, spacing: 2) {
                Text("新版本 \(found.version.replacingOccurrences(of: "touchunlock-", with: ""))")
                Text("现在是 \(BuildInfo.version)")
            }
            .font(.callout)
            .foregroundColor(.secondary)
            .fixedSize(horizontal: false, vertical: true)
            if !found.changes.isEmpty {
                // (a ScrollView in a sheet takes no height by itself)
                ScrollView {
                    VStack(alignment: .leading, spacing: 4) {
                        ForEach(Array(found.changes.enumerated()), id: \.offset) { _, change in
                            Text("· \(change)").font(.callout)
                                .fixedSize(horizontal: false, vertical: true)
                        }
                        if found.more {
                            Text("· ……").font(.callout)
                        }
                    }
                    .frame(maxWidth: .infinity, alignment: .leading)
                }
                .frame(height: min(180, CGFloat(found.changes.count + (found.more ? 1 : 0)) * 40))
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
                .fixedSize(horizontal: false, vertical: true)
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
