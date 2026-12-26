// Checks the launcher unseen, inside a copy of Wipeout.app: draws its window into pictures without showing it, tries wrong and right
// copies of the game, the settings, and starts the game through it. Run by tests/launcher.sh, with a home folder of its own.
import SwiftUI

@main
@MainActor
enum LauncherTest {
    static let out = URL(fileURLWithPath: CommandLine.arguments[1]), copies = URL(fileURLWithPath: CommandLine.arguments[2])

    static func snap(_ view: NSView, _ name: String) async {
        try? await Task.sleep(for: .milliseconds(400))
        view.layoutSubtreeIfNeeded()
        let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds)!
        view.cacheDisplay(in: view.bounds, to: rep)
        try! rep.representation(using: .png, properties: [:])!.write(to: out.appendingPathComponent(name + ".png"))
    }
    static func add(_ l: Launcher, _ name: String) async {
        let t = Date(); l.use(copies.appendingPathComponent(name))
        while l.isAdding { try? await Task.sleep(for: .milliseconds(50)) }
        print(String(format: "%@ (%.1f s): %@", name, Date().timeIntervalSince(t), l.error ?? "ok"))
    }

    static func main() async {
        NSApplication.shared.setActivationPolicy(.prohibited)
        precondition(Launcher.support.resolvingSymlinksInPath().path.hasPrefix(out.resolvingSymlinksInPath().path + "/home/"), "would touch the real saves: \(Launcher.support.path)")
        let d = UserDefaults(suiteName: "wipeout.launcher.test")!; d.removePersistentDomain(forName: "wipeout.launcher.test")
        let fm = FileManager.default; try! fm.createDirectory(at: Launcher.saves(.wipeout), withIntermediateDirectories: true)
        try! "2\n".write(to: Launcher.saves(.wipeout).appendingPathComponent("ratio"), atomically: true, encoding: .utf8)
        let l = Launcher(defaults: d); precondition(l.settings.shape == .tall, "old choice not taken over")
        let host = NSHostingView(rootView: LauncherView().environmentObject(l))
        host.frame = NSRect(x: 0, y: 0, width: 740, height: 752)
        let window = NSWindow(contentRect: host.frame, styleMask: [.borderless], backing: .buffered, defer: false)
        window.contentView = host // never ordered in

        precondition(!l.canPlay); l.play(); precondition(!l.running)
        await snap(host, "1first")
        for bad in try! fm.contentsOfDirectory(atPath: copies.path).filter({ $0.hasPrefix("bad") }).sorted() { await add(l, bad); precondition(l.error != nil && !l.canPlay) }
        await snap(host, "2wrong")
        for good in try! fm.contentsOfDirectory(atPath: copies.path).filter({ $0.hasPrefix("good") }).sorted() {
            for f in ["extracted", "CD"] { try? fm.removeItem(at: Launcher.support.appendingPathComponent(f)) }
            await add(l, good); precondition(l.canPlay && l.error == nil)
            let p = Process(); p.executableURL = URL(fileURLWithPath: "/bin/sh"); p.arguments = ["-c", "cd \"$1\" && diff -rq -x .done \"$2\" extracted && cmp \"$3\" CD/WipeO.bin", "sh", Launcher.support.path, CommandLine.arguments[3], CommandLine.arguments[4]]
            try! p.run(); p.waitUntilExit(); precondition(p.terminationStatus == 0 || good.contains("("), "the copy differs")    // (Redump's sound starts some samples earlier or later)
        }
        await add(l, "bad-notes.zip"); precondition(l.canPlay, "a wrong choice replaced a working copy")
        l.error = nil
        for title in [Title.w2097, .xl, .ati] {
            precondition(!l.titles.contains(.ati)); l.settings.title = title; l.checkFiles(); precondition(!l.canPlay); if title == .w2097 { await snap(host, "5missing2097") }
            for good in try! fm.contentsOfDirectory(atPath: copies.path).filter({ $0.hasPrefix(title.rawValue + "-") }).sorted() {
                try? fm.removeItem(at: title.home(in: Launcher.support)); l.settings.title = .wipeout
                await add(l, good); precondition(l.canPlay && l.error == nil && l.settings.title == title, "\(good): \(l.error ?? "no error"), \(l.settings.title), \(l.files)")
                precondition(l.hasMusic == good.contains("("), "music"); if good == "2097-plain.iso" { await snap(host, "6nomusic") }
            }
        }
        l.settings.title = .wipeout; l.checkFiles(); precondition(l.canPlay)
        let left = try! fm.contentsOfDirectory(atPath: Launcher.support.path); precondition(!left.contains { $0.hasPrefix("import-") }, "\(left)")

        l.settings.reshape(.classic); print(l.settings.arguments); await snap(host, "3classic")
        l.settings.reshape(.wide); l.settings.windowSize = .init(1280, 720); l.settings.intro = false; print(l.settings.arguments); await snap(host, "4wide")
        l.saveSettings(); precondition(Launcher(defaults: d).settings == l.settings, "not remembered")
        l.settings.fullscreen = true; print(l.settings.arguments); l.settings.fullscreen = false

        l.play(); precondition(l.running, l.error ?? "not started")
        while l.running { try? await Task.sleep(for: .milliseconds(100)) }
        print(try! String(contentsOf: Launcher.log, encoding: .utf8)); precondition(l.error == nil, l.error!)
        for title in [Title.w2097, .xl, .ati] where GameData.isReady(title, in: Launcher.support) {
            l.settings.title = title; l.checkFiles(); l.settings.light = .brighter; print(l.settings.arguments); await snap(host, "7" + title.rawValue)
            unsetenv("SDL_VIDEODRIVER"); setenv("WIPEOUT_ARGS", "--script " + out.appendingPathComponent(title == .ati ? "script-ati" : "script-xl").path, 1); l.play(); precondition(l.running, l.error ?? "not started")
            while l.running { try? await Task.sleep(for: .milliseconds(100)) }
            precondition(l.error == nil, l.error!)
            if title != .ati { for n in ["a", "b"] { try! fm.moveItem(at: out.appendingPathComponent("xl-\(n).bmp"), to: out.appendingPathComponent("\(title.rawValue)-\(n).bmp")) } }
        }
        l.watchControllers(); try? await Task.sleep(for: .seconds(3)); print("controllers:", l.controllers.map(\.name)); await snap(host, "8controllers")
        d.removePersistentDomain(forName: "wipeout.launcher.test"); print("launcher ok"); exit(0)
    }
}
