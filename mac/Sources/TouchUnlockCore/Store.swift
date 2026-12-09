import Foundation

/// Files under `~/.touchunlock` (directory 0700, files 0600).
public struct Store {
    public let directory: URL

    /// `TOUCHUNLOCK_DIR` overrides the default location.
    public init() {
        if let custom = ProcessInfo.processInfo.environment["TOUCHUNLOCK_DIR"], !custom.isEmpty {
            directory = URL(fileURLWithPath: custom, isDirectory: true)
        } else {
            directory = FileManager.default.homeDirectoryForCurrentUser
                .appendingPathComponent(".touchunlock", isDirectory: true)
        }
    }

    public init(directory: URL) {
        self.directory = directory
    }

    private var keyURL: URL { directory.appendingPathComponent("key") }
    private var hostURL: URL { directory.appendingPathComponent("host") }
    private var nameURL: URL { directory.appendingPathComponent("name") }

    public var hasKey: Bool {
        FileManager.default.fileExists(atPath: keyURL.path)
    }

    public func loadKey() throws -> Data {
        guard let data = try? Data(contentsOf: keyURL), !data.isEmpty else {
            throw TUError(tr("还没有密钥：先运行 touchunlock keygen"))
        }
        return data
    }

    public func saveKey(_ data: Data) throws {
        try write(data, to: keyURL)
    }

    public func loadHost() throws -> HostPort {
        guard let text = try? String(contentsOf: hostURL, encoding: .utf8) else {
            throw TUError(tr("没有指定 Windows 地址：运行 touchunlock set-host <host>[:port]，或者 touchunlock unlock <host>[:port]"))
        }
        return try HostPort(parsing: text)
    }

    public func saveHost(_ host: HostPort) throws {
        try write(Data((host.description + "\n").utf8), to: hostURL)
    }

    /// Forgets the Windows PC (the key stays).
    public func clearHost() {
        try? FileManager.default.removeItem(at: hostURL)
        try? FileManager.default.removeItem(at: nameURL)
    }

    /// The paired PC's own name, as it told it when it was found.
    public func loadName() -> String? {
        guard let text = try? String(contentsOf: nameURL, encoding: .utf8) else { return nil }
        let name = text.trimmingCharacters(in: .whitespacesAndNewlines)
        return name.isEmpty ? nil : name
    }

    public func saveName(_ name: String?) throws {
        if let name, !name.isEmpty {
            try write(Data((name + "\n").utf8), to: nameURL)
        } else {
            try? FileManager.default.removeItem(at: nameURL)
        }
    }

    private func write(_ data: Data, to url: URL) throws {
        let files = FileManager.default
        do {
            try files.createDirectory(at: directory, withIntermediateDirectories: true,
                                      attributes: [.posixPermissions: 0o700])
            try files.setAttributes([.posixPermissions: 0o700], ofItemAtPath: directory.path)
            // Create with 0600 from the start, then swap in, so the file is never readable by others.
            let temporary = directory.appendingPathComponent(".\(url.lastPathComponent).\(getpid())")
            try? files.removeItem(at: temporary)
            guard files.createFile(atPath: temporary.path, contents: data,
                                   attributes: [.posixPermissions: 0o600]) else {
                throw CocoaError(.fileWriteUnknown)
            }
            guard rename(temporary.path, url.path) == 0 else {
                try? files.removeItem(at: temporary)
                throw POSIXError(POSIXErrorCode(rawValue: errno) ?? .EIO)
            }
        } catch {
            throw TUError(tr("写入 \(url.path) 失败：\(error.localizedDescription)"))
        }
    }
}
