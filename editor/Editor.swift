// The open document: the track being edited, its built form, selection and undo.
import SwiftUI
import simd
import UniformTypeIdentifiers

extension UTType { static let wipeTrack = UTType(exportedAs: "local.wipeout.track", conformingTo: .json) }
let pilots = ["John Dekka · AG Systems", "Daniel Chang · AG Systems", "Arial Tetsuo · Auricom", "Anastasia Cherovoski · Auricom", "Kel Solaar · Qirex", "Arian Tetsuo · Qirex", "Sofia de la Rente · Feisar", "Paul Jackson · Feisar"]

final class Editor: ReferenceFileDocument {
    static var readableContentTypes: [UTType] { [.wipeTrack] }
    @Published private(set) var doc = TrackDoc()
    @Published private(set) var built: Built?
    @Published var problem: String?                 // why the track cannot be built at all
    @Published var selected: UUID? { didSet { if selected != nil, selectedPad != nil { selectedPad = nil }; if selected != oldValue { refreshMarks() } } }
    @Published var selectedPad: UUID? { didSet { if selectedPad != nil, selected != nil { selected = nil }; if selectedPad != oldValue { refreshMarks() } } }
    @Published var softness = 2.0                   // how many neighbours follow a dragged point
    @Published var riding = false { didSet { if riding != oldValue { refreshMarks() } } }
    @Published var speed = 9000.0                   // units per second; about what the original ships do
    @Published var showPoints = true { didSet { refreshMarks() } }
    @Published var cameraTick = 0                   // the map follows the camera
    let renderer = Renderer()
    var rideRow = 0.0, rideSide = 0.0
    weak var undo: UndoManager?
    private var before: TrackDoc?

    init() {}
    init(configuration: ReadConfiguration) throws {
        guard let d = configuration.file.regularFileContents else { throw CocoaError(.fileReadCorruptFile) }; let t = try JSONDecoder().decode(TrackDoc.self, from: d)
        guard t.version <= 1 else { throw FormatError("This track was made with a newer version of the editor.") }
        guard (1...circuits.count).contains(t.circuit), t.points.count < 2000, t.points.allSatisfy({ p in (0..<3).allSatisfy { p.pos[$0].isFinite && abs(p.pos[$0]) < 1e8 } && p.width.isFinite && p.bank.isFinite && p.key.isFinite && p.key >= 0 }),
              t.start.isFinite, t.pads.allSatisfy({ $0.at.isFinite && $0.at >= 0 && $0.at < 1 && $0.length > 0 && $0.length < 200 }) else { throw FormatError("This track file is damaged.") }
        if !t.fresh, !t.points.isEmpty { let keys = t.points.map(\.key); guard Set(keys).count == keys.count, let o = try? Original.load(t.slot), keys.allSatisfy({ $0 < Double(o.main.count) }) else { throw FormatError("This track file is damaged.") } }
        doc = t; rebuild(); lookDown()
    }
    func snapshot(contentType: UTType) throws -> TrackDoc { doc }
    func fileWrapper(snapshot: TrackDoc, configuration: WriteConfiguration) throws -> FileWrapper { let e = JSONEncoder(); e.outputFormatting = [.prettyPrinted, .sortedKeys]; return FileWrapper(regularFileWithContents: try e.encode(snapshot)) }

    var isEmpty: Bool { doc.points.isEmpty }
    var point: ControlPoint? { doc.points.first { $0.id == selected } }
    var pad: Pad? { doc.pads.first { $0.id == selectedPad } }

    // MARK: changes

