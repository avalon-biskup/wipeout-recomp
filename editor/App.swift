import SwiftUI
import simd

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ n: Notification) { let plain = n.userInfo?[NSApplication.launchIsDefaultUserInfoKey] as? Bool ?? true; DispatchQueue.main.asyncAfter(deadline: .now() + (plain ? 0.4 : 3)) { let c = NSDocumentController.shared; if c.documents.isEmpty { c.newDocument(nil) } } }   // unless a file is being opened
}
@main struct TrackEditorApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var delegate
    init() {
        UserDefaults.standard.register(defaults: ["NSShowAppCentricOpenPanelInsteadOfUntitledFile": false])   // start with the welcome screen, not a file picker
        if let i = CommandLine.arguments.firstIndex(of: "--selftest") { SelfTest.run(Array(CommandLine.arguments[(i+1)...])) }
    }
    var body: some Scene {
        DocumentGroup(newDocument: { Editor() }) { f in Workspace(editor: f.document).frame(minWidth: 980, minHeight: 620) }
            .defaultSize(width: 1380, height: 860)
            .commands {
                CommandGroup(after: .pasteboard) { Button("Delete Point or Pad") { Focus.editor?.deleteSelection() } }
                CommandMenu("Track") {
                    Button("Test Drive") { NotificationCenter.default.post(name: .testDrive, object: Focus.editor) }.keyboardShortcut("r"); Divider()
                    Button("Ride the Lap") { Focus.editor?.ride() }.keyboardShortcut("l"); Button("See the Whole Track") { Focus.editor?.lookDown() }.keyboardShortcut("0"); Button("Show or Hide Points") { Focus.editor?.showPoints.toggle() }.keyboardShortcut("p", modifiers: [.command, .shift]) ; Divider()
                    Button("Put Start Line Here") { Focus.editor?.startHere() }
                }
                CommandGroup(replacing: .help) {}
            }
    }
}
extension Notification.Name { static let testDrive = Notification.Name("testDrive") }
enum Focus { static weak var editor: Editor? }   // the document in front, for the menus

struct Workspace: View {
    @ObservedObject var editor: Editor
    @StateObject private var drive = TestDrive()
    @Environment(\.undoManager) private var undo
    @Environment(\.controlActiveState) private var active
    @AppStorage("pilot") private var pilot = 0
    @AppStorage("rivals") private var rivals = true
    @AppStorage("wide") private var wide = true

