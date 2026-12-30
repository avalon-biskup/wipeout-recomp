// Without a window, for launchers such as RecompLauncher (recomplauncher.json): launcher-pc/headless.h is that of Windows and Linux, and explains the options.
import Foundation

/// The settings in save/launcher.ini, as the Windows and Linux launcher writes them, instead of the Mac's own preferences.
final class IniDefaults: UserDefaults {
    private let file: URL
    private var values: [String: String] = [:]
    private static let names = ["upscaling": "double", "smoothTextures": "softtextures", "laterButtons": "laterbuttons", "controllerName": "controllername"]
    init(_ file: URL) {
        self.file = file; super.init(suiteName: nil)!
        for line in ((try? String(contentsOf: file, encoding: .utf8)) ?? "").split(whereSeparator: \.isNewline) { if let e = line.firstIndex(of: "=") { values[String(line[..<e])] = String(line[line.index(after: e)...]) } }
    }
    private func key(_ k: String) -> String { Self.names[k] ?? k }
    override func object(forKey k: String) -> Any? { values[key(k)] }
    override func string(forKey k: String) -> String? { values[key(k)] }
    override func integer(forKey k: String) -> Int { values[key(k)].flatMap { Int($0) } ?? 0 }
    override func bool(forKey k: String) -> Bool { integer(forKey: k) != 0 }
    private func put(_ v: String, _ k: String) {
        guard values[key(k)] != v else { return }
        values[key(k)] = v; try? FileManager.default.createDirectory(at: file.deletingLastPathComponent(), withIntermediateDirectories: true)
        try? values.sorted { $0.key < $1.key }.map { "\($0.key)=\($0.value)\n" }.joined().write(to: file, atomically: true, encoding: .utf8)
    }
    override func set(_ v: Any?, forKey k: String) { if let v { put("\(v)", k) } }
    override func set(_ v: Int, forKey k: String) { put("\(v)", k) }
    override func set(_ v: Bool, forKey k: String) { put(v ? "1" : "0", k) }
}

@MainActor
enum Headless {
    static let entries = ["wipeout", "wipeout2097"], failed: Int32 = 1, noCopy: Int32 = 20
    static func say(_ s: String, _ code: Int32 = 0) -> Int32 { print(s); fflush(stdout); return code }

    /// Nil: nothing of this was asked, show the window.
    static func run() -> Int32? {
        var copies: [String: String] = [:], prepares = false, game: String?
        for a in CommandLine.arguments.dropFirst() {
            let w = a.split(separator: "=", maxSplits: 1, omittingEmptySubsequences: false).map(String.init)
            switch (w[0], w.count) {
            case ("--prepare", 1): prepares = true
            case ("--play", 2): game = w[1]
            case ("--data", 2): setenv("RECOMPLAUNCHER_DATA", w[1], 1)      // (the engines read it too)
            case ("--wipeout", 2), ("--wipeout2097", 2): copies[String(w[0].dropFirst(2))] = w[1]
            default: if a.hasPrefix("--") { return say("What is \(a)?", failed) }       // (macOS adds options of its own, with one dash)
            }
        }
        guard prepares || game != nil else { return nil }
        if let game, !entries.contains(game) { return say("--play=wipeout or --play=wipeout2097", failed) }
        let l = Launcher(); return prepares ? prepare(l, copies) : play(l, game!)
    }
    private static func show(_ l: Launcher, _ entry: String) -> Bool { l.settings.title = entry == "wipeout" ? .wipeout : l.settings.release; l.checkFiles(); return l.canPlay }

    /// setup.txt says which copy each game was set up from. A line goes before its copy is replaced, and comes back when that is done.
    private static func prepare(_ l: Launcher, _ copies: [String: String]) -> Int32 {
        let file = Launcher.support.appendingPathComponent("setup.txt"), fm = FileManager.default; var done: [String: String] = [:], any = false, worked = false
        for line in ((try? String(contentsOf: file, encoding: .utf8)) ?? "").split(separator: "\n") { if let e = line.firstIndex(of: "=") { done[String(line[..<e])] = String(line[line.index(after: e)...]) } }
        func write() throws { try entries.compactMap { k in done[k].map { "\(k)=\($0)\n" } }.joined().write(to: file, atomically: true, encoding: .utf8) }
        _ = say("progress 0 Checking your copy")
        do {
            try fm.createDirectory(at: Launcher.support, withIntermediateDirectories: true)
            for (i, e) in entries.enumerated() {
                let there = show(l, e); any = any || there
                guard let copy = copies[e], !copy.isEmpty else { continue }
                let a = try? fm.attributesOfItem(atPath: copy), from = "\(a?[.size] as? Int ?? 0) \(Int(((a?[.modificationDate] as? Date)?.timeIntervalSince1970 ?? 0) * 1000)) \(copy)"
                if there, done[e] == from { continue }
                done[e] = nil; try write()
                _ = say("progress 0.\(i + 1) Copying the game")
                do { l.settings.title = try GameData.add(URL(fileURLWithPath: copy), to: Launcher.support, only: i == 0 ? .wipeout : .xl) } catch let x as ImportError { return say("wrong-input \(e) \(x.text)", failed) }
                if i == 1 { l.settings.release = l.settings.title }
                l.saveSettings(); done[e] = from; any = true; worked = true
            }
            guard any else { return say("Choose your copy of the game: the CD image (.cue with its .bin), or the folder where it is installed.", failed) }
            try write()
        } catch { return say("The game can’t be set up: \(error.localizedDescription)", failed) }
        return say("progress 1 " + (worked ? "Ready" : "Already built"))
    }

    /// The engine takes this program's place, so that whoever started it sees the game's end and can close it.
    private static func play(_ l: Launcher, _ entry: String) -> Int32 {
        guard show(l, entry) else { return say("There is no complete copy of \(l.settings.title.entry) in “\(Launcher.support.path)”.", noCopy) }
        if ProcessInfo.processInfo.environment["RECOMPLAUNCHER_MODE"] == "bigpicture" { l.settings.fullscreen = true }       // this time only
        let (arguments, environment) = l.command(), engine = Launcher.engine(l.settings.title).path
        let log = open(Launcher.log.path, O_WRONLY | O_CREAT | O_TRUNC, 0o644); if log >= 0 { dup2(log, 2); close(log) }
        var a = ([engine] + arguments).map { strdup($0) }, v = environment.map { strdup("\($0)=\($1)") }; a.append(nil); v.append(nil)
        execve(engine, a, v); return say("The game can’t be started.", failed)
    }
}
