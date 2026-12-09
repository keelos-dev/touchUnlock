import CryptoKit
import Darwin
import Foundation

/// Finding Windows PCs by UDP broadcast (docs/protocol.md).
public enum Discovery {
    public struct Found: Equatable, Identifiable {
        /// The computer's own name.
        public let name: String
        /// The IPv4 address it answered from.
        public let address: String
        public var id: String { address }
    }

    /// The PCs that run touchUnlock and are not paired with any Mac yet. They only answer
    /// while a user is logged on and the screen is not locked.
    public static func unpaired(wait: TimeInterval = 1.5) -> [Found] {
        query("TU1 DISCOVER", expecting: "TU1 UNPAIRED ", wait: wait)
    }

    /// The PC paired with this key, wherever it is now.
    public static func paired(with publicKey: Data, wait: TimeInterval = 1.5) -> Found? {
        query("TU1 FIND " + keyID(of: publicKey), expecting: "TU1 PAIRED ", wait: wait).first
    }

    /// What a paired PC answers to: base64 of the first 8 bytes of SHA-256(public key).
    public static func keyID(of publicKey: Data) -> String {
        Data(SHA256.hash(data: publicKey).prefix(8)).base64EncodedString()
    }

    /// The code both sides show while pairing: the first 4 bytes of SHA-256(public key)
    /// as a big-endian number, mod 1,000,000, written "123 456".
    public static func code(of publicKey: Data) -> String {
        let value = SHA256.hash(data: publicKey).prefix(4).reduce(UInt32(0)) { $0 << 8 | UInt32($1) } % 1_000_000
        return String(format: "%03d %03d", value / 1000, value % 1000)
    }

    /// Sends `request` to `targets` (default: every interface's broadcast address, the
    /// standard port) and collects the answers that start with `prefix` for `wait` seconds.
    static func query(_ request: String, expecting prefix: String, wait: TimeInterval,
                      targets: [sockaddr_in]? = nil) -> [Found] {
        let socket = Darwin.socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        guard socket >= 0 else { return [] }
        defer { close(socket) }
        var yes: Int32 = 1
        setsockopt(socket, SOL_SOCKET, SO_BROADCAST, &yes, socklen_t(MemoryLayout<Int32>.size))

        let targets = targets ?? broadcastTargets(port: HostPort.defaultPort)
        let datagram = Array((request + "\n").utf8)
        func send() {
            for var target in targets {
                withUnsafePointer(to: &target) { pointer in
                    pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                        _ = sendto(socket, datagram, datagram.count, 0, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
                    }
                }
            }
        }

        var found: [Found] = []
        let start = Date()
        var sends = 0
        while true {
            let elapsed = Date().timeIntervalSince(start)
            // twice: a datagram may be lost, and the first may only wake the network up
            if sends == 0 || (sends == 1 && elapsed >= 0.4) {
                send()
                sends += 1
            }
            guard elapsed < wait else { break }
            var descriptor = pollfd(fd: socket, events: Int16(POLLIN), revents: 0)
            guard poll(&descriptor, 1, 100) > 0 else { continue }

            var buffer = [UInt8](repeating: 0, count: 512)
            var from = sockaddr_in()
            var fromLength = socklen_t(MemoryLayout<sockaddr_in>.size)
            let count = withUnsafeMutablePointer(to: &from) { pointer in
                pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                    recvfrom(socket, &buffer, buffer.count, 0, $0, &fromLength)
                }
            }
            guard count > 0,
                  let line = String(bytes: buffer[..<count], encoding: .ascii)?
                      .trimmingCharacters(in: .whitespacesAndNewlines),
                  line.hasPrefix(prefix),
                  let nameData = Data(base64Encoded: String(line.dropFirst(prefix.count))),
                  let name = String(data: nameData, encoding: .utf8) else {
                continue
            }
            var text = [CChar](repeating: 0, count: Int(INET_ADDRSTRLEN))
            inet_ntop(AF_INET, &from.sin_addr, &text, socklen_t(INET_ADDRSTRLEN))
            let answer = Found(name: String(name.filter { !$0.isNewline }.prefix(64)), address: String(cString: text))
            if !found.contains(where: { $0.address == answer.address }) {
                found.append(answer)
            }
        }
        return found.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
    }

    /// The broadcast address of every IPv4 interface that is up and has one.
    static func broadcastTargets(port: UInt16) -> [sockaddr_in] {
        var list: UnsafeMutablePointer<ifaddrs>?
        guard getifaddrs(&list) == 0 else { return [] }
        defer { freeifaddrs(list) }
        var targets: [sockaddr_in] = []
        var next = list
        while let interface = next?.pointee {
            next = interface.ifa_next
            let flags = Int32(interface.ifa_flags)
            guard flags & IFF_UP != 0, flags & IFF_BROADCAST != 0, flags & IFF_LOOPBACK == 0,
                  let address = interface.ifa_addr, address.pointee.sa_family == sa_family_t(AF_INET),
                  let broadcast = interface.ifa_dstaddr else {
                continue
            }
            var target = broadcast.withMemoryRebound(to: sockaddr_in.self, capacity: 1) { $0.pointee }
            target.sin_port = port.bigEndian
            if !targets.contains(where: { $0.sin_addr.s_addr == target.sin_addr.s_addr }) {
                targets.append(target)
            }
        }
        return targets
    }
}
