// The launcher's settings, and starting the games (the engines beside it in the app).
import AppKit
import Metal
import MetalFX
import UniformTypeIdentifiers

struct WindowSize: Hashable, Identifiable {
    let width: Int, height: Int
    init(_ width: Int, _ height: Int) { self.width = width; self.height = height }
    init?(_ text: String) {
        let n = text.split(separator: "x").compactMap { Int($0) }
        guard n.count == 2 else { return nil }
        self.init(n[0], n[1])
    }
    var id: Self { self }
    var label: String { "\(width) × \(height)" }
    var argument: String { "\(width)x\(height)" }
}

/// The order is the engine's: it numbers them the same way in save/ratio.
enum Shape: String, CaseIterable, Identifiable {
    case classic = "4:3", wide = "16:9", tall = "16:10"
    var id: Self { self }
    static let shown: [Shape] = [.classic, .tall, .wide]
    var allSizes: [WindowSize] {
        switch self {
        case .classic: return [.init(640, 480), .init(960, 720), .init(1280, 960), .init(1600, 1200), .init(1920, 1440)]
        case .tall: return [.init(768, 480), .init(1152, 720), .init(1440, 900), .init(1680, 1050), .init(1920, 1200), .init(2304, 1440)]
        case .wide: return [.init(854, 480), .init(1280, 720), .init(1600, 900), .init(1920, 1080), .init(2560, 1440)]
        }
    }
    /// The sizes this screen has room for, title bar included.
    @MainActor var sizes: [WindowSize] {
        guard let room = NSScreen.main?.visibleFrame.size else { return allSizes }
        let fit = allSizes.filter { CGFloat($0.width) <= room.width && CGFloat($0.height + 28) <= room.height }
        return fit.isEmpty ? [allSizes[0]] : fit
    }
}

/// A model of controller, numbered as the engines do. 0: whichever is used; -1: none.
struct Controller: Hashable, Identifiable {
    let id: Int, name: String
    static let any = Controller(id: 0, name: "Any controller"), none = Controller(id: -1, name: "Keyboard only")
}

/// How bright the 3D of Wipeout 2097 and XL is.
enum Light: Int, CaseIterable, Identifiable {
    case original = 100, brighter = 140, brightest = 190
    var id: Self { self }
    var label: String { switch self { case .original: return "Original"; case .brighter: return "Brighter"; case .brightest: return "Brightest" } }
}

@MainActor
struct Settings: Equatable {
    var title = Title.wipeout
    var release = Title.w2097   // which of 2097 and XL their entry stands for
    var controller = Controller.any
    var buttons = ButtonMap(later: false), laterButtons = ButtonMap(later: true)     // the first game's, and those of 2097 and XL
    var fullscreen = false
    var shape = Shape.classic
    var windowSize = WindowSize(960, 720)
    var upscaling = Launcher.canUpscale
    var smooth = true
    var enhanced = true
    var intro = true
    var sharp = true            // the next three: Wipeout 2097 and XL
    var smoothTextures = true
    var light = Light.original

