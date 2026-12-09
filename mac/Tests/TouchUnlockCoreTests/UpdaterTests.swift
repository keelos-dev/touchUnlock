import XCTest

@testable import TouchUnlockCore

final class UpdaterTests: XCTestCase {
    private func releases(_ json: String) throws -> [Updater.GhRelease] {
        try JSONDecoder().decode([Updater.GhRelease].self, from: Data(json.utf8))
    }

    func testCommitAndTime() {
        let fromName = Updater.commitAndTime("touchunlock-0.1-85e98a0-20261209T060000Z-macos.dmg")
        XCTAssertEqual(fromName?.commit, "85e98a0")
        XCTAssertEqual(fromName?.time, "20261209T060000Z")
        XCTAssertEqual(Updater.commitAndTime("0.1-85e98a0-20261209T060000Z")?.commit, "85e98a0")
        XCTAssertNil(Updater.commitAndTime("0.1-dev"))
    }

    func testIsNewer() {
        let running = "0.1-aaaaaaa-20261209T060000Z"
        XCTAssertTrue(Updater.isNewer(name: "touchunlock-0.1-bbbbbbb-20261210T000000Z-macos.dmg", running: running))
        XCTAssertFalse(Updater.isNewer(name: "touchunlock-0.1-bbbbbbb-20261208T000000Z-macos.dmg", running: running))
        // the same commit packed again is not an update
        XCTAssertFalse(Updater.isNewer(name: "touchunlock-0.1-aaaaaaa-20261210T000000Z-macos.dmg", running: running))
        XCTAssertFalse(Updater.isNewer(name: "something-else.dmg", running: running))
        XCTAssertTrue(Updater.isNewer(name: "touchunlock-0.1-bbbbbbb-20261208T000000Z-macos.dmg", running: "0.1-dev"))
    }

    func testNewestSkipsDraftsAndPreReleases() throws {
        let list = try releases("""
        [
          {"draft": true, "assets": [{"name": "touchunlock-0.1-ddddddd-20261212T000000Z-macos.dmg", "browser_download_url": "d"}]},
          {"prerelease": true, "assets": [{"name": "touchunlock-0.1-ccccccc-20261211T000000Z-macos.dmg", "browser_download_url": "c"}]},
          {"assets": [{"name": "touchunlock-0.1-aaaaaaa-20261209T000000Z-macos.dmg", "browser_download_url": "a"},
                      {"name": "changelog-macos.json", "browser_download_url": "log"}]},
          {"assets": [{"name": "touchunlock-0.1-bbbbbbb-20261210T000000Z-macos.dmg", "browser_download_url": "b",
                       "digest": "sha256:00"}]},
          {"assets": [{"name": "TouchUnlock-windows-x64.zip", "browser_download_url": "w"}]}
        ]
        """)
        XCTAssertEqual(Updater.newest(in: list, pre: false)?.asset.browser_download_url, "b")
        XCTAssertEqual(Updater.newest(in: list, pre: true)?.asset.browser_download_url, "c")
        XCTAssertNil(Updater.newest(in: [], pre: true))
    }

    func testChangesStopAtRunningCommit() throws {
        let log = try JSONDecoder().decode(Updater.Changelog.self, from: Data("""
        {"format": 1, "commits": [
          {"hash": "ccccccc", "time": "t", "subject": "third"},
          {"hash": "bbbbbbb", "time": "t", "subject": "second"},
          {"hash": "aaaaaaa", "time": "t", "subject": "first"}]}
        """.utf8))
        let known = Updater.changes(in: log.commits, since: "aaaaaaa")
        XCTAssertEqual(known.subjects, ["third", "second"])
        XCTAssertFalse(known.more)
        let unknown = Updater.changes(in: log.commits, since: "0000000")
        XCTAssertEqual(unknown.subjects.count, 3)
        XCTAssertTrue(unknown.more)
    }

    func testSwapPutsTheNewAppInPlace() throws {
        let directory = FileManager.default.temporaryDirectory
            .appendingPathComponent("touchunlock-swap-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: directory) }
        let files = FileManager.default
        let app = directory.appendingPathComponent("Applications/touchUnlock.app")
        let new = directory.appendingPathComponent("work/touchUnlock.app")
        for (bundle, text) in [(app, "old"), (new, "new")] {
            try files.createDirectory(at: bundle.appendingPathComponent("Contents"), withIntermediateDirectories: true)
            try Data(text.utf8).write(to: bundle.appendingPathComponent("Contents/version"))
        }
        try Data("gone".utf8).write(to: app.appendingPathComponent("Contents/only-in-old"))

        try Updater.swap(new, for: app, aside: directory.appendingPathComponent("work/old.app"))

        XCTAssertEqual(try Data(contentsOf: app.appendingPathComponent("Contents/version")), Data("new".utf8))
        XCTAssertFalse(files.fileExists(atPath: app.appendingPathComponent("Contents/only-in-old").path))
    }
}
