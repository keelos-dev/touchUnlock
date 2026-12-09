import Foundation

// One program for both: with a command it is the command-line tool (for Shortcuts and
// scripts), without one it is the app.
let arguments = CommandLine.arguments.dropFirst().filter {
    // what Finder, Xcode and the system add when they start an app
    !$0.hasPrefix("-psn") && !$0.hasPrefix("-NS") && !$0.hasPrefix("-Apple")
}
if arguments.isEmpty || arguments.first == "YES" || arguments.first == "NO" {
    TouchUnlockApp.main()
} else {
    runCommandLine(Array(arguments))
}
