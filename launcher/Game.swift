// The launcher's settings, and starting the game (the engine beside it in the app).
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

@MainActor
struct Settings: Equatable {
    var fullscreen = false
    var shape = Shape.classic
    var windowSize = WindowSize(960, 720)
    var upscaling = Launcher.canUpscale
    var smooth = true
    var enhanced = true
    var intro = true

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
    }

    var arguments: [String] {
        ["--ratio", shape.rawValue, "--metalfx", upscaling && enhanced ? "on" : "off", intro ? "--intro" : "--no-intro"]
            + (fullscreen ? ["--fullscreen"] : ["--window", windowSize.argument])
    }
    var environment: [String: String] {
        var e: [String: String] = [:]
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
    static let engine = Bundle.main.bundleURL.appendingPathComponent("Contents/MacOS/engine")
    /// The engine keeps its saves there (app_root in runtime/main.c).
    static let support = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Wipeout")
    static let saves = support.appendingPathComponent("save")
    static let log = FileManager.default.urls(for: .libraryDirectory, in: .userDomainMask)[0].appendingPathComponent("Logs/Wipeout/game.log")
    let defaults: UserDefaults

    init(defaults: UserDefaults = .standard) {
        self.defaults = defaults
        settings = Settings(defaults, oldSaves: Self.saves)
        GameData.clean(Self.support)
        checkFiles()
    }

    var canPlay: Bool { if case .ready = files { return true } else { return false } }
    var isAdding: Bool { if case .adding = files { return true } else { return false } }
    func checkFiles() { if !isAdding { files = GameData.isReady(in: Self.support) ? .ready : .missing } }

    func chooseFiles() {
        guard !running, !isAdding else { return }
        let panel = NSOpenPanel()
        panel.message = "Choose your copy of Wipeout: the CD image (.cue), the eXoDOS .zip, or the folder where it is installed"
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
            let failure: String?
            do { try GameData.add(chosen, to: support); failure = nil } catch { failure = error.localizedDescription }
            await MainActor.run {
                self.files = .missing
                self.checkFiles()
                self.error = failure
            }
        }
    }

    func saveSettings() { settings.write(to: defaults) }

    func showSaves() {
        try? FileManager.default.createDirectory(at: Self.saves, withIntermediateDirectories: true)
        NSWorkspace.shared.open(Self.saves)
    }

    func play() {
        checkFiles()
        guard !running, canPlay else { return }
        saveSettings()
        error = nil
        let process = Process(), fm = FileManager.default, env = ProcessInfo.processInfo.environment
        process.executableURL = Self.engine
        // tests/launcher.sh starts the packaged app unseen
        process.arguments = settings.arguments + (env["WIPEOUT_ARGS"]?.split(separator: " ").map(String.init) ?? [])
        process.environment = env.merging(settings.environment) { $1 }
        try? fm.createDirectory(at: Self.log.deletingLastPathComponent(), withIntermediateDirectories: true)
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
