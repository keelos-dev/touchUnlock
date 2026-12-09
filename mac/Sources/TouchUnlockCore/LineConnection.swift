import Foundation
import Network

/// Blocking, line-oriented TCP connection with a timeout on every step.
final class LineConnection {
    private static let maxLineBytes = 512

    private let connection: NWConnection
    private let queue = DispatchQueue(label: "touchunlock.connection")
    // What arrived and is not read yet, guarded by `state`.
    private let state = NSCondition()
    private var buffer = Data()
    private var closed = false
    private var closeReason: String?
    private var activity: (() -> Void)?

    init(to target: HostPort) throws {
        guard let port = NWEndpoint.Port(rawValue: target.port) else {
            throw TUError(tr("端口不对：\(target.port)"))
        }
        connection = NWConnection(host: NWEndpoint.Host(target.host), port: port, using: .tcp)
    }

    deinit {
        connection.cancel()
    }

    func close() {
        connection.cancel()
    }

    func open(timeout: TimeInterval) throws {
        let done = DispatchSemaphore(value: 0)
        var failure: String?  // written on `queue` before `done` is signalled
        var finished = false
        connection.stateUpdateHandler = { state in
            guard !finished else { return }
            switch state {
            case .ready:
                break
            case .failed(let error), .waiting(let error):
                // `.waiting` is how a refused connection or a failed lookup is reported.
                failure = error.localizedDescription
            default:
                return
            }
            finished = true
            done.signal()
        }
        connection.start(queue: queue)
        if done.wait(timeout: .now() + timeout) == .timedOut {
            connection.cancel()
            throw TUError(tr("连接超时（\(Int(timeout)) 秒）：检查地址、网络，以及 Windows 上的 touchUnlock 服务是否在运行"), unreachable: true)
        }
        if let failure {
            connection.cancel()
            throw TUError(tr("连接失败：\(failure)。检查地址，以及 Windows 上的 touchUnlock 服务是否在运行"), unreachable: true)
        }
        receiveLoop()
    }

    func sendLine(_ line: String) throws {
        let done = DispatchSemaphore(value: 0)
        var failure: String?
        connection.send(content: Data((line + "\n").utf8), completion: .contentProcessed { error in
            failure = error?.localizedDescription
            done.signal()
        })
        if done.wait(timeout: .now() + 5) == .timedOut {
            connection.cancel()
            throw TUError(tr("发送超时"))
        }
        if let failure {
            throw TUError(tr("发送失败：\(failure)"))
        }
    }

    /// Called (on the connection's queue) whenever the other side sends something or
    /// hangs up. Used while Touch ID is up: a server that speaks then has given up.
    var onActivity: (() -> Void)? {
        get { state.lock(); defer { state.unlock() }; return activity }
        set { state.lock(); activity = newValue; state.unlock() }
    }

    /// Keeps receiving into `buffer` until the connection ends.
    private func receiveLoop() {
        connection.receive(minimumIncompleteLength: 1, maximumLength: Self.maxLineBytes) { [weak self] data, _, isComplete, error in
            guard let self else { return }
            self.state.lock()
            if let data, !data.isEmpty {
                self.buffer.append(data)
            }
            if isComplete || error != nil {
                self.closed = true
                self.closeReason = error?.localizedDescription
            }
            let handler = self.activity
            let goOn = !self.closed
            self.state.broadcast()
            self.state.unlock()
            handler?()
            if goOn {
                self.receiveLoop()
            }
        }
    }

    /// Reads one line, without its `\n` or `\r\n`.
    func readLine(timeout: TimeInterval) throws -> String {
        let deadline = Date().addingTimeInterval(timeout)
        state.lock()
        defer { state.unlock() }
        while true {
            if let newline = buffer.firstIndex(of: 0x0A) {
                var line = Data(buffer[..<newline])
                buffer = Data(buffer[(newline + 1)...])
                if line.last == 0x0D {
                    line.removeLast()
                }
                guard let text = String(data: line, encoding: .ascii) else {
                    throw TUError.protocolError(tr("收到非 ASCII 内容"))
                }
                return text
            }
            guard buffer.count < Self.maxLineBytes else {
                throw TUError.protocolError(tr("对方发来的行太长"))
            }
            if closed {
                if let closeReason {
                    throw TUError(tr("连接被断开：\(closeReason)"))
                }
                throw TUError(tr("连接被断开"))
            }
            if !state.wait(until: deadline) {
                connection.cancel()
                throw TUError(tr("等待 Windows 回复超时（\(Int(timeout)) 秒）"))
            }
        }
    }
}
