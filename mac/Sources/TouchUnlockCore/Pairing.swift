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
            if greeting.hasPrefix("TU1 NONCE ") {
                throw TUError(tr("这台 Windows 已经配对过了。如果配的就是这台 Mac，点「只保存地址」；要换成这台 Mac，先在 Windows 的 touchUnlock 里点「删除配对」"))
            }
            if greeting == "ERR not-locked" {
                // A paired PC says this while unlocked; so does a service from before network
                // pairing, paired or not.
                throw TUError(tr("这台 Windows 没有接受配对请求：它已经配对过了，或者上面的 touchUnlock 还是不支持网络配对的旧版本。已经用命令配过这台 Mac 的话，点「只保存地址」"))
            }
            throw TUError.protocolError(tr("对方不是 touchUnlock 服务（收到 \(greeting.prefix(40))）"))
        }
        try connection.sendLine("PAIR \(publicKey.base64EncodedString()) \(Data(macName.utf8).base64EncodedString())")
        waiting()

        let reply: String
        do {
            reply = try connection.readLine(timeout: answerTimeout)
        } catch {
            throw TUError(tr("Windows 没有回答配对请求。Windows 上的 touchUnlock 可能是不支持网络配对的旧版本"))
        }
        if let code = Unlock.errorCode(in: reply) {
            throw TUError.server(code: code)
        }
        guard reply == "OK" else {
            throw TUError.protocolError(tr("收到 \(reply.prefix(40))"))
        }
    }
}
