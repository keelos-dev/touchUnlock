import Foundation

/// A Windows address: IPv4, IPv6 or host name, plus a TCP port.
public struct HostPort: Equatable, CustomStringConvertible {
    public static let defaultPort: UInt16 = 47823

    public let host: String
    public let port: UInt16

    public init(host: String, port: UInt16 = HostPort.defaultPort) {
        self.host = host
        self.port = port
    }

    /// Accepts `host`, `host:port`, a bare IPv6 address, or `[ipv6]:port`.
    public init(parsing text: String) throws {
        let text = text.trimmingCharacters(in: .whitespacesAndNewlines)
        var host = text
        var portText: String?

        if text.hasPrefix("[") {
            guard let close = text.firstIndex(of: "]") else {
                throw TUError(tr("地址格式不对：\(text)"))
            }
            host = String(text[text.index(after: text.startIndex)..<close])
            let rest = text[text.index(after: close)...]
            if !rest.isEmpty {
                guard rest.hasPrefix(":") else {
                    throw TUError(tr("地址格式不对：\(text)"))
                }
                portText = String(rest.dropFirst())
            }
        } else if text.filter({ $0 == ":" }).count == 1, let colon = text.firstIndex(of: ":") {
            // Exactly one colon: host:port. More than one is a bare IPv6 address.
            host = String(text[..<colon])
            portText = String(text[text.index(after: colon)...])
        }

        guard !host.isEmpty else {
            throw TUError(tr("地址格式不对：\(text)"))
        }
        var port = HostPort.defaultPort
        if let portText {
            guard let parsed = UInt16(portText), parsed != 0 else {
                throw TUError(tr("端口不对：\(portText)（应为 1–65535）"))
            }
            port = parsed
        }
        self.init(host: host, port: port)
    }

    public var description: String {
        host.contains(":") ? "[\(host)]:\(port)" : "\(host):\(port)"
    }
}