    var body: some View {
        Group { if editor.isEmpty { Welcome { editor.start($0) } } else { main } }
            .onAppear { editor.undo = undo; Focus.editor = editor }.onChange(of: undo) { _, u in editor.undo = u }.onChange(of: active) { _, a in if a == .key { Focus.editor = editor } }
            .onReceive(NotificationCenter.default.publisher(for: .testDrive)) { if ($0.object as? Editor) === editor { go() } }
            .onDisappear { drive.stop() }
            .alert("Test drive", isPresented: .init(get: { drive.error != nil }, set: { if !$0 { drive.error = nil } })) { Button("OK") {} } message: { Text(drive.error ?? "") }
            .preferredColorScheme(.dark)
    }
    private var main: some View {
        HSplitView {
            VSplitView {
                View3D(editor: editor).frame(minWidth: 480, minHeight: 240).overlay(alignment: .bottomLeading) { hint }.overlay(alignment: .top) { if drive.running { running } }
                VStack(spacing: 0) { MapView(editor: editor).frame(minHeight: 130); Divider(); ProfileView(editor: editor).frame(height: 84) }.frame(minHeight: 220, idealHeight: 340)
            }.frame(minWidth: 480, maxWidth: .infinity, maxHeight: .infinity)
            Inspector(editor: editor).frame(minWidth: 270, idealWidth: 290, maxWidth: 360, maxHeight: .infinity)
        }
        .toolbar {
            ToolbarItem(placement: .principal) { Picker("Camera", selection: .init(get: { editor.riding }, set: { $0 ? editor.ride(from: editor.viewRow) : (editor.riding = false) })) { Text("Fly").tag(false); Text("Ride").tag(true) }.pickerStyle(.segmented).help("Fly around freely, or ride the lap from a ship's seat (Return)") }
            ToolbarItem { Button { editor.lookDown() } label: { Label("Whole Track", systemImage: "map") }.help("See the whole track") }
            ToolbarItem { Toggle(isOn: $editor.showPoints) { Label("Points", systemImage: "point.topleft.down.to.point.bottomright.curvepath") }.help("Show the points in 3D") }
            ToolbarItem { Menu { Picker("Pilot", selection: $pilot) { ForEach(pilots.indices, id: \.self) { Text(pilots[$0]).tag($0) } }; Toggle("Race Against Rivals", isOn: $rivals); Toggle("Widescreen", isOn: $wide) } label: { Label("Race Options", systemImage: "slider.horizontal.3") }.help("Pilot, rivals and screen shape") }
            ToolbarItem(placement: .primaryAction) { Button(action: go) { Label("Test Drive", systemImage: "play.fill").labelStyle(.titleAndIcon) }.buttonStyle(.borderedProminent).disabled(drive.running || editor.problem != nil || editor.built?.canDrive != true).help(editor.built?.canDrive == true ? "Race this track in the real game (Command-R)" : "Fix the problems listed on the right first") }
        }
    }
    private func go() { guard let b = editor.built, b.canDrive, editor.problem == nil else { NSSound.beep(); return }; editor.riding = false; drive.start(b, pilot: pilot, rivals: rivals, wide: wide) }
    private var hint: some View {
        Text(editor.riding ? "↑ ↓ speed   ← → steer   drag to look around   Esc to fly   ·   \(Int(editor.speed)) units/s" : "W A S D move   Q E down, up   drag to look   Shift fast   Return to ride   ·   drag a point to move it, Option-drag for height")
            .font(.caption).padding(.horizontal, 9).padding(.vertical, 5).background(.black.opacity(0.5), in: RoundedRectangle(cornerRadius: 6)).padding(10).allowsHitTesting(false)
    }
    private var running: some View { HStack(spacing: 10) { ProgressView().controlSize(.small); Text("Racing in the game window. Esc there ends the race."); Button("Stop") { drive.stop() } }.padding(10).background(.regularMaterial, in: RoundedRectangle(cornerRadius: 8)).padding(12) }
}

// MARK: first screen

