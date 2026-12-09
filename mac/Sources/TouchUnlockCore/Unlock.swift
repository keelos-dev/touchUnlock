import Foundation

/// Lets a signature that waits for Touch ID be called off from another thread.
public final class SignCancellation {
    private let lock = NSLock()
    private var cancelled = false
    private var handler: (() -> Void)?

    public init() {}

    public var isCancelled: Bool {
        lock.lock(); defer { lock.unlock() }
        return cancelled
    }

    /// What calls the signature off. Runs at once when `cancel` came first.
    public func onCancel(_ handler: @escaping () -> Void) {
        lock.lock()
        let already = cancelled
        if !already { self.handler = handler }
        lock.unlock()
        if already { handler() }
    }

    public func cancel() {
        lock.lock()
        let handler = cancelled ? nil : self.handler
        cancelled = true
        self.handler = nil
        lock.unlock()
        handler?()
    }
}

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
    public static func run(target: HostPort, sign: (Data, SignCancellation) throws -> Data) throws {
        let connection = try LineConnection(to: target)
        defer { connection.close() }
        try connection.open(timeout: connectTimeout)

        let greeting = try connection.readLine(timeout: replyTimeout)
        if let code = errorCode(in: greeting) {
            throw TUError.server(code: code)
        }
        let noncePrefix = "TU1 NONCE "
        guard greeting.hasPrefix(noncePrefix) else {
            throw TUError.protocolError(tr("对方不是 touchUnlock 服务（收到 \(greeting.prefix(40))）"))
        }
        guard let nonce = Data(base64Encoded: String(greeting.dropFirst(noncePrefix.count))),
              nonce.count == nonceSize else {
            throw TUError.protocolError(tr("nonce 不是 32 字节"))
        }

        // While Touch ID is up the server is listened to: when it speaks or hangs up before it
        // was answered, it has given up (the PC was unlocked with its password, or it waited
        // too long), and the Touch ID dialog is taken away.
        let cancellation = SignCancellation()
        connection.onActivity = { cancellation.cancel() }
        let signature: Data
        do {
            signature = try sign(signPrefix + nonce, cancellation)
            connection.onActivity = nil
        } catch {
            connection.onActivity = nil
            guard cancellation.isCancelled else { throw error }
            if let line = try? connection.readLine(timeout: 0.5), let code = errorCode(in: line) {
                throw TUError.server(code: code)
            }
            throw TUError(tr("Windows 那边结束了这次解锁"))
        }
        try connection.sendLine("UNLOCK " + signature.base64EncodedString())

        let reply = try connection.readLine(timeout: replyTimeout)
        if let code = errorCode(in: reply) {
            throw TUError.server(code: code)
        }
        guard reply == "OK" else {
            throw TUError.protocolError(tr("收到 \(reply.prefix(40))"))
        }
    }

    /// `run` with the saved address; when nothing answers there, the paired PC is looked
    /// for by broadcast (its address may have changed), and the address it answers from
    /// is saved and used instead.
    public static func run(store: Store, sign: (Data, SignCancellation) throws -> Data) throws {
        let saved = try store.loadHost()
        do {
            try run(target: saved, sign: sign)
        } catch let error as TUError where error.unreachable {
            guard let blob = try? store.loadKey(),
                  let publicKey = try? EnclaveKey.publicKey(blob: blob),
                  let found = Discovery.paired(with: publicKey),
                  found.address != saved.host else {
                throw error
            }
            let moved = HostPort(host: found.address, port: saved.port)
            try run(target: moved, sign: sign)
            try? store.saveHost(moved)
        }
    }

    static func errorCode(in line: String) -> String? {
        line.hasPrefix("ERR ") ? String(line.dropFirst(4)) : nil
    }
}
