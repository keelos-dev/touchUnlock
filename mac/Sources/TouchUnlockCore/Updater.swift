import CryptoKit
import Foundation

/// `touchunlock update`, done as kRDPclient's Mac updater does it: the newest
/// `-macos.dmg` among the GitHub releases is found by its name, which carries its commit
/// and packing time (tools/package-macos.sh). The download is checked three ways before it
/// replaces anything: against the SHA-256 GitHub gives for the file, that its signature is
/// whole, and that it is signed by the same team as the running program.
public enum Updater {
    static let repository = "keelos-dev/touchUnlock"
    static let dmgSuffix = "-macos.dmg"
    static let binaryInDmg = "touchunlock"
    /// Beside the dmg in its release: `{"format": 1, "commits": [{hash, time, subject}]}`.
    static let changelogName = "changelog-macos.json"
    static let mostChanges = 40
    static let checkTimeout: TimeInterval = 20
    static let downloadTimeout: TimeInterval = 300
    public static let installPath = "/usr/local/bin/touchunlock"

    struct GhRelease: Decodable {
        var draft: Bool?
        var prerelease: Bool?
        var assets: [GhAsset]?
    }

    struct GhAsset: Decodable {
        let name: String
        let browser_download_url: String
        var digest: String?
    }

    struct Changelog: Decodable {
        struct Change: Decodable {
            let hash: String
            let subject: String
        }
        let commits: [Change]
    }

    /// A dmg newer than the running program.
    public struct Found {
        /// The dmg's name without its ending, e.g. `touchunlock-0.1-85e98a0-20261209T060000Z`.
        public let version: String
        let url: String
        let sha256: String
        /// What changed since the running version, newest first (empty: no list was found).
        public let changes: [String]
        /// The list does not reach back to the running version.
        public let more: Bool
    }

    // MARK: Versions

    /// The commit and UTC time out of a version `0.1-<commit>-<time>` or a dmg's name
    /// `touchunlock-0.1-<commit>-<time>-macos.dmg`.
    static func commitAndTime(_ version: String) -> (commit: String, time: String)? {
        let prefix = "touchunlock-"
        let rest = version.hasPrefix(prefix) ? String(version.dropFirst(prefix.count)) : version
        let parts = rest.split(separator: "-", omittingEmptySubsequences: false)
        guard parts.count >= 3, parts[2].count == 16, parts[2].hasSuffix("Z") else {
            return nil
        }
        return (String(parts[1]), String(parts[2]))
    }

    /// Another commit, packed after the running one. A development build takes any.
    static func isNewer(name: String, running: String) -> Bool {
        guard let theirs = commitAndTime(name) else { return false }
        guard let ours = commitAndTime(running) else { return true }
        return theirs.commit != ours.commit && theirs.time > ours.time
    }

    /// The dmg packed last among the releases; with `pre`, among the pre-releases as well.
    static func newest(in releases: [GhRelease], pre: Bool) -> (release: GhRelease, asset: GhAsset)? {
        var best: (time: String, release: GhRelease, asset: GhAsset)?
        for release in releases where release.draft != true && (pre || release.prerelease != true) {
            for asset in release.assets ?? [] where asset.name.hasSuffix(dmgSuffix) {
                guard let time = commitAndTime(asset.name)?.time else { continue }
                if best == nil || time > best!.time {
                    best = (time, release, asset)
                }
            }
        }
        return best.map { ($0.release, $0.asset) }
    }

    /// Subjects of `commits` (newest first) down to the running commit, and whether the
    /// list ends before reaching it.
    static func changes(in commits: [Changelog.Change], since running: String?) -> (subjects: [String], more: Bool) {
        let until = running.flatMap { running in
            commits.firstIndex { $0.hash.hasPrefix(running) || running.hasPrefix($0.hash) }
        }
        let subjects = commits[..<(until ?? commits.count)].map(\.subject)
        return (Array(subjects.prefix(mostChanges)), until == nil || subjects.count > mostChanges)
    }

