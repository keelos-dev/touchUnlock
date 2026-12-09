import Darwin
import Foundation

/// Listens for the paired PC saying that somebody is at its lock screen
/// (docs/protocol.md, "唤醒"): `TU1 WAKE <key id>` by UDP broadcast on port 47824.
public final class WakeListener {
    public static let port: UInt16 = 47824

    private let socket: Int32
    private let source: DispatchSourceRead

    /// `onWake` gets the key id of each request, on `queue`. Nil when the port cannot be had.
    public init?(port: UInt16 = WakeListener.port, queue: DispatchQueue = .main,
                 onWake: @escaping (String) -> Void) {
        let socket = Darwin.socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)
        guard socket >= 0 else { return nil }
        var yes: Int32 = 1
        setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, &yes, socklen_t(MemoryLayout<Int32>.size))
        var address = sockaddr_in()
        address.sin_family = sa_family_t(AF_INET)
        address.sin_addr.s_addr = INADDR_ANY.bigEndian
        address.sin_port = port.bigEndian
        let bound = withUnsafePointer(to: &address) { pointer in
            pointer.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                bind(socket, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        guard bound == 0 else {
            close(socket)
            return nil
        }
        self.socket = socket
        source = DispatchSource.makeReadSource(fileDescriptor: socket, queue: queue)
        source.setEventHandler {
            var buffer = [UInt8](repeating: 0, count: 512)
            let count = recv(socket, &buffer, buffer.count, 0)
            guard count > 0, let line = String(bytes: buffer[..<count], encoding: .ascii) else { return }
            let request = line.trimmingCharacters(in: .whitespacesAndNewlines)
            let prefix = "TU1 WAKE "
            if request.hasPrefix(prefix) {
                onWake(String(request.dropFirst(prefix.count)))
            }
        }
        source.setCancelHandler { close(socket) }
        source.resume()
    }

    deinit {
        source.cancel()
    }
}
