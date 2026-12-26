// Runs the real game on the track being edited. The engine is inside the app; its saves are kept apart from the game's.
import AppKit

final class TestDrive: ObservableObject {
    @Published var running = false; @Published var error: String?
    private var process: Process?
    static let support = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Wipeout Track Editor")
    static var engine: URL { Bundle.main.bundleURL.appendingPathComponent("Contents/Helpers/wipeout") }

    /// The game wants its disc: the copy Wipeout.app's launcher made, or the one inside an older Wipeout.app.
    static func disc() throws -> URL {
        let game = support.deletingLastPathComponent().appendingPathComponent("Wipeout/CD")
        let near = Bundle.main.bundleURL.deletingLastPathComponent().appendingPathComponent("Wipeout.app"), apps = [near] + NSWorkspace.shared.urlsForApplications(withBundleIdentifier: "local.wipeout.recomp")
        for d in [game] + apps.map({ $0.appendingPathComponent("Contents/Resources/CD") }) where FileManager.default.fileExists(atPath: d.appendingPathComponent("WipeO.bin").path) { return d }
        throw FormatError("A test drive needs the game's CD. Open Wipeout and choose your copy of the game first.")
    }
    /// Writes the track and returns the engine's arguments.
    static func prepare(_ b: Built, pilot: Int, rivals: Bool, wide: Bool) throws -> [String] {
        let fm = FileManager.default, root = support.appendingPathComponent("drive"), track = root.appendingPathComponent("track"); try fm.createDirectory(at: track, withIntermediateDirectories: true); try fm.createDirectory(at: root.appendingPathComponent("save"), withIntermediateDirectories: true)
        for (n, d) in b.files() { try d.write(to: track.appendingPathComponent(n)) }
        let res = Bundle.main.resourceURL!, game = try disc()
        for (d, to) in [("extracted", res.appendingPathComponent("extracted")), ("gen", res.appendingPathComponent("gen")), ("CD", game)] { let l = root.appendingPathComponent(d); if (try? fm.destinationOfSymbolicLink(atPath: l.path)) != to.path { try? fm.removeItem(at: l); try fm.createSymbolicLink(at: l, withDestinationURL: to) } }
        return ["--root", root.path, "--track", track.path, "--drive", "\(b.original.slot),\(pilot),\(rivals ? 2 : 3)", "--ratio", wide ? "16:9" : "4:3"]
    }
    func start(_ b: Built, pilot: Int, rivals: Bool, wide: Bool) {
        guard !running else { return }
        do {
            let p = Process(), log = Self.support.appendingPathComponent("drive/log.txt"); p.executableURL = Self.engine; p.arguments = try Self.prepare(b, pilot: pilot, rivals: rivals, wide: wide)
            FileManager.default.createFile(atPath: log.path, contents: nil); let h = try FileHandle(forWritingTo: log); p.standardError = h; p.standardOutput = h
            p.terminationHandler = { [weak self] p in DispatchQueue.main.async { self?.running = false; self?.process = nil
                if p.terminationStatus != 0, p.terminationReason == .exit || p.terminationStatus != SIGTERM { let t = (try? String(contentsOf: log, encoding: .utf8)) ?? ""; self?.error = "The game stopped unexpectedly.\n" + t.split(separator: "\n").suffix(4).joined(separator: "\n") } } }
            try p.run(); process = p; running = true
        } catch { self.error = error.localizedDescription }
    }
    func stop() { process?.terminate() }
}