    // MARK: Check

    /// The newest dmg when it is newer than this program, else nil.
    public static func check(pre: Bool) throws -> Found? {
        let listURL = "https://api.github.com/repos/\(repository)/releases?per_page=30"
        let listData = try fetch(listURL, timeout: checkTimeout, what: "连不上 GitHub")
        guard let releases = try? JSONDecoder().decode([GhRelease].self, from: listData) else {
            throw TUError("看不懂 GitHub 的回复")
        }
        guard let (release, asset) = newest(in: releases, pre: pre),
              isNewer(name: asset.name, running: BuildInfo.version) else {
            return nil
        }
        guard let digest = asset.digest, digest.hasPrefix("sha256:") else {
            throw TUError("GitHub 没有给出 \(asset.name) 的 SHA-256")
        }
        // What changed: a list that cannot be had is no reason not to update.
        var subjects: [String] = []
        var more = false
        if let log = release.assets?.first(where: { $0.name == changelogName }),
           let data = try? fetch(log.browser_download_url, timeout: checkTimeout, what: ""),
           let changelog = try? JSONDecoder().decode(Changelog.self, from: data) {
            (subjects, more) = changes(in: changelog.commits, since: commitAndTime(BuildInfo.version)?.commit)
        }
        return Found(version: String(asset.name.dropLast(dmgSuffix.count)),
                     url: asset.browser_download_url,
                     sha256: String(digest.dropFirst("sha256:".count)).lowercased(),
                     changes: subjects, more: more)
    }

    // MARK: Install

    /// Downloads `found`, checks it, and puts it in the running program's place.
    public static func install(_ found: Found) throws {
        let target = try runningExecutable()
        let ours = try signingTeam(of: target, hint: "这不是正式发布的版本（没有开发者签名），不能自己升级：从 GitHub 下载 dmg 重新安装")

        let dmg = try fetch(found.url, timeout: downloadTimeout, what: "下载失败")
        let got = SHA256.hash(data: dmg).map { String(format: "%02x", $0) }.joined()
        guard got == found.sha256 else {
            throw TUError("下载的文件损坏（SHA-256 是 \(got)，GitHub 给的是 \(found.sha256)）")
        }

        let work = FileManager.default.temporaryDirectory
            .appendingPathComponent("touchunlock-update-\(getpid())", isDirectory: true)
        try? FileManager.default.removeItem(at: work)
        defer { try? FileManager.default.removeItem(at: work) }
        let new = work.appendingPathComponent(binaryInDmg)
        do {
            try FileManager.default.createDirectory(at: work, withIntermediateDirectories: true)
            let dmgURL = work.appendingPathComponent("update.dmg")
            try dmg.write(to: dmgURL)
            // Opened where nobody sees it, the program copied out, closed again whatever happened.
            let mount = work.appendingPathComponent("dmg", isDirectory: true)
            try run("/usr/bin/hdiutil", ["attach", "-nobrowse", "-readonly", "-noautoopen",
                                         "-mountpoint", mount.path, dmgURL.path])
            defer { _ = try? run("/usr/bin/hdiutil", ["detach", "-quiet", "-force", mount.path]) }
            let inside = mount.appendingPathComponent(binaryInDmg)
            guard FileManager.default.fileExists(atPath: inside.path) else {
                throw TUError("dmg 里没有 \(binaryInDmg)")
            }
            try FileManager.default.copyItem(at: inside, to: new)
        } catch let error as TUError {
            throw error
        } catch {
            throw TUError("解开升级包失败：\(error.localizedDescription)")
        }

        // Signed whole, and by who signed the program that runs: nobody else's goes in its place.
        let theirs = try signingTeam(of: new, hint: "升级包没有开发者签名")
        guard theirs == ours else {
            throw TUError("升级包的签名团队（\(theirs)）和当前程序（\(ours)）不一样，没有安装")
        }
        try put(new, at: target, retry: "sudo touchunlock update")
    }