    init(_ d: UserDefaults, oldSaves: URL) {
        // the first time, what was chosen in the game's own launch screen
        func old(_ name: String) -> Int? {
            (try? String(contentsOf: oldSaves.appendingPathComponent(name), encoding: .utf8)).flatMap { Int($0.trimmingCharacters(in: .whitespacesAndNewlines)) }
        }
        func bool(_ key: String, _ value: Bool) -> Bool { d.object(forKey: key) == nil ? value : d.bool(forKey: key) }
        if let s = d.string(forKey: "shape").flatMap(Shape.init) { shape = s }
        else if let i = old("ratio"), Shape.allCases.indices.contains(i) { shape = Shape.allCases[i] }
        upscaling = Launcher.canUpscale && bool("upscaling", old("metalfx").map { $0 != 0 } ?? true)
        fullscreen = bool("fullscreen", fullscreen); smooth = bool("smooth", smooth)
        enhanced = bool("enhanced", enhanced); intro = bool("intro", intro)
        sharp = bool("sharp", sharp); smoothTextures = bool("smoothTextures", smoothTextures)
        title = d.string(forKey: "title").flatMap(Title.init) ?? title; release = d.string(forKey: "release").flatMap(Title.init) ?? release; light = Light(rawValue: d.integer(forKey: "light")) ?? light
        let id = d.integer(forKey: "controller")
        controller = id == 0 ? .any : id == -1 ? .none : Controller(id: id, name: d.string(forKey: "controllerName") ?? "Controller")
        buttons.read(d.string(forKey: "buttons") ?? ""); laterButtons.read(d.string(forKey: "laterButtons") ?? "")
        let size = d.string(forKey: "window").flatMap { WindowSize($0) }
        windowSize = size.flatMap { shape.sizes.contains($0) ? $0 : nil } ?? shape.sizes[min(1, shape.sizes.count - 1)]
    }

    /// Another shape keeps the closest window size.
    mutating func reshape(_ new: Shape) {
        let i = shape.sizes.firstIndex(of: windowSize) ?? 1
        shape = new
        windowSize = new.sizes[min(i, new.sizes.count - 1)]
    }

    func write(to d: UserDefaults) {
        d.set(shape.rawValue, forKey: "shape"); d.set(windowSize.argument, forKey: "window"); d.set(fullscreen, forKey: "fullscreen")
        d.set(upscaling, forKey: "upscaling"); d.set(smooth, forKey: "smooth"); d.set(enhanced, forKey: "enhanced"); d.set(intro, forKey: "intro")
        d.set(title.rawValue, forKey: "title"); d.set(release.rawValue, forKey: "release"); d.set(controller.id, forKey: "controller"); d.set(controller.name, forKey: "controllerName")
        d.set(buttons.text, forKey: "buttons"); d.set(laterButtons.text, forKey: "laterButtons")
        d.set(sharp, forKey: "sharp"); d.set(smoothTextures, forKey: "smoothTextures"); d.set(light.rawValue, forKey: "light")
    }

    /// The button map of the game shown.
    var map: ButtonMap {
        get { title == .wipeout ? buttons : laterButtons }
        set { if title == .wipeout { buttons = newValue } else { laterButtons = newValue } }
    }

    var arguments: [String] {
        ["--ratio", shape.rawValue, "--controller", "\(controller.id)", "--buttons", map.text, intro ? "--intro" : "--no-intro"]
            + (fullscreen ? ["--fullscreen"] : ["--window", windowSize.argument])
            + (title == .wipeout ? ["--metalfx", upscaling && enhanced ? "on" : "off"]
               : ["--scale", sharp ? "4" : "1", "--light", "\(light.rawValue)"] + (smoothTextures ? [] : ["--sharp"]))
    }
    var environment: [String: String] {
        var e: [String: String] = [:]
        guard title == .wipeout else { return e }
        if !smooth { e["WIPEOUT_30"] = "1" }
        if !enhanced { e["WIPEOUT_CLASSIC"] = "1" }
        return e
    }
}

@MainActor
final class Launcher: ObservableObject {
    enum Files { case missing, adding(String), ready }
    @Published private(set) var files = Files.missing
    @Published private(set) var running = false
    @Published var error: String?
    @Published var settings: Settings