    func start(_ d: TrackDoc) { softness = d.fresh ? 0 : 2; change("New Track") { $0 = d }; lookDown() }
    /// One undoable change. Between `grab` and `release` many changes make one undo step.
    func change(_ name: String, _ f: (inout TrackDoc) -> Void) {
        let old = doc; var new = doc; f(&new); guard new != old else { return }
        if let b = before { new.start = new.start == old.start ? b.start : new.start; for i in new.pads.indices { if let p = b.pads.first(where: { $0.id == new.pads[i].id }), old.pads.first(where: { $0.id == p.id })?.at == new.pads[i].at, new.points != b.points { new.pads[i].at = p.at } }; Builder.keepPlaces(&new, from: b) }   // during a drag, always measure from its beginning
        else { Builder.keepPlaces(&new, from: old) }
        doc = new; rebuild(); if before == nil { record(old, name) }
    }
    func grab() { if before == nil { before = doc } }
    func release(_ name: String) { guard let b = before else { return }; before = nil; if b != doc { record(b, name) } }
    private func record(_ old: TrackDoc, _ name: String) {
        undo?.registerUndo(withTarget: self) { e in let now = e.doc; e.doc = old; if e.point == nil { e.selected = nil }; if e.pad == nil { e.selectedPad = nil }; e.rebuild(); e.record(now, name) }; undo?.setActionName(name)
    }
    private func rebuild() {
        if doc.points.isEmpty { built = nil; return }
        do { let b = try Builder.build(doc); built = b; problem = nil; renderer.show(b); refreshMarks() } catch { problem = error.localizedDescription }
    }

    func movePoint(_ id: UUID, to p: V3) {
        change("Move Point") { d in guard let i = d.points.firstIndex(where: { $0.id == id }) else { return }; let m = p - d.points[i].pos, n = d.points.count, r = min(Int(softness), (n-1)/2); d.points[i].pos = p.rounded()
            if r > 0 { for k in 1...r { let w = 0.5*(1 + cos(.pi*Double(k)/Double(r+1))); for j in [(i+k) % n, (i-k+n) % n] { d.points[j].pos = (d.points[j].pos + m*w).rounded() } } } }
    }
    func editPoint(_ name: String, _ f: (inout ControlPoint) -> Void) { guard let id = selected else { return }; change(name) { d in if let i = d.points.firstIndex(where: { $0.id == id }) { f(&d.points[i]) } } }
    func editPad(_ name: String, _ f: (inout Pad) -> Void) { guard let id = selectedPad else { return }; change(name) { d in if let i = d.pads.firstIndex(where: { $0.id == id }) { f(&d.pads[i]) } } }

    /// Add a point on the road at a row
    func addPoint(at row: Double) {
        guard let b = built else { return }; let p = b.at(row).p; var id: UUID?
        change("Add Point") { d in
            if d.fresh { // between the two points whose stretch of road this is
                let n = d.points.count, N = Double(b.row.count), at = d.points.map { q in nearestRow(q.pos) }; var best = 0
                for i in 0..<n { let a = at[i]; var e = at[(i+1) % n] - a; if e <= 0 { e += N }; var x = row - a; if x < 0 { x += N }; if x < e { best = i; break } }
                let a = d.points[best], c = d.points[(best+1) % n], q = ControlPoint(pos: p.rounded(), width: (a.width+c.width)/2, bank: (a.bank+c.bank)/2); d.points.insert(q, at: best+1); id = q.id
            } else { guard !d.points.contains(where: { abs($0.key - row) < 1 }), let c = try? Builder.reshapedCentre(d, row) else { return }
                let s = d.points.sorted { $0.key < $1.key }, i = s.lastIndex { $0.key < row } ?? s.count-1, a = s[i], e = s[(i+1) % s.count]; let q = ControlPoint(pos: c.rounded(), width: (a.width+e.width)/2, bank: (a.bank+e.bank)/2, key: row); d.points = (s + [q]).sorted { $0.key < $1.key }; id = q.id }
        }
        if let id { selected = id }
    }
    func deleteSelection() {
        if let id = selected { guard doc.points.count > 4 else { NSSound.beep(); return }; change("Delete Point") { $0.points.removeAll { $0.id == id } }; selected = nil }
        else if let id = selectedPad { change("Delete Pad") { $0.pads.removeAll { $0.id == id } }; selectedPad = nil }
    }
    /// The row now in view: where new pads go
    var viewRow: Double { if riding { return rideRow }; let c = renderer.camera, f = c.forward; let d = f.y > 0.05 ? min(40000, max(0, -c.pos.y - 0)/f.y) : 9000; return nearestRow(c.pos + f*d) }
    func addPad(_ k: Pad.Kind, _ side: Pad.Side) { guard let b = built else { return }; let N = Double(b.row.count); var r = viewRow; if riding { r += 8 }; r = r.truncatingRemainder(dividingBy: N); let p = Pad(kind: k, side: side, at: min(0.999999, (r.rounded(.down) + 0.5)/N), length: k == .boost ? 2 : 1); change("Add Pad") { $0.pads.append(p); $0.pads.sort { $0.at < $1.at } }; selectedPad = p.id }
    func startHere() { guard let b = built else { return }; let N = Double(b.row.count), r = viewRow.rounded()
        change("Move Start Line") { d in if d.fresh { d.start = r/N } else { let now = Double(b.start) - d.start*N; var s = (r - now)/N; s -= s.rounded(.down); d.start = s } } }
    func setClass(_ rapier: Bool) { change("Change Class") { $0.rapier = rapier } }
    func setTheme(_ c: Int) { change("Change Style") { $0.circuit = c } }