    /// Copies the running program to `installPath`. Returns false when it already runs from there.
    public static func installSelf() throws -> Bool {
        let source = try runningExecutable()
        let target = URL(fileURLWithPath: installPath)
        if source.path == target.resolvingSymlinksInPath().path {
            return false
        }
        try put(source, at: target, retry: "sudo \(source.path) install")
        return true
    }

    static func runningExecutable() throws -> URL {
        guard let url = Bundle.main.executableURL else {
            throw TUError("找不到当前程序的位置")
        }
        return url.resolvingSymlinksInPath()
    }

    /// Writes beside `target`, then renames over it: the swap is atomic, and a program
    /// that is running keeps running from the old file.
    static func put(_ source: URL, at target: URL, retry: String) throws {
        let files = FileManager.default
        let directory = target.deletingLastPathComponent()
        let temporary = directory.appendingPathComponent(".\(target.lastPathComponent).new.\(getpid())")
        do {
            try files.createDirectory(at: directory, withIntermediateDirectories: true)
            try? files.removeItem(at: temporary)
            try files.copyItem(at: source, to: temporary)
            try files.setAttributes([.posixPermissions: 0o755], ofItemAtPath: temporary.path)
            guard rename(temporary.path, target.path) == 0 else {
                throw POSIXError(POSIXErrorCode(rawValue: errno) ?? .EIO)
            }
        } catch {
            try? files.removeItem(at: temporary)
            throw TUError("写不了 \(target.path)（\(error.localizedDescription)）。没有权限的话用：\(retry)")
        }
    }

    /// The team that signed `path` (codesign's TeamIdentifier), its signature whole.
    static func signingTeam(of path: URL, hint: String) throws -> String {
        guard (try? run("/usr/bin/codesign", ["--verify", "--strict", path.path])) != nil,
              let said = try? run("/usr/bin/codesign", ["-dv", "--verbose=2", path.path]),
              let line = said.split(separator: "\n").first(where: { $0.hasPrefix("TeamIdentifier=") }) else {
            throw TUError(hint)
        }
        let team = String(line.dropFirst("TeamIdentifier=".count))
        guard !team.isEmpty, team != "not set" else {
            throw TUError(hint)
        }
        return team
    }

    // MARK: Helpers

    @discardableResult
    static func run(_ tool: String, _ arguments: [String]) throws -> String {
        let process = Process()
        process.executableURL = URL(fileURLWithPath: tool)
        process.arguments = arguments
        let pipe = Pipe()
        process.standardOutput = pipe
        process.standardError = pipe
        try process.run()
        let output = String(decoding: pipe.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
        process.waitUntilExit()
        guard process.terminationStatus == 0 else {
            let name = URL(fileURLWithPath: tool).lastPathComponent
            throw TUError("\(name) \(arguments.first ?? "") 失败：\(output.trimmingCharacters(in: .whitespacesAndNewlines))")
        }
        return output
    }

    static func fetch(_ url: String, timeout: TimeInterval, what: String) throws -> Data {
        guard let url = URL(string: url) else {
            throw TUError("\(what)：地址不对")
        }
        var request = URLRequest(url: url, timeoutInterval: timeout)
        request.setValue("touchunlock/\(BuildInfo.version)", forHTTPHeaderField: "User-Agent")
        if url.host == "api.github.com" {
            request.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        }
        let done = DispatchSemaphore(value: 0)
        var result: Result<Data, TUError> = .failure(TUError("\(what)：超时"))
        URLSession.shared.dataTask(with: request) { data, response, error in
            if let error {
                result = .failure(TUError("\(what)：\(error.localizedDescription)"))
            } else if let http = response as? HTTPURLResponse, http.statusCode != 200 {
                result = .failure(TUError("\(what)：HTTP \(http.statusCode)"))
            } else {
                result = .success(data ?? Data())
            }
            done.signal()
        }.resume()
        done.wait()
        return try result.get()
    }
}
