// CI only: run the extracted app in a disposable macOS login session.
import CoreGraphics
import Darwin
import Foundation

struct Failure: Error, CustomStringConvertible {
    let description: String
    init(_ message: String) { description = message }
}

func waitUntil(_ seconds: TimeInterval, _ condition: () -> Bool) -> Bool {
    let deadline = ProcessInfo.processInfo.systemUptime + seconds
    while !condition() {
        if ProcessInfo.processInfo.systemUptime >= deadline { return false }
        Thread.sleep(forTimeInterval: 0.1)
    }
    return true
}

// Titles of another process's windows can be redacted without Screen Recording
// permission. Owner PID, layer and bounds suffice; do not read screen content.
func hasMainWindow(_ pid: Int32) -> Bool {
    let info = CGWindowListCopyWindowInfo([.optionOnScreenOnly, .excludeDesktopElements], kCGNullWindowID)
    return (info as? [[String: Any]] ?? []).contains { window in
        guard window[kCGWindowOwnerPID as String] as? Int32 == pid,
              window[kCGWindowLayer as String] as? Int == 0,
              let bounds = window[kCGWindowBounds as String] as? [String: Double] else { return false }
        return (bounds["Width"] ?? 0) >= 400 && (bounds["Height"] ?? 0) >= 500
    }
}

func smoke(_ app: URL, version: String) throws {
    let exe = app.appendingPathComponent("Contents/MacOS/TransAI")
    let fm = FileManager.default
    // Darwin's filesystem socket path must fit in sockaddr_un.sun_path.
    // The runner's normal per-user temp directory is already quite long.
    let home = URL(fileURLWithPath: "/tmp").appendingPathComponent("transai-" + UUID().uuidString.prefix(12))
    try fm.createDirectory(at: home, withIntermediateDirectories: false, attributes: [.posixPermissions: 0o700])
    defer { try? fm.removeItem(at: home) }
    let log = home.appendingPathComponent("app.log")
    fm.createFile(atPath: log.path, contents: nil)
    let output = try FileHandle(forWritingTo: log)
    defer { output.closeFile() }
    var children: [Process] = []
    defer {
        for child in children.reversed() where child.isRunning {
            child.terminate()
            if !waitUntil(2, { !child.isRunning }) { kill(child.processIdentifier, SIGKILL) }
            child.waitUntilExit()
        }
    }
    func start(_ args: [String]) throws -> Process {
        let p = Process()
        p.executableURL = exe
        p.arguments = args
        p.currentDirectoryURL = home
        p.environment = ["PATH": "/usr/bin:/bin:/usr/sbin:/sbin", "HOME": home.path,
                         "CFFIXED_USER_HOME": home.path, "TMPDIR": home.path,
                         "QT_QPA_PLATFORM": "cocoa", "QT_FORCE_STDERR_LOGGING": "1",
                         "QT_LOGGING_RULES": "qml.debug=true"]
        p.standardOutput = output
        p.standardError = output
        try p.run()
        children.append(p)
        return p
    }
    func messages() -> String { (try? String(contentsOf: log, encoding: .utf8)) ?? "" }
    let probe = try start(["--version"])
    guard waitUntil(10, { !probe.isRunning }), probe.terminationStatus == 0,
          messages().components(separatedBy: .newlines).contains("TransAI " + version) else {
        throw Failure("Incorrect archive version or loader failure:\n" + messages())
    }
    let first = try start([])
    guard waitUntil(30, { !first.isRunning || hasMainWindow(first.processIdentifier) }), first.isRunning else {
        throw Failure("Extracted app did not show a window:\n" + messages())
    }
    let second = try start(["--background"])
    guard waitUntil(10, { !second.isRunning }), second.terminationStatus == 0, first.isRunning,
          waitUntil(5, { messages().contains("Application command: noop") }) else {
        throw Failure("Second launch did not forward to the visible app:\n" + messages())
    }
    let errors = #"TypeError:|ReferenceError:|Unable to assign|Cannot assign|module .+ is not installed|qrc:/qml/[^\n]+\.qml:[0-9]+:"#
    if messages().range(of: errors, options: .regularExpression) != nil { throw Failure(messages()) }
    print("Extracted TransAI \(version): native window visible and --background received by the primary instance.")
}

do {
    guard CommandLine.arguments.count == 3 else { throw Failure("Usage: swift smoke-macos.swift <app> <version>") }
    try smoke(URL(fileURLWithPath: CommandLine.arguments[1]), version: CommandLine.arguments[2])
} catch {
    FileHandle.standardError.write(Data("\(error)\n".utf8))
    exit(1)
}