struct Welcome: View {
    let choose: (TrackDoc) -> Void; @State private var fresh = false; @State private var error: String?
    var body: some View {
        ScrollView { VStack(spacing: 18) {
            Text("Make a Wipeout track").font(.largeTitle.bold()).padding(.top, 34)
            Picker("", selection: $fresh) { Text("Reshape an original").tag(false); Text("Build a new circuit").tag(true) }.pickerStyle(.segmented).labelsHidden().frame(width: 360)
            Text(fresh ? "Start from a simple loop and shape it freely. Pick the circuit whose road, scenery and sky it should use." : "Bend, raise, widen or tilt one of the game's circuits. Its scenery, tunnels, jumps and forks come along.").foregroundStyle(.secondary).multilineTextAlignment(.center).frame(maxWidth: 520)
            LazyVGrid(columns: [GridItem(.adaptive(minimum: 190), spacing: 14)], spacing: 14) { ForEach(circuits) { c in
                Button { do { choose(fresh ? .blank(c.id) : try .reshape(c.id)) } catch { self.error = error.localizedDescription } } label: { VStack(spacing: 0) { Thumb(circuit: c, fresh: fresh).frame(height: 124); Text(c.name).font(.headline).frame(maxWidth: .infinity).padding(8) }.background(.quaternary, in: RoundedRectangle(cornerRadius: 10)).clipShape(RoundedRectangle(cornerRadius: 10)) }.buttonStyle(.plain).accessibilityLabel(c.name)
            } }.frame(maxWidth: 860).padding(.horizontal, 24)
            if let error { Text(error).foregroundStyle(.red) }
            Text("To open a saved track, choose File > Open.").font(.callout).foregroundStyle(.secondary).padding(.bottom, 24)
        }.frame(maxWidth: .infinity) }
    }
}
struct Thumb: View { // the view from the grid, with the lap drawn over it
    let circuit: Circuit, fresh: Bool; private static var cache: [Int: (CGImage?, [CGPoint])] = [:]
    var body: some View { let (image, line) = Self.make(circuit, fresh)
        ZStack { Color.black.overlay { if let image { Image(decorative: image, scale: 2).resizable().aspectRatio(contentMode: .fill).opacity(0.75) } }.clipped()
            GeometryReader { g in Path { p in let s = min(g.size.width, g.size.height) - 26; p.addLines(line.map { CGPoint(x: g.size.width/2 + $0.x*s, y: g.size.height/2 + $0.y*s) }); p.closeSubpath() }.stroke(.black.opacity(0.6), style: .init(lineWidth: 6, lineJoin: .round)).overlay { Path { p in let s = min(g.size.width, g.size.height) - 26; p.addLines(line.map { CGPoint(x: g.size.width/2 + $0.x*s, y: g.size.height/2 + $0.y*s) }); p.closeSubpath() }.stroke(.white, style: .init(lineWidth: 2.5, lineJoin: .round)) } } } }
    static let renderer = Renderer()
    static func make(_ c: Circuit, _ fresh: Bool) -> (CGImage?, [CGPoint]) { let k = c.id*2 + (fresh ? 1 : 0); if let x = cache[k] { return x }
        guard let d = fresh ? TrackDoc.blank(c.id) : try? TrackDoc.reshape(c.id), let b = try? Builder.build(d) else { return (nil, []) }; renderer.show(b); renderer.camera = Renderer.seat(b, Double(b.start - 9 + b.row.count), side: 0); renderer.camera.pos.y -= 500
        let lo = b.row.reduce(b.row[0], simd_min), hi = b.row.reduce(b.row[0], simd_max), m = (lo+hi)/2, s = max(hi.x-lo.x, hi.z-lo.z); let x = (renderer.picture(480, 270), b.row.map { CGPoint(x: ($0.x-m.x)/s, y: -($0.z-m.z)/s) }); cache[k] = x; return x }
}

// MARK: right-hand side

