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

    public var hasKey: Bool {
        FileManager.default.fileExists(atPath: keyURL.path)
    }

    public func loadKey() throws -> Data {
        guard let data = try? Data(contentsOf: keyURL), !data.isEmpty else {
            throw TUError("还没有密钥：先运行 touchunlock keygen")
        }
        return data
    }

    public func saveKey(_ data: Data) throws {
        try write(data, to: keyURL)
    }

    public func loadHost() throws -> HostPort {
        guard let text = try? String(contentsOf: hostURL, encoding: .utf8) else {
            throw TUError("没有指定 Windows 地址：运行 touchunlock set-host <host>[:port]，或者 touchunlock unlock <host>[:port]")
        }
        return try HostPort(parsing: text)
    }

    public func saveHost(_ host: HostPort) throws {
        try write(Data((host.description + "\n").utf8), to: hostURL)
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
            throw TUError("写入 \(url.path) 失败：\(error.localizedDescription)")
        }
    }
}
