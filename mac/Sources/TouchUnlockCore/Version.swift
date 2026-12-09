public enum BuildInfo {
    /// `<major.minor>-<commit>-<UTC time>` in a published build: tools/package-macos.sh
    /// writes this line for the build and puts the file back afterwards.
    public static let version = "0.1-dev"
}
