import Foundation

/// An error whose `message` is shown to the user as is (Chinese, self-explanatory).
public struct TUError: Error, Equatable {
    public let message: String
    /// The connection could not be made at all (wrong or changed address, service not running).
    public let unreachable: Bool

    public init(_ message: String, unreachable: Bool = false) {
        self.message = message
        self.unreachable = unreachable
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
            return TUError("这台 Windows 还没有和这台 Mac 配对 (not-paired)：先配对")
        case "bad-request":
            return TUError("Windows 端没有收到合法请求或等待超时 (bad-request)：Touch ID 需在 30 秒内完成")
        case "bad-signature":
            return TUError("密钥不匹配 (bad-signature)：用 touchunlock pubkey 取公钥，在 Windows 上重新 pair")
        case "no-credential":
            return TUError("Windows 端还没有保存密码 (no-credential)：先在 Windows 管理员终端运行 TouchUnlockService.exe set-credential <用户名>")
        case "pair-rejected":
            return TUError("在 Windows 上被拒绝了 (pair-rejected)")
        case "pair-timeout":
            return TUError("Windows 上 60 秒内没有人点「确定」(pair-timeout)")
        case "pair-unavailable":
            return TUError("Windows 要有人登录并且没锁屏才能配对 (pair-unavailable)")
        case "pair-failed":
            return TUError("Windows 上点了确定，但没有保存成功 (pair-failed)：看 Windows 上的日志")
        default:
            return TUError("Windows 端返回未知错误：\(code)")
        }
    }
}