    static let canUpscale = MTLCreateSystemDefaultDevice().map { MTLFXSpatialScalerDescriptor.supportsDevice($0) } ?? false
    static func engine(_ title: Title) -> URL { Bundle.main.bundleURL.appendingPathComponent("Contents/MacOS/" + (title == .wipeout ? "engine" : "engine-" + title.rawValue)) }
    /// The first game's engine keeps its saves there (app_root in runtime/main.c).
    static let support = data ?? FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Wipeout")
    /// Another launcher's place for everything (Headless.swift).
    static let data = getenv("RECOMPLAUNCHER_DATA").map { String(cString: $0) }.flatMap { $0.isEmpty ? nil : URL(fileURLWithPath: $0, isDirectory: true) }
    static func saves(_ title: Title) -> URL { title.home(in: support).appendingPathComponent("save") }
    static let log = data?.appendingPathComponent("logs/game.log") ?? FileManager.default.urls(for: .libraryDirectory, in: .userDomainMask)[0].appendingPathComponent("Logs/Wipeout/game.log")
    /// The controllers connected now.
    @Published private(set) var controllers: [Controller] = []
    private var watch: Process?
    private let orders = Pipe()     // what the watching engine is told
    /// The action that waits for a button, and the model that a button was last pressed on.
    @Published private(set) var remapping: Action?
    private var lastUsed: Int?
    let defaults: UserDefaults

    init(defaults: UserDefaults? = nil) {
        let defaults = defaults ?? Self.data.map { IniDefaults($0.appendingPathComponent("save/launcher.ini")) } ?? .standard
        self.defaults = defaults
        settings = Settings(defaults, oldSaves: Self.saves(.wipeout))
        GameData.clean(Self.support)
        checkFiles()
    }

    var canPlay: Bool { if case .ready = files { return true } else { return false } }
    var isAdding: Bool { if case .adding = files { return true } else { return false } }
    func checkFiles() {
        if settings.title != .wipeout { // the release that was added, the last one when both were
            if !isAdding, !GameData.isReady(settings.title, in: Self.support), let there = [Title.w2097, .xl].first(where: { GameData.isReady($0, in: Self.support) }) { settings.title = there }
            settings.release = settings.title
        }
        if !isAdding { files = GameData.isReady(settings.title, in: Self.support) ? .ready : .missing }
    }
    var hasMusic: Bool { GameData.hasMusic(settings.title, in: Self.support) }

    /// The choices for the menu; a chosen controller stays in it while it is off.
    var controllerChoices: [Controller] {
        var all = [Controller.any]; for c in controllers where !all.contains(where: { $0.id == c.id }) { all.append(c) }
        if let i = all.firstIndex(where: { $0.id == settings.controller.id }) { all[i] = settings.controller } else if settings.controller != .none { all.append(settings.controller) }
        return all + [.none]
    }
    func isConnected(_ c: Controller) -> Bool { c.id <= 0 || controllers.contains { $0.id == c.id } }

    /// An engine says which controllers are connected, at the start and after each change; it ends with its input, thus with the launcher.
    func watchControllers() {
        guard watch == nil else { return }
        let p = Process(), out = Pipe(); var text = ""
        p.executableURL = Self.engine(.w2097); p.arguments = ["--controllers"]
        p.standardInput = orders; p.standardOutput = out; p.standardError = FileHandle.nullDevice
        out.fileHandleForReading.readabilityHandler = { h in
            let d = h.availableData; if d.isEmpty { h.readabilityHandler = nil; return }
            let more = String(decoding: d, as: UTF8.self)
            Task { @MainActor in
                text += more
                while let end = text.range(of: text.hasPrefix("\n") ? "\n" : "\n\n") {
                    let lines = text[..<end.lowerBound].split(separator: "\n"); text.removeSubrange(..<end.upperBound)
                    if let w = lines.first?.split(separator: " "), w.count == 3, w[0] == "press" { self.pressed(String(w[2]), on: Int(w[1]) ?? 0); continue }
                    self.controllers = lines.compactMap { l in let w = l.split(separator: " ", maxSplits: 1); return w.count == 2 ? Int(w[0]).map { Controller(id: $0, name: String(w[1])) } : nil }
                }
            }
        }
        if (try? p.run()) != nil { watch = p }
    }

