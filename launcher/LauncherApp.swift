import SwiftUI

enum Look {
    static let background = Color(red: 0.07, green: 0.03, blue: 0.13)
    static let accent = Color(red: 0.90, green: 0.14, blue: 0.12)
    static let width: CGFloat = 740, header: CGFloat = 416
}

#if !LAUNCHER_TEST
@main
enum Start {
    @MainActor static func main() { if let code = Headless.run() { exit(code) }; LauncherApp.main() }
}
#endif
struct LauncherApp: App {
    @NSApplicationDelegateAdaptor(Delegate.self) private var delegate
    @StateObject private var game = Launcher()

    var body: some Scene {
        Window("Wipeout", id: "launcher") {
            LauncherView().environmentObject(game)
        }
        .windowStyle(.hiddenTitleBar)
        .windowResizability(.contentSize)
        .commands {
            CommandGroup(after: .newItem) {
                Button("Choose Game Data…") { game.chooseFiles() }.keyboardShortcut("o")
                Divider()
                Button("Show Saved Games in Finder") { game.showSaves() }
                Button("Show Log in Finder") { NSWorkspace.shared.activateFileViewerSelecting([Launcher.log]) }
            }
        }
    }

    final class Delegate: NSObject, NSApplicationDelegate {
        // The window is only hidden, not closed, while the game runs.
        func applicationShouldTerminateAfterLastWindowClosed(_ app: NSApplication) -> Bool { app.activationPolicy() == .regular }
    }
}

struct LauncherView: View {
    @EnvironmentObject private var game: Launcher
    @State private var dropTargeted = false
    @State private var showsButtons = false

    var body: some View {
        VStack(spacing: 0) {
            header
            VStack(spacing: 18) {
                titles
                HStack(alignment: .top, spacing: 36) { display; graphics }
                footer
            }
            // The hidden title bar still adds its height below the content.
            .padding(.horizontal, 24).padding(.top, 10)
        }
        .frame(width: Look.width)
        .frame(maxHeight: .infinity, alignment: .top)
        .background(Look.background.ignoresSafeArea())
        .preferredColorScheme(.dark)
        .tint(Look.accent)
        .ignoresSafeArea()
        .onChange(of: game.settings) { game.saveSettings() }
        .onChange(of: game.settings.title) { game.error = nil; game.checkFiles() }
        .onAppear { game.watchControllers() }
        .sheet(isPresented: $showsButtons, onDismiss: { game.remap(nil) }) { ButtonsView().environmentObject(game) }
        .dropDestination(for: URL.self) { urls, _ in
            guard let url = urls.first else { return false }
            game.use(url)
            return true
        } isTargeted: { dropTargeted = $0 }
        .overlay { if dropTargeted { Rectangle().strokeBorder(.tint, lineWidth: 4) } }
    }

    private var header: some View {
        Image(nsImage: NSImage(named: game.settings.title == .wipeout ? "header.jpg" : "header-\(game.settings.title.rawValue).jpg") ?? NSApp.applicationIconImage)
            .resizable().interpolation(.high).aspectRatio(contentMode: .fill)
            .frame(width: Look.width, height: Look.header).clipped()
            .overlay(alignment: .bottom) {
                LinearGradient(colors: [.clear, Look.background], startPoint: .top, endPoint: .bottom).frame(height: 70)
            }
            .accessibilityLabel(game.settings.title.entry)
    }

    private var titles: some View {
        Picker("Game", selection: Binding(get: { game.settings.title != .wipeout }, set: { game.settings.title = $0 ? game.settings.release : .wipeout })) {
            Text(Title.wipeout.entry).tag(false)
            Text(Title.w2097.entry).tag(true)
        }
        .pickerStyle(.segmented).controlSize(.large).labelsHidden()
        .disabled(game.isAdding)
    }

    private var display: some View {
        Group("Display") {
            Row("Mode") {
                Picker("Mode", selection: $game.settings.fullscreen) {
                    Text("Window").tag(false)
                    Text("Full screen").tag(true)
                }.pickerStyle(.segmented)
            }
            Row("Picture shape") {
                Picker("Picture shape", selection: Binding(get: { game.settings.shape }, set: { game.settings.reshape($0) })) {
                    ForEach(Shape.shown) { Text($0.rawValue).tag($0) }
                }.pickerStyle(.segmented)
            }
            Row("Window size") {
                Picker("Window size", selection: $game.settings.windowSize) {
                    ForEach(game.settings.shape.sizes) { Text($0.label).tag($0) }
                }.disabled(game.settings.fullscreen)
            }
            Row("Controller", beside: Button("Buttons…") { showsButtons = true }.disabled(game.settings.controller == .none).help("Choose what each button does")) {
                Picker("Controller", selection: $game.settings.controller) {
                    ForEach(game.controllerChoices) { c in Text(game.isConnected(c) ? c.name : c.name + " (off)").tag(c) }
                }
            }
            Row("Play the intro film") { Toggle("Play the intro film", isOn: $game.settings.intro).toggleStyle(.switch) }
        }
    }

