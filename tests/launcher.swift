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
        setenv("RC_PAD", "Test pad,45e,2e0", 1)       // for the engine that the window starts to watch the controllers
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
        for title in [Title.w2097, .xl] {
            l.settings.title = title; l.checkFiles(); precondition(title == .xl ? l.canPlay && l.settings.title == .w2097 : !l.canPlay, "one entry for both"); if title == .w2097 { await snap(host, "5missing2097") }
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

        // the button map: its rules, then a made-up controller whose buttons are pressed through the engine that watches
        var m = ButtonMap(later: true); let standard = m.text; print(standard)
        m.assign("b", to: .thrust); precondition(m.buttons[.thrust] == ["b"] && m.buttons[.drop] == ["a"], "not swapped")
        m.assign("lefttrigger", to: .fire); precondition(m.buttons[.left] == ["leftshoulder"] && m.buttons[.fire] == ["lefttrigger"], "not taken")
        m.assign("leftshoulder", to: .left); precondition(m.buttons[.left] == ["leftshoulder"])
        var n = ButtonMap(later: true); n.read(m.text); precondition(n == m); for bad in ["", "thrust=a", m.text.replacingOccurrences(of: "thrust=b", with: "thrust=dpup"), m.text + ",fire=x"] { n.read(bad); precondition(n == m, bad) }
        m.reset(); precondition(m.text == standard && m.isStandard)
        precondition(m.label(.thrust, model: 0x054c0ce6) == "Cross" && m.label(.thrust, model: 0x057e2009) == "B" && m.label(.left, model: 0) == "LB or LT")
        l.watchControllers(); let fake = 0x045e02e0
        for _ in 0..<100 where !l.controllers.contains(where: { $0.id == fake }) { try? await Task.sleep(for: .milliseconds(100)) }
        unsetenv("RC_PAD"); l.settings.controller = l.controllers.first { $0.id == fake }!
        let sheet = NSHostingView(rootView: ButtonsView().environmentObject(l)); sheet.frame = NSRect(x: 0, y: 0, width: 400, height: 400)
        let sheetWindow = NSWindow(contentRect: sheet.frame, styleMask: [.borderless], backing: .buffered, defer: false); sheetWindow.contentView = sheet; await snap(sheet, "9buttons")
        func press(_ b: String) async { try? await Task.sleep(for: .milliseconds(700)); l.order("pad down " + b); try? await Task.sleep(for: .milliseconds(200)); l.order("pad up " + b); l.order(l.remapping == nil ? "stop" : "listen"); try? await Task.sleep(for: .milliseconds(200)) }
        l.remap(.thrust); await snap(sheet, "9waiting"); await press("dpup"); precondition(l.remapping == .thrust, "the D-pad was taken"); await press("righttrigger")
        precondition(l.remapping == nil && l.settings.map.buttons[.thrust] == ["righttrigger"] && l.settings.map.buttons[.right] == ["rightshoulder"], "not remapped: \(l.settings.map.text)")
        await press("y"); precondition(l.settings.map.buttons[.thrust] == ["righttrigger"], "remapped without being asked")
        l.settings.title = .w2097; precondition(l.settings.map.isStandard, "both games changed"); l.remap(.pause); await press("back"); precondition(l.settings.map.buttons[.pause] == ["back"]); await snap(sheet, "9buttons2097"); l.settings.title = .wipeout; l.checkFiles()
        l.saveSettings(); precondition(Launcher(defaults: d).settings == l.settings, "buttons not remembered"); print(l.settings.arguments); l.settings.controller = .any

        l.play(); precondition(l.running, l.error ?? "not started")
        while l.running { try? await Task.sleep(for: .milliseconds(100)) }
        print(try! String(contentsOf: Launcher.log, encoding: .utf8)); precondition(l.error == nil, l.error!)
        for title in [Title.w2097, .xl] where GameData.isReady(title, in: Launcher.support) {
            l.settings.title = title; l.checkFiles(); l.settings.light = .brighter; print(l.settings.arguments); await snap(host, "7" + title.rawValue)
            unsetenv("SDL_VIDEODRIVER"); setenv("WIPEOUT_ARGS", "--script " + out.appendingPathComponent("script-xl").path, 1); l.play(); precondition(l.running, l.error ?? "not started")
            while l.running { try? await Task.sleep(for: .milliseconds(100)) }
            precondition(l.error == nil, l.error!)
            for n in ["a", "b"] { try! fm.moveItem(at: out.appendingPathComponent("xl-\(n).bmp"), to: out.appendingPathComponent("\(title.rawValue)-\(n).bmp")) }
        }
        print("controllers:", l.controllers.map(\.name)); await snap(host, "8controllers")
        d.removePersistentDomain(forName: "wipeout.launcher.test"); print("launcher ok"); exit(0)
    }
}