    /// The model whose button names are shown.
    var shownModel: Int { settings.controller.id > 0 ? settings.controller.id : lastUsed ?? controllers.first?.id ?? 0 }
    func order(_ line: String) { if watch?.isRunning == true { try? orders.fileHandleForWriting.write(contentsOf: Data((line + "\n").utf8)) } }
    /// Waits for a button for this action; nil: stops waiting.
    func remap(_ action: Action?) { remapping = action; order(action == nil ? "stop" : "listen") }
    private func pressed(_ button: String, on model: Int) {
        guard let action = remapping, ButtonMap.names[button] != nil, settings.controller.id == 0 || settings.controller.id == model else { return }
        lastUsed = model; settings.map.assign(button, to: action); remap(nil)
    }

    func chooseFiles() {
        guard !running, !isAdding else { return }
        let panel = NSOpenPanel()
        panel.message = "Choose your copy of Wipeout, Wipeout 2097 or Wipeout XL: the CD image (.cue), a .zip, or the folder where it is installed"
        panel.prompt = "Choose"
        panel.canChooseDirectories = true
        panel.allowedContentTypes = (GameData.images + GameData.archives).compactMap { UTType(filenameExtension: $0) }
        if panel.runModal() == .OK, let url = panel.url { use(url) }
    }

    func use(_ chosen: URL) {
        guard !running, !isAdding else { return }
        error = nil
        files = .adding(chosen.lastPathComponent)
        let support = Self.support
        Task.detached(priority: .userInitiated) {
            let failure: String?, title: Title?
            do { title = try GameData.add(chosen, to: support); failure = nil } catch { title = nil; failure = error.localizedDescription }
            await MainActor.run {
                self.files = .missing
                if let title { self.settings.title = title }        // it may be another game than the one shown
                self.checkFiles()
                self.error = failure
            }
        }
    }

    func saveSettings() { settings.write(to: defaults) }

    func showSaves() {
        let saves = Self.saves(settings.title)
        try? FileManager.default.createDirectory(at: saves, withIntermediateDirectories: true)
        NSWorkspace.shared.open(saves)
    }

    /// What the engine of the game shown is started with.
    func command() -> (arguments: [String], environment: [String: String]) {
        let fm = FileManager.default, env = ProcessInfo.processInfo.environment, title = settings.title, home = title.home(in: Self.support)
        // tests/launcher.sh starts the packaged app unseen
        let place = title == .wipeout ? [] : ["--root", home.appendingPathComponent("game").path, "--save", Self.saves(title).path]
        if title != .wipeout { try? fm.createDirectory(at: Self.saves(title), withIntermediateDirectories: true) }
        try? fm.createDirectory(at: Self.log.deletingLastPathComponent(), withIntermediateDirectories: true)
        return (place + settings.arguments + (env["WIPEOUT_ARGS"]?.split(separator: " ").map(String.init) ?? []), env.merging(settings.environment) { $1 })
    }

    func play() {
        checkFiles()
        guard !running, canPlay else { return }
        saveSettings()
        error = nil
        let process = Process(), fm = FileManager.default
        process.executableURL = Self.engine(settings.title)
        (process.arguments, process.environment) = command()
        fm.createFile(atPath: Self.log.path, contents: nil)
        if let h = try? FileHandle(forWritingTo: Self.log) { process.standardError = h; process.standardOutput = h }
        process.terminationHandler = { ended in
            let crashed = ended.terminationReason == .uncaughtSignal || ended.terminationStatus != 0
            Task { @MainActor in self.gameEnded(crashed: crashed) }
        }
        do {
            try process.run()
            running = true
            // The game has its own Dock icon while it runs.
            NSApp?.windows.forEach { $0.orderOut(nil) }
            NSApp?.setActivationPolicy(.accessory)
        } catch {
            self.error = "Couldn’t start the game: \(error.localizedDescription)"
        }
    }

    private func gameEnded(crashed: Bool) {
        running = false
        checkFiles()
        error = crashed ? "The game stopped unexpectedly. File > Show Log says more." : nil
#if !LAUNCHER_TEST
        NSApp.setActivationPolicy(.regular)
        NSApp.windows.first { $0.canBecomeMain }?.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
#endif
    }
}