    private var graphics: some View {
        Group("Graphics") {
            if game.settings.title == .wipeout {
                Row("Enhanced 3D") { Toggle("Enhanced 3D", isOn: $game.settings.enhanced).toggleStyle(.switch) }
                    .help("Draws the track about three times further, without gaps or warped textures")
                Row("MetalFX upscaling") {
                    Toggle("MetalFX upscaling", isOn: $game.settings.upscaling).toggleStyle(.switch)
                        .disabled(!Launcher.canUpscale || !game.settings.enhanced)
                }.help("Draws races at twice the resolution, then sharpens them to your screen")
                Row("60 frames a second") { Toggle("60 frames a second", isOn: $game.settings.smooth).toggleStyle(.switch) }
            } else {
                Row("High resolution") { Toggle("High resolution", isOn: $game.settings.sharp).toggleStyle(.switch) }
                Row("Smooth textures") { Toggle("Smooth textures", isOn: $game.settings.smoothTextures).toggleStyle(.switch) }
                Row("Brightness") {
                    Picker("Brightness", selection: $game.settings.light) { ForEach(Light.allCases) { Text($0.label).tag($0) } }
                }
            }
            Text(note).font(.callout).foregroundStyle(.secondary)
                .frame(maxWidth: .infinity, minHeight: 34, alignment: .topLeading)
                .fixedSize(horizontal: false, vertical: true)
        }
    }

    private var note: String {
        let s = game.settings
        if s.title != .wipeout {
            return (s.sharp ? "The 3D is drawn at four times the original resolution. " : "The original 640 × 480. ")
                + (s.shape == .classic ? "Wider pictures show more of the track." : "The wide picture shows more of the track.")
        }
        return (s.enhanced ? "Tracks are visible much further ahead. " : "The original 3D of 1995, with its short view. ")
            + (s.smooth ? "Races run at 60 frames a second." : "Races run at the original 30.")
    }

    private var footer: some View {
        HStack(spacing: 12) {
            VStack(alignment: .leading, spacing: 3) {
                if let error = game.error {
                    Text(error).font(.callout).foregroundStyle(Color(red: 1, green: 0.6, blue: 0.5))
                } else {
                    switch game.files {
                    case .ready: Text(game.hasMusic ? (game.settings.title == .wipeout ? "Ready to play" : "\(game.settings.title.name) is ready to play") : "Ready to play, without music: only a CD image with a .cue has it.").font(.callout)
                    case .adding(let name): Text("Copying the game from “\(name)”…").font(.callout)
                    case .missing:
                        Text("\(game.settings.title.entry) needs your copy of the game").font(.callout.weight(.semibold))
                        Text((game.settings.title == .wipeout ? "The CD image (.cue and .bin), a .zip of it such as eXoDOS or Redump, or the folder where it is installed." : "The CD image (.cue and .bin, or .iso), a .zip of it such as Redump, or the folder where it is installed.") + " Choose it, or drop it here. This is only asked once.")
                            .font(.caption).foregroundStyle(.secondary)
                    }
                }
            }.fixedSize(horizontal: false, vertical: true)
            Spacer(minLength: 12)
            switch game.files {
            case .ready:
                Button("Show Saves") { game.showSaves() }.controlSize(.large)
                Button { game.play() } label: { Text("Play").frame(width: 110) }
                    .buttonStyle(.borderedProminent).controlSize(.large).keyboardShortcut(.defaultAction)
            case .adding: ProgressView().controlSize(.small)
            case .missing:
                Button("Choose Game Data…") { game.chooseFiles() }
                    .buttonStyle(.borderedProminent).controlSize(.large).keyboardShortcut(.defaultAction)
            }
        }
        .padding(.top, 4)
    }
}

private struct Group<Content: View>: View {
    let title: String
    @ViewBuilder let content: Content
    init(_ title: String, @ViewBuilder content: () -> Content) { self.title = title; self.content = content() }
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text(title).font(.title3.weight(.semibold)).accessibilityAddTraits(.isHeader)
            content
        }.frame(maxWidth: .infinity)
    }
}

private struct Row<Content: View, Beside: View>: View {
    let label: String, beside: Beside
    @ViewBuilder let content: Content
    init(_ label: String, beside: Beside = EmptyView(), @ViewBuilder content: () -> Content) { self.label = label; self.beside = beside; self.content = content() }
    var body: some View {
        HStack {
            Text(label).accessibilityHidden(true)
            Spacer()
            beside
            content.labelsHidden().frame(width: 160, alignment: .trailing)
        }.frame(height: 24)
    }
}
