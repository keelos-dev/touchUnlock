import CryptoKit
import Network
import XCTest

@testable import TouchUnlockCore

/// Stands in for TouchUnlockService: sends `greeting`, then answers the first line it gets.
final class MockServer {
    private let listener: NWListener
    private let queue = DispatchQueue(label: "mock-server")
    let port: UInt16

    /// `giveUp`: a line the server sends by itself a moment after the greeting, before it hangs up.
    init(greeting: String, giveUp: String? = nil, reply: @escaping (String) -> String) throws {
        listener = try NWListener(using: .tcp, on: .any)
        let ready = DispatchSemaphore(value: 0)
        listener.stateUpdateHandler = { state in
            if case .ready = state { ready.signal() }
        }
        listener.newConnectionHandler = { [queue] connection in
            connection.start(queue: queue)
            connection.send(content: Data((greeting + "\n").utf8), completion: .contentProcessed { _ in })
            if let giveUp {
                queue.asyncAfter(deadline: .now() + 0.3) {
                    connection.send(content: Data((giveUp + "\n").utf8),
                                    completion: .contentProcessed { _ in connection.cancel() })
                }
            }
            connection.receive(minimumIncompleteLength: 1, maximumLength: 512) { data, _, _, _ in
                guard let data, let text = String(data: data, encoding: .ascii) else {
                    connection.cancel()
                    return
                }
                let line = text.trimmingCharacters(in: .newlines)
                connection.send(content: Data((reply(line) + "\r\n").utf8),
                                completion: .contentProcessed { _ in connection.cancel() })
            }
        }
        listener.start(queue: queue)
        guard ready.wait(timeout: .now() + 5) == .success, let port = listener.port else {
            throw TUError("mock server did not start")
        }
        self.port = port.rawValue
    }

    deinit {
        listener.cancel()
    }

    var target: HostPort { HostPort(host: "127.0.0.1", port: port) }
}

final class UnlockTests: XCTestCase {
    private let nonce = Data((0..<32).map { UInt8($0) })

    /// A server that verifies like the Windows service does.
    private func verifyingServer(publicKey: P256.Signing.PublicKey) throws -> MockServer {
        let message = Unlock.signPrefix + nonce
        return try MockServer(greeting: "TU1 NONCE " + nonce.base64EncodedString()) { line in
            guard line.hasPrefix("UNLOCK "),
                  let raw = Data(base64Encoded: String(line.dropFirst(7))),
                  let signature = try? P256.Signing.ECDSASignature(rawRepresentation: raw) else {
                return "ERR bad-request"
            }
            return publicKey.isValidSignature(signature, for: message) ? "OK" : "ERR bad-signature"
        }
    }

    func testUnlockSucceedsWithPairedKey() throws {
        let key = P256.Signing.PrivateKey()
        let server = try verifyingServer(publicKey: key.publicKey)
        XCTAssertNoThrow(try Unlock.run(target: server.target) { message, _ in
            try key.signature(for: message).rawRepresentation
        })
    }

    func testUnpairedKeyGetsBadSignature() throws {
        let server = try verifyingServer(publicKey: P256.Signing.PrivateKey().publicKey)
        let other = P256.Signing.PrivateKey()
        XCTAssertThrowsError(try Unlock.run(target: server.target) { message, _ in
            try other.signature(for: message).rawRepresentation
        }) { error in
            XCTAssertEqual(error as? TUError, TUError.server(code: "bad-signature"))
        }
    }

    func testNotLockedDoesNotAskForSignature() throws {
        let server = try MockServer(greeting: "ERR not-locked") { _ in "OK" }
        var signCalls = 0
        XCTAssertThrowsError(try Unlock.run(target: server.target) { _, _ in
            signCalls += 1
            return Data()
        }) { error in
            XCTAssertEqual(error as? TUError, TUError.server(code: "not-locked"))
        }
        XCTAssertEqual(signCalls, 0)
    }

    func testShortNonceIsProtocolError() throws {
        let server = try MockServer(greeting: "TU1 NONCE " + Data(count: 16).base64EncodedString()) { _ in "OK" }
        var signCalls = 0
        XCTAssertThrowsError(try Unlock.run(target: server.target) { _, _ in
            signCalls += 1
            return Data()
        }) { error in
            XCTAssertEqual(error as? TUError, TUError.protocolError(tr("nonce 不是 32 字节")))
        }
        XCTAssertEqual(signCalls, 0)
    }