struct Inspector: View {
    @ObservedObject var editor: Editor
    var body: some View {
        Form {
            if let p = editor.point { pointSection(p) } else if let p = editor.pad { padSection(p) } else { Section { Text("Click a point on the map or in 3D to shape the road there. Double-click the road on the map to add a point.").font(.callout).foregroundStyle(.secondary) } }
            Section("Place on the road") {
                HStack { Button("Boost Left") { editor.addPad(.boost, .left) }; Button("Boost Right") { editor.addPad(.boost, .right) } }.buttonStyle(.bordered)
                HStack { Button("Weapon Left") { editor.addPad(.weapon, .left) }; Button("Weapon Right") { editor.addPad(.weapon, .right) } }.buttonStyle(.bordered)
                Button("Start Line Here") { editor.startHere() }
                Text("They go where the 3D view is looking. Drag pads on the map to move them.").font(.caption).foregroundStyle(.secondary)
            }
            checks
            Section("Track") {
                if editor.doc.fresh { Picker("Style", selection: .init(get: { editor.doc.circuit }, set: { editor.setTheme($0) })) { ForEach(circuits) { Text($0.name).tag($0.id) } }
                    Toggle("Tilt curves automatically", isOn: .init(get: { editor.doc.autoBank }, set: { v in editor.change("Automatic Tilt") { $0.autoBank = v } })) } else { LabeledContent("Based on", value: circuits[editor.doc.circuit-1].name) }
                Picker("Class", selection: .init(get: { editor.doc.rapier }, set: { editor.setClass($0) })) { Text("Venom").tag(false); Text("Rapier").tag(true) }.help("Rapier ships are faster")
                Toggle("Scenery", isOn: .init(get: { editor.doc.scenery }, set: { v in editor.change("Scenery") { $0.scenery = v } }))
                if let b = editor.built { LabeledContent("Sections", value: "\(b.row.count)"); LabeledContent("Points", value: "\(editor.doc.points.count)"); if b.dropped > 0 { LabeledContent("Scenery left out", value: "\(b.dropped) of \(b.original.objects.count)").help("Pieces that would have stood on the road") } }
            }
        }.formStyle(.grouped)
    }
    private func slider(_ t: String, _ v: Double, _ r: ClosedRange<Double>, _ text: String, _ set: @escaping (Double) -> Void) -> some View {
        VStack(alignment: .leading, spacing: 2) { LabeledContent(t, value: text); Slider(value: .init(get: { min(r.upperBound, max(r.lowerBound, v)) }, set: set), in: r) { on in on ? editor.grab() : editor.release("Change \(t)") }.labelsHidden().accessibilityLabel(t) }
    }
    private func pointSection(_ p: ControlPoint) -> some View {
        Section("Selected point") {
            slider("Height", -p.pos.y, -10000...70000, "\(Int(-p.pos.y))") { v in editor.movePoint(p.id, to: V3(p.pos.x, -v, p.pos.z)) }
            slider("Width", p.width, 0.6...2, "\(Int((p.width*100).rounded())) %") { v in editor.editPoint("Change Width") { $0.width = abs(v-1) < 0.03 ? 1 : v } }
            slider("Tilt", p.bank, -40...40, p.bank == 0 ? "none" : "\(Int(abs(p.bank).rounded()))° \(p.bank > 0 ? "right" : "left")") { v in editor.editPoint("Change Tilt") { $0.bank = abs(v) < 1.5 ? 0 : v } }
            VStack(alignment: .leading, spacing: 2) { LabeledContent("Neighbours that follow", value: "\(Int(editor.softness))"); Slider(value: $editor.softness, in: 0...6, step: 1).labelsHidden().accessibilityLabel("Neighbours that follow") }.help("How many points on each side move along when you drag this one")
            HStack { Button("Add Next") { let b = editor.built!, r = editor.doc.fresh ? editor.nearestRow(p.pos) : p.key, s = editor.doc.points.map { editor.doc.fresh ? editor.nearestRow($0.pos) : $0.key }.sorted(); let n = s.first { $0 > r + 0.5 } ?? s[0] + Double(b.row.count); editor.addPoint(at: ((r+n)/2).truncatingRemainder(dividingBy: Double(b.row.count)).rounded()) }; Button("Delete", role: .destructive) { editor.deleteSelection() } }.buttonStyle(.bordered)
        }
    }
    private func padSection(_ p: Pad) -> some View {
        Section("Selected pad") {
            Picker("Kind", selection: .init(get: { p.kind }, set: { v in editor.editPad("Change Pad") { $0.kind = v } })) { Text("Boost").tag(Pad.Kind.boost); Text("Weapon").tag(Pad.Kind.weapon) }
            Picker("Side", selection: .init(get: { p.side }, set: { v in editor.editPad("Change Pad") { $0.side = v } })) { Text("Left").tag(Pad.Side.left); Text("Right").tag(Pad.Side.right) }.pickerStyle(.segmented)
            Stepper("Length: \(p.length)", value: .init(get: { p.length }, set: { v in editor.editPad("Change Pad") { $0.length = v } }), in: 1...8)
            HStack { Button("Show") { if let b = editor.built { editor.goTo(row: p.at*Double(b.row.count)) } }; Button("Delete", role: .destructive) { editor.deleteSelection() } }.buttonStyle(.bordered)
        }
    }
    private var checks: some View {
        Section("Checks") {
            if let p = editor.problem { Label(p, systemImage: "xmark.octagon.fill").foregroundStyle(.red) }
            else if let b = editor.built { if b.issues.isEmpty { Label("Ready to race", systemImage: "checkmark.circle.fill").foregroundStyle(.green) }
                ForEach(b.issues) { i in Button { editor.goTo(row: Double(i.row)) } label: { Label { Text(i.text).multilineTextAlignment(.leading) } icon: { Image(systemName: i.blocking ? "xmark.octagon.fill" : "exclamationmark.triangle.fill").foregroundStyle(i.blocking ? .red : .orange) } }.buttonStyle(.plain).help("Show this place") } }
        }
    }
}