    // MARK: places

    func nearestRow(_ p: V3, flat: Bool = false) -> Double {
        guard let b = built else { return 0 }; let n = b.row.count; func d2(_ a: V3) -> Double { var d = p - a; if flat { d.y = 0 }; return length_squared(d) }
        let i = (0..<n).min { d2(b.row[$0]) < d2(b.row[$1]) }!; var best = (d2(b.row[i]), Double(i))
        for (a, s) in [((i-1+n) % n, Double(i)-1), (i, Double(i))] { let q = b.row[(a+1) % n] - b.row[a]; var v = p - b.row[a]; if flat { v.y = 0 }; let t = max(0, min(1, dot(v, q)/max(1, length_squared(q)))), e = d2(b.row[a] + q*t); if e < best.0 { best = (e, s+t) } }
        return best.1 < 0 ? best.1 + Double(n) : best.1 >= Double(n) ? best.1 - Double(n) : best.1
    }
    func lookDown() { guard let b = built else { return }; riding = false; let lo = b.row.reduce(b.row[0], simd_min), hi = b.row.reduce(b.row[0], simd_max), c = (lo+hi)/2, s = max(hi.x-lo.x, hi.z-lo.z); renderer.camera.pos = c + V3(0, -s*0.62, -s*0.72); renderer.camera.look(c - renderer.camera.pos); renderer.camera.roll = 0; cameraMoved() }
    /// The map follows, and far points stay large enough to grab
    func cameraMoved() { cameraTick &+= 1; if !riding { refreshMarks() } }
    func ride(from row: Double? = nil) { guard let b = built else { return }; rideRow = row ?? Double((b.start - 8 + b.row.count) % b.row.count); rideSide = 0; riding = true }
    func goTo(row: Double) { guard let b = built else { return }; if riding { rideRow = row; return }; renderer.camera = Renderer.seat(b, row - 5 + Double(b.row.count), side: 0); renderer.camera.pos.y -= 1800; renderer.camera.roll = 0; let l = b.at(row).p - renderer.camera.pos; renderer.camera.look(l); cameraMoved() }
    func refreshMarks() {
        guard let b = built else { renderer.show(marks: []); return }; var m: [Renderer.Mark] = []
        if showPoints, !riding { for p in doc.points { let on = p.id == selected; m.append(.init(p: p.pos - V3(0, on ? 2600 : 2200, 0), size: max(on ? 900 : 560, distance(p.pos, renderer.camera.pos)*(on ? 0.018 : 0.013)), colour: on ? [1, 0.82, 0.1] : [0.1, 0.8, 1], pole: on ? 2600 : 2200)) } }
        if let p = pad { let s = p.at*Double(b.row.count), q = b.at(s.rounded(.down) + Double(p.length)/2); m.append(.init(p: q.p + q.r*(p.side == .left ? -q.half/2 : q.half/2) - V3(0, 1100, 0), size: 420, colour: p.kind == .boost ? [0.3, 0.6, 1] : [1, 0.35, 0.3], pole: 1100)) }
        renderer.show(marks: m)
    }
}
