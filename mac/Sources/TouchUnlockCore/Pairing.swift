import Foundation

/// Pairing over the network (docs/protocol.md): the public key goes to an unpaired PC,
/// and the user there accepts it in a dialog.
public enum Pairing {
    /// The dialog on Windows waits 60 seconds.
    static let answerTimeout: TimeInterval = 75

    /// Returns once the user at the PC accepted. `waiting` is called when the request is
    /// sent and the dialog should be up.
    public static func run(target: HostPort, publicKey: Data, macName: String,
                           waiting: () -> Void = {}) throws {
        let connection = try LineConnection(to: target)
        defer { connection.close() }
        try connection.open(timeout: Unlock.connectTimeout)

        let greeting = try connection.readLine(timeout: Unlock.replyTimeout)
        guard greeting == "ERR not-paired" else {
            if greeting.hasPrefix("TU1 NONCE ") || greeting == "ERR not-locked" {
                throw TUError("这台 Windows 已经配对过了。要换成这台 Mac，先在 Windows 管理员终端运行 TouchUnlockService.exe unpair")
            }
            throw TUError.protocolError("对方不是 touchUnlock 服务（收到 \(greeting.prefix(40))）")
        }
        try connection.sendLine("PAIR \(publicKey.base64EncodedString()) \(Data(macName.utf8).base64EncodedString())")
        waiting()

        let reply: String
        do {
            reply = try connection.readLine(timeout: answerTimeout)
        } catch {
            throw TUError("Windows 没有回答配对请求。Windows 上的 touchUnlock 可能是不支持网络配对的旧版本")
        }
        if let code = Unlock.errorCode(in: reply) {
            throw TUError.server(code: code)
        }
        guard reply == "OK" else {
            throw TUError.protocolError("收到 \(reply.prefix(40))")
        }
    }
}
