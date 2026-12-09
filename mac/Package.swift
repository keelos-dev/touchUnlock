// swift-tools-version:5.7
import PackageDescription

let package = Package(
    name: "touchunlock",
    platforms: [.macOS(.v13)],
    targets: [
        .target(name: "TouchUnlockCore"),
        .executableTarget(name: "touchunlock", dependencies: ["TouchUnlockCore"]),
        .testTarget(name: "TouchUnlockCoreTests", dependencies: ["TouchUnlockCore"]),
    ]
)