    func testCancelledSignatureSendsNothing() throws {
        var received = false
        let server = try MockServer(greeting: "TU1 NONCE " + nonce.base64EncodedString()) { _ in
            received = true
            return "OK"
        }
        XCTAssertThrowsError(try Unlock.run(target: server.target) { _, _ in throw TUError.cancelled }) { error in
            XCTAssertEqual(error as? TUError, TUError.cancelled)
        }
        Thread.sleep(forTimeInterval: 0.2)
        XCTAssertFalse(received)
    }

    /// The PC was unlocked with its password while Touch ID was up on the Mac.
    func testServerGivingUpCallsTheSignatureOff() throws {
        let server = try MockServer(greeting: "TU1 NONCE " + nonce.base64EncodedString(),
                                    giveUp: "ERR not-locked") { _ in "OK" }
        let calledOff = DispatchSemaphore(value: 0)
        XCTAssertThrowsError(try Unlock.run(target: server.target) { _, cancellation in
            // stands for the Touch ID dialog: waits until it is taken away
            cancellation.onCancel { calledOff.signal() }
            XCTAssertEqual(calledOff.wait(timeout: .now() + 3), .success)
            throw TUError.cancelled
        }) { error in
            XCTAssertEqual(error as? TUError, TUError.server(code: "not-locked"))
        }
    }

    func testServerHangingUpCallsTheSignatureOff() throws {
        let server = try MockServer(greeting: "TU1 NONCE " + nonce.base64EncodedString(), giveUp: "") { _ in "OK" }
        let calledOff = DispatchSemaphore(value: 0)
        XCTAssertThrowsError(try Unlock.run(target: server.target) { _, cancellation in
            cancellation.onCancel { calledOff.signal() }
            XCTAssertEqual(calledOff.wait(timeout: .now() + 3), .success)
            throw TUError.cancelled
        }) { error in
            XCTAssertNotEqual(error as? TUError, TUError.cancelled)
        }
    }

    func testRefusedConnectionFailsWithinFiveSeconds() {
        let start = Date()
        XCTAssertThrowsError(try Unlock.run(target: HostPort(host: "127.0.0.1", port: 1)) { _, _ in Data() })
        XCTAssertLessThan(Date().timeIntervalSince(start), 5.5)
    }
}

final class HostPortTests: XCTestCase {
    func testParsing() throws {
        XCTAssertEqual(try HostPort(parsing: "192.168.1.5"), HostPort(host: "192.168.1.5", port: 47823))
        XCTAssertEqual(try HostPort(parsing: "pc.local:5000"), HostPort(host: "pc.local", port: 5000))
        XCTAssertEqual(try HostPort(parsing: "fe80::1%en0"), HostPort(host: "fe80::1%en0", port: 47823))
        XCTAssertEqual(try HostPort(parsing: "[::1]:5000"), HostPort(host: "::1", port: 5000))
        XCTAssertEqual(try HostPort(parsing: "[::1]"), HostPort(host: "::1", port: 47823))
    }

    func testRejectsBadInput() {
        for text in ["", ":5000", "pc:0", "pc:99999", "pc:abc", "[::1", "[::1]5000"] {
            XCTAssertThrowsError(try HostPort(parsing: text), text)
        }
    }

    func testDescriptionRoundTrips() throws {
        for text in ["pc.local:47823", "[fe80::1%en0]:5000"] {
            XCTAssertEqual(try HostPort(parsing: text).description, text)
        }
    }
}

final class StoreTests: XCTestCase {
    func testFilesArePrivate() throws {
        let directory = FileManager.default.temporaryDirectory
            .appendingPathComponent("touchunlock-test-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: directory) }
        let store = Store(directory: directory)

        XCTAssertFalse(store.hasKey)
        XCTAssertThrowsError(try store.loadHost())
        try store.saveKey(Data([1, 2, 3]))
        try store.saveHost(HostPort(host: "::1", port: 5000))

        XCTAssertEqual(try store.loadKey(), Data([1, 2, 3]))
        XCTAssertEqual(try store.loadHost(), HostPort(host: "::1", port: 5000))
        let files = FileManager.default
        XCTAssertEqual(try files.attributesOfItem(atPath: directory.path)[.posixPermissions] as? Int, 0o700)
        for name in ["key", "host"] {
            let path = directory.appendingPathComponent(name).path
            XCTAssertEqual(try files.attributesOfItem(atPath: path)[.posixPermissions] as? Int, 0o600)
        }
    }
}
