import Foundation
import TouchUnlockCore

var usage: String {
    let commands: [(String, String)] = [
        ("keygen [--force]", tr("生成密钥，输出公钥")),
        ("pubkey", tr("输出已保存密钥的公钥")),
        ("set-host <host>[:port]", tr("保存默认 Windows 地址（默认端口 \(HostPort.defaultPort)）")),
        ("scan", tr("列出同一网络里还没有配对的 Windows")),
        ("pair <host>[:port]", tr("生成密钥（没有的话）并发给 Windows，在那边点「确定」")),
        ("unlock [host[:port]]", tr("用 Touch ID 解锁 Windows")),
        ("update [--check] [--pre]", tr("升级到最新版（--check 只检查；--pre 连测试版也算）")),
        ("version", tr("输出版本")),
    ]
    let lines = commands.map { "  touchunlock " + $0.0.padding(toLength: 26, withPad: " ", startingAt: 0) + $0.1 }
    return tr("不带参数：打开 touchUnlock 的窗口。命令行用法：") + "\n" + lines.joined(separator: "\n")
}

func printError(_ text: String) {
    FileHandle.standardError.write(Data((text + "\n").utf8))
}

struct UsageError: Error {}

func runCommand(_ arguments: [String]) throws {
    let store = Store()
    guard let command = arguments.first else {
        throw UsageError()
    }
    let rest = Array(arguments.dropFirst())

    switch command {
    case "keygen":
        guard rest.isEmpty || rest == ["--force"] else { throw UsageError() }
        if store.hasKey && rest.isEmpty {
            throw TUError(tr("已经有密钥了。要换新密钥用 touchunlock keygen --force（之后要在 Windows 上删除配对，再重新配对）"))
        }
        let key = try EnclaveKey.generate()
        try store.saveKey(key.blob)
        let publicKey = key.publicKey.base64EncodedString()
        print(tr("公钥：\(publicKey)"))
        print("")
        print(tr("下一步：在 Windows 管理员终端运行"))
        print("  TouchUnlockService.exe pair \(publicKey)")

    case "pubkey":
        guard rest.isEmpty else { throw UsageError() }
        print(try EnclaveKey.publicKey(blob: store.loadKey()).base64EncodedString())

    case "set-host":
        guard rest.count == 1 else { throw UsageError() }
        let host = try HostPort(parsing: rest[0])
        try store.saveHost(host)
        print(tr("默认地址已保存：\(host)"))

    case "scan":
        guard rest.isEmpty else { throw UsageError() }
        let found = Discovery.unpaired()
        if found.isEmpty {
            printError(tr("没有找到还没配对的 Windows（要装好 touchUnlock、有人登录并且没锁屏、在同一个网络里）"))
        }
        for pc in found {
            print("\(pc.address)\t\(pc.name)")
        }

    case "pair":
        guard rest.count == 1 else { throw UsageError() }
        let target = try HostPort(parsing: rest[0])
        if !store.hasKey {
            try store.saveKey(EnclaveKey.generate().blob)
        }
        let publicKey = try EnclaveKey.publicKey(blob: store.loadKey())
        try Pairing.run(target: target, publicKey: publicKey, macName: Host.current().localizedName ?? "Mac") {
            print(tr("请在 Windows 上点「确定」。配对码 \(Discovery.code(of: publicKey))"))
        }
        try store.saveHost(target)
        try store.saveName(nil)
        print(tr("配对好了"))

    case "unlock":
        guard rest.count <= 1 else { throw UsageError() }
        let blob = try store.loadKey()
        if let typed = rest.first {
            let target = try HostPort(parsing: typed)
            try Unlock.run(target: target) { message, cancellation in
                try EnclaveKey.sign(message, blob: blob, reason: tr("解锁 \(target.host)"),
                                        cancellation: cancellation)
            }
        } else {
            let name = try store.loadName() ?? store.loadHost().host
            try Unlock.run(store: store) { message, cancellation in
                try EnclaveKey.sign(message, blob: blob, reason: tr("解锁 \(name)"),
                                        cancellation: cancellation)
            }
        }
        print(tr("已解锁"))

    case "update":
        guard Set(rest).isSubset(of: ["--check", "--pre"]) else { throw UsageError() }
        guard let found = try Updater.check(pre: rest.contains("--pre")) else {
            print(tr("已经是最新版（\(BuildInfo.version)）"))
            return
        }
        print(tr("有新版本：\(found.version)（现在是 \(BuildInfo.version)）"))
        for change in found.changes {
            print("  · \(change)")
        }
        if found.more && !found.changes.isEmpty {
            print("  · ……")
        }
        if rest.contains("--check") {
            print(tr("运行 touchunlock update 升级"))
            return
        }
        print(tr("正在下载并检查……"))
        try Updater.install(found)
        print(tr("已升级到 \(found.version)"))

    case "version", "--version":
        guard rest.isEmpty else { throw UsageError() }
        print(BuildInfo.version)

    case "help", "-h", "--help":
        print(usage)

    default:
        throw UsageError()
    }
}

/// Runs one command-line command and exits.
func runCommandLine(_ arguments: [String]) -> Never {
    do {
        try runCommand(arguments)
        exit(0)
    } catch let error as TUError {
        printError(error.message)
        exit(1)
    } catch is UsageError {
        printError(usage)
        exit(2)
    } catch {
        printError(tr("出错：\(error.localizedDescription)"))
        exit(1)
    }
}
