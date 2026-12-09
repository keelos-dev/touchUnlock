import Foundation

/// An error whose `message` is shown to the user as is (Chinese, self-explanatory).
public struct TUError: Error, Equatable {
    public let message: String

    public init(_ message: String) {
        self.message = message
    }

    public static let cancelled = TUError("已取消")

    public static func protocolError(_ detail: String) -> TUError {
        TUError("协议错误：\(detail)")
    }

    /// Maps an `ERR <code>` reply from the Windows service (docs/protocol.md) to a hint.
    public static func server(code: String) -> TUError {
        switch code {
        case "not-locked":
            return TUError("Windows 当前没有锁屏 (not-locked)")
        case "not-paired":
            return TUError("Windows 端还没有配对公钥 (not-paired)：先在 Windows 管理员终端运行 TouchUnlockService.exe pair <公钥>")
        case "bad-request":
            return TUError("Windows 端没有收到合法请求或等待超时 (bad-request)：Touch ID 需在 30 秒内完成")
        case "bad-signature":
            return TUError("密钥不匹配 (bad-signature)：用 touchunlock pubkey 取公钥，在 Windows 上重新 pair")
        case "no-credential":
            return TUError("Windows 端还没有保存密码 (no-credential)：先在 Windows 管理员终端运行 TouchUnlockService.exe set-credential <用户名>")
        default:
            return TUError("Windows 端返回未知错误：\(code)")
        }
    }
}
