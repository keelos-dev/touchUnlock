import Darwin
import XCTest

@testable import TouchUnlockCore

/// Answers one kind of datagram on 127.0.0.1, as the Windows service does.
final class MockDiscoveryResponder {
    private let socket: Int32
    private var running = true
    let port: UInt16

    init(answers: [String: String]) {
        let socket = Darwin.socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        self.socket = socket
        var address = sockaddr_in()
        address.sin_family = sa_family_t(AF_INET)
        address.sin_addr.s_addr = inet_addr("127.0.0.1")
        var length = socklen_t(MemoryLayout<sockaddr_in>.size)
        withUnsafeMutablePointer(to: &address) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                _ = bind(socket, $0, length)
                _ = getsockname(socket, $0, &length)
            }
        }
        port = UInt16(bigEndian: address.sin_port)
        Thread.detachNewThread {
            var buffer = [UInt8](repeating: 0, count: 512)
            while true {
                var from = sockaddr_in()
                var fromLength = socklen_t(MemoryLayout<sockaddr_in>.size)
                let count = withUnsafeMutablePointer(to: &from) { pointer in
                    pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                        recvfrom(socket, &buffer, buffer.count, 0, $0, &fromLength)
                    }
                }
                guard count > 0 else { return }
                let request = String(decoding: buffer[..<count], as: UTF8.self).trimmingCharacters(in: .newlines)
                guard let answer = answers[request] else { continue }
                let reply = Array((answer + "\n").utf8)
                withUnsafePointer(to: &from) { pointer in
                    pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                        _ = sendto(socket, reply, reply.count, 0, $0, fromLength)
                    }
                }
            }
        }
    }

    deinit {
        close(socket)
    }

    var target: sockaddr_in {
        var address = sockaddr_in()
        address.sin_family = sa_family_t(AF_INET)
        address.sin_addr.s_addr = inet_addr("127.0.0.1")
        address.sin_port = port.bigEndian
        return address
    }
}

final class PairingTests: XCTestCase {
    /// docs/protocol.md's test vector: 04 followed by 01…40.
    private let publicKey = Data([4] + (1...64).map { UInt8($0) })

    func testCodeAndKeyIDMatchTheProtocolVector() {
        XCTAssertEqual(Discovery.code(of: publicKey), "751 787")
        XCTAssertEqual(Discovery.keyID(of: publicKey), "DtOmq5V/9vU=")
    }

    func testDiscoveryListsWhoAnswers() {
        let name = Data("书房-PC".utf8).base64EncodedString()
        let responder = MockDiscoveryResponder(answers: ["TU1 DISCOVER": "TU1 UNPAIRED \(name)"])
        let found = Discovery.query("TU1 DISCOVER", expecting: "TU1 UNPAIRED ", wait: 0.6, targets: [responder.target])
        // (the request goes out twice; the PC is listed once)
        XCTAssertEqual(found, [Discovery.Found(name: "书房-PC", address: "127.0.0.1")])
    }

    func testPairedPCIsSilentToDiscoverAndAnswersItsOwnKey() {
        let id = Discovery.keyID(of: publicKey)
        let responder = MockDiscoveryResponder(answers: ["TU1 FIND \(id)": "TU1 PAIRED \(Data("PC".utf8).base64EncodedString())"])
        XCTAssertEqual(Discovery.query("TU1 DISCOVER", expecting: "TU1 UNPAIRED ", wait: 0.5, targets: [responder.target]), [])
        XCTAssertEqual(Discovery.query("TU1 FIND \(id)", expecting: "TU1 PAIRED ", wait: 0.5, targets: [responder.target]).first?.name, "PC")
        XCTAssertEqual(Discovery.query("TU1 FIND AAAAAAAAAAA=", expecting: "TU1 PAIRED ", wait: 0.5, targets: [responder.target]), [])
    }

    func testWakeListenerHearsTheKeyID() {
        let heard = expectation(description: "wake")
        var keyID = ""
        let listener = WakeListener(port: 47899, queue: .global()) { id in
            keyID = id
            heard.fulfill()
        }
        XCTAssertNotNil(listener)
        let socket = Darwin.socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        defer { close(socket) }
        var address = sockaddr_in()
        address.sin_family = sa_family_t(AF_INET)
        address.sin_addr.s_addr = inet_addr("127.0.0.1")
        address.sin_port = UInt16(47899).bigEndian
        for text in ["something else\n", "TU1 WAKE DtOmq5V/9vU=\n"] {
            let datagram = Array(text.utf8)
            withUnsafePointer(to: &address) { pointer in
                pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                    _ = sendto(socket, datagram, datagram.count, 0, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
                }
            }
        }
        wait(for: [heard], timeout: 2)
        XCTAssertEqual(keyID, "DtOmq5V/9vU=")
    }

    func testPairingSendsKeyAndName() throws {
        var received = ""
        let server = try MockServer(greeting: "ERR not-paired") { line in
            received = line
            return "OK"
        }
        var waited = false
        try Pairing.run(target: server.target, publicKey: publicKey, macName: "我的 Mac") { waited = true }
        XCTAssertTrue(waited)
        XCTAssertEqual(received, "PAIR \(publicKey.base64EncodedString()) \(Data("我的 Mac".utf8).base64EncodedString())")
    }

    func testPairingReportsRejection() throws {
        let server = try MockServer(greeting: "ERR not-paired") { _ in "ERR pair-rejected" }
        XCTAssertThrowsError(try Pairing.run(target: server.target, publicKey: publicKey, macName: "Mac")) { error in
            XCTAssertEqual(error as? TUError, TUError.server(code: "pair-rejected"))
        }
    }

    func testPairingRefusesAPairedPC() throws {
        var received = false
        let server = try MockServer(greeting: "ERR not-locked") { _ in
            received = true
            return "OK"
        }
        XCTAssertThrowsError(try Pairing.run(target: server.target, publicKey: publicKey, macName: "Mac"))
        Thread.sleep(forTimeInterval: 0.2)
        XCTAssertFalse(received)
    }
}
