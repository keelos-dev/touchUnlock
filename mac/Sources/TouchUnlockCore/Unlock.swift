import Foundation

public enum Unlock {
    public static let signPrefix = Data("touchUnlock-v1:".utf8)
    static let nonceSize = 32
    static let connectTimeout: TimeInterval = 5
    static let replyTimeout: TimeInterval = 10

    /// Runs one unlock exchange (docs/protocol.md).
    ///
    /// `sign` receives the message to sign and returns the raw r‖s signature. It is only
    /// called once the server has sent a nonce, so nothing prompts for Touch ID when
    /// Windows is not locked. Throwing from it drops the connection.
    public static func run(target: HostPort, sign: (Data) throws -> Data) throws {
        let connection = try LineConnection(to: target)
        defer { connection.close() }
        try connection.open(timeout: connectTimeout)

        let greeting = try connection.readLine(timeout: replyTimeout)
        if let code = errorCode(in: greeting) {
            throw TUError.server(code: code)
        }
        let noncePrefix = "TU1 NONCE "
        guard greeting.hasPrefix(noncePrefix) else {
            throw TUError.protocolError("对方不是 touchUnlock 服务（收到 \(greeting.prefix(40))）")
        }
        guard let nonce = Data(base64Encoded: String(greeting.dropFirst(noncePrefix.count))),
              nonce.count == nonceSize else {
            throw TUError.protocolError("nonce 不是 32 字节")
        }

        let signature = try sign(signPrefix + nonce)
        try connection.sendLine("UNLOCK " + signature.base64EncodedString())

        let reply = try connection.readLine(timeout: replyTimeout)
        if let code = errorCode(in: reply) {
            throw TUError.server(code: code)
        }
        guard reply == "OK" else {
            throw TUError.protocolError("收到 \(reply.prefix(40))")
        }
    }

    private static func errorCode(in line: String) -> String? {
        line.hasPrefix("ERR ") ? String(line.dropFirst(4)) : nil
    }
}
