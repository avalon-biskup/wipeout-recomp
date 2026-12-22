// The map from above, and the height profile under it.
import SwiftUI
import simd

struct MapView: NSViewRepresentable {
    @ObservedObject var editor: Editor
    func makeNSView(context: Context) -> MapCanvas { MapCanvas(editor) }
    func updateNSView(_ v: MapCanvas, context: Context) { v.needsDisplay = true }
}
struct ProfileView: NSViewRepresentable {
    @ObservedObject var editor: Editor
    func makeNSView(context: Context) -> ProfileCanvas { ProfileCanvas(editor) }
    func updateNSView(_ v: ProfileCanvas, context: Context) { v.needsDisplay = true }
}
private let gold = NSColor(red: 1, green: 0.8, blue: 0.1, alpha: 1), cyan = NSColor(red: 0.25, green: 0.8, blue: 1, alpha: 1)
private func padColour(_ k: Pad.Kind) -> NSColor { k == .boost ? NSColor(red: 0.35, green: 0.6, blue: 1, alpha: 1) : NSColor(red: 1, green: 0.4, blue: 0.35, alpha: 1) }
private func rowColour(_ y: Double, _ lo: Double, _ hi: Double) -> NSColor { let t = hi - lo < 100 ? 0.3 : (hi - y)/(hi - lo); return NSColor(hue: 0.62 - 0.12*t, saturation: 0.35 - 0.2*t, brightness: 0.36 + 0.5*t, alpha: 1) }   // higher is lighter

class Canvas: NSView {
    let ed: Editor; var holding: UUID?, last = CGPoint.zero, moved = false
    init(_ e: Editor) { ed = e; super.init(frame: .zero); setAccessibilityElement(true); setAccessibilityRole(.group) }
    required init?(coder: NSCoder) { fatalError() }
    override var isFlipped: Bool { true }; override var acceptsFirstResponder: Bool { true }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    func at(_ e: NSEvent) -> CGPoint { convert(e.locationInWindow, from: nil) }
    override func keyDown(with e: NSEvent) { switch e.keyCode { case 51, 117: ed.deleteSelection(); case 53: ed.selected = nil; ed.selectedPad = nil; default: super.keyDown(with: e) } }
    func dot(_ p: CGPoint, _ r: Double, _ c: NSColor, ring: Bool = false) { let q = NSBezierPath(ovalIn: CGRect(x: p.x-r, y: p.y-r, width: 2*r, height: 2*r)); c.setFill(); q.fill(); (ring ? NSColor.white : NSColor.black.withAlphaComponent(0.6)).setStroke(); q.lineWidth = ring ? 2 : 1; q.stroke() }
    func label(_ s: String, _ p: CGPoint, _ c: NSColor = .white) { (s as NSString).draw(at: p, withAttributes: [.font: NSFont.systemFont(ofSize: 10, weight: .semibold), .foregroundColor: c]) }
}

final class MapCanvas: Canvas {
    private var centre = V3.zero, scale = 0.0, panning = false       // points per unit
    override init(_ e: Editor) { super.init(e); setAccessibilityLabel("Map of the track from above") }
    required init?(coder: NSCoder) { fatalError() }
    private func fit() { guard let b = ed.built, bounds.width > 40 else { return }; let lo = b.row.reduce(b.row[0], simd_min), hi = b.row.reduce(b.row[0], simd_max); centre = (lo+hi)/2; scale = min((bounds.width-50)/max(1, hi.x-lo.x), (bounds.height-50)/max(1, hi.z-lo.z)) }
    private var fitted: (Int, Bool)?, size = CGSize.zero
    private func view(_ p: V3) -> CGPoint { CGPoint(x: bounds.midX + (p.x-centre.x)*scale, y: bounds.midY - (p.z-centre.z)*scale) }
    private func world(_ p: CGPoint) -> V3 { V3(centre.x + (p.x-bounds.midX)/scale, 0, centre.z - (p.y-bounds.midY)/scale) }
    override func draw(_ dirty: NSRect) {
        NSColor(white: 0.09, alpha: 1).setFill(); bounds.fill(); guard let b = ed.built else { fitted = nil; return }
        if fitted == nil || fitted! != (ed.doc.circuit, ed.doc.fresh) || (size != bounds.size && !panned) { fit(); fitted = (ed.doc.circuit, ed.doc.fresh) }; size = bounds.size; guard scale > 0 else { return }
        NSColor(white: 1, alpha: 0.05).setStroke(); let g = NSBezierPath(), step = 20000.0, a = world(.zero), z = world(CGPoint(x: bounds.maxX, y: bounds.maxY)); if scale*step > 12 { for x in stride(from: (a.x/step).rounded(.up)*step, to: z.x, by: step) { let v = view(V3(x,0,0)).x; g.move(to: CGPoint(x: v, y: 0)); g.line(to: CGPoint(x: v, y: bounds.maxY)) }; for y in stride(from: (z.z/step).rounded(.up)*step, to: a.z, by: step) { let v = view(V3(0,0,y)).y; g.move(to: CGPoint(x: 0, y: v)); g.line(to: CGPoint(x: bounds.maxX, y: v)) } }; g.stroke()
        // alternate routes, then the lap, lower parts first so bridges look right
        let lap = Set(b.original.main); if !ed.doc.fresh { NSColor(white: 0.45, alpha: 1).setFill(); for (i, s) in b.mesh.sections.enumerated() where !lap.contains(i) { for f in b.mesh.faces[s.first..<s.first+s.count] where f.flags & 1 != 0 { quad((0..<4).map { let p = b.mesh.verts[Int(f.v[$0])]; return view(V3(Double(p.x), 0, Double(p.z))) }) } } }
        let n = b.row.count, ys = b.row.map(\.y), lo = ys.min()!, hi = ys.max()!, wide = max(1, 3/scale/2/2000)
        for i in (0..<n).sorted(by: { ys[$0] > ys[$1] }) where !b.gap[i] { let j = (i+1) % n, r0 = right(b.tangent[i])*b.half[i]*wide, r1 = right(b.tangent[j])*b.half[j]*wide; rowColour(ys[i], lo, hi).setFill(); quad([view(b.row[i]-r0), view(b.row[i]+r0), view(b.row[j]+r1), view(b.row[j]-r1)]) }
        for i in b.issues { let p = view(b.row[i.row % n]); (i.blocking ? NSColor.systemRed : .systemOrange).withAlphaComponent(0.35).setFill(); NSBezierPath(ovalIn: CGRect(x: p.x-16, y: p.y-16, width: 32, height: 32)).fill() }
        for p in ed.doc.pads { let on = p.id == ed.selectedPad; dot(view(padPlace(p, b)), on ? 6 : 3, padColour(p.kind), ring: on) }
        let s = b.start, across = right(b.tangent[s])*max(b.half[s], 7/scale), r = view(b.row[s] + across), line = NSBezierPath(); line.move(to: view(b.row[s] - across)); line.line(to: r); line.lineWidth = 4; NSColor.white.setStroke(); line.stroke()
        let t = b.tangent[s], o = view(b.row[s]); func rel(_ p: CGPoint, _ d: CGPoint, _ ahead: Double, _ side: Double) -> CGPoint { let x: Double = p.x + d.x*ahead - d.y*side, y: Double = p.y + d.y*ahead + d.x*side; return CGPoint(x: x, y: y) }
        func shape(_ p: CGPoint, _ d: CGPoint, _ a: [(Double, Double)], _ c: NSColor) { let q = NSBezierPath(); for (k, v) in a.enumerated() { let z = rel(p, d, v.0, v.1); if k == 0 { q.move(to: z) } else { q.line(to: z) } }; q.close(); c.setFill(); q.fill(); NSColor.black.setStroke(); q.stroke() }
        shape(o, CGPoint(x: t.x, y: -t.z), [(18, 0), (7, 5), (7, -5)], .white); label("START", CGPoint(x: r.x + 6, y: r.y - 6))
        for p in ed.doc.points where p.id != ed.selected { dot(view(p.pos), 4.5, cyan) }; if let p = ed.point { dot(view(p.pos), 7, gold, ring: true) }
        let c = ed.renderer.camera; shape(view(c.pos), CGPoint(x: sin(c.yaw), y: -cos(c.yaw)), [(11, 0), (-6, 6), (-3, 0), (-6, -6)], .systemGreen)
    }
    private func quad(_ p: [CGPoint]) { let q = NSBezierPath(); q.move(to: p[0]); for x in p.dropFirst() { q.line(to: x) }; q.close(); q.fill(); let c = NSGraphicsContext.current!.cgContext; c.saveGState(); q.lineWidth = 0.6; (NSColor(cgColor: .white)!.withAlphaComponent(0.06)).setStroke(); q.stroke(); c.restoreGState() }
    private var panned = false
    private func closest(_ a: [(CGPoint, UUID)], _ p: CGPoint, _ r: Double) -> UUID? { var best: UUID?, d = r; for (v, id) in a { let e: Double = hypot(v.x-p.x, v.y-p.y) - (id == ed.selected ? 4 : 0); if e < d { d = e; best = id } }; return best }
    private func pick(_ p: CGPoint) -> UUID? { closest(ed.doc.points.map { (view($0.pos), $0.id) }, p, 11) }
    private func padPlace(_ d: Pad, _ b: Built) -> V3 { let q = b.at((d.at*Double(b.row.count)).rounded(.down) + Double(d.length)/2), off: Double = d.side == .left ? -q.half/2 : q.half/2; return q.p + q.r*off }
    private func pickPad(_ p: CGPoint) -> UUID? { guard let b = ed.built else { return nil }; return closest(ed.doc.pads.map { (view(padPlace($0, b)), $0.id) }, p, 7) }
    private var holdingPad: UUID?
    override func mouseDown(with e: NSEvent) {
        window?.makeFirstResponder(self); guard scale > 0 else { return }; last = at(e); moved = false; panning = false; holding = pick(last); holdingPad = holding == nil ? pickPad(last) : nil
        if let h = holding { ed.selected = h; ed.grab() } else if let h = holdingPad { ed.selectedPad = h; ed.grab() }
        else if e.clickCount == 2 { let w = world(last), r = ed.nearestRow(w, flat: true); if let b = ed.built { let q = view(b.at(r).p); if hypot(q.x-last.x, q.y-last.y) < 16 { ed.addPoint(at: r) } else { ed.goTo(row: r) } } }
        else { panning = true }
    }
    override func mouseDragged(with e: NSEvent) {
        let p = at(e); if !moved, hypot(p.x-last.x, p.y-last.y) < 3 { return }; moved = true; guard scale > 0 else { return }
        if let h = holding, let q = ed.doc.points.first(where: { $0.id == h }) { ed.movePoint(h, to: q.pos + V3((p.x-last.x)/scale, 0, -(p.y-last.y)/scale)) }
        else if holdingPad != nil, let b = ed.built { let n = Double(b.row.count), w = world(p), r = ed.nearestRow(w, flat: true), q = b.at(r); var d = w - q.p; d.y = 0; ed.editPad("Move Pad") { $0.at = min(0.999999, (r.rounded(.down) + 0.5)/n); $0.side = simd.dot(d, q.r) < 0 ? .left : .right } }
        else if panning { centre.x -= (p.x-last.x)/scale; centre.z += (p.y-last.y)/scale; panned = true; needsDisplay = true }; last = p
    }
    override func mouseUp(with e: NSEvent) { if holding != nil { ed.release("Move Point") } else if holdingPad != nil { ed.release("Move Pad") } else if panning, !moved { ed.selected = nil; ed.selectedPad = nil }; holding = nil; holdingPad = nil; panning = false }
    private func zoom(_ k: Double, _ p: CGPoint) { guard scale > 0 else { return }; let w = world(p); scale = max(0.0002, min(0.05, scale*k)); let v = world(p); centre.x += w.x - v.x; centre.z += w.z - v.z; panned = true; needsDisplay = true }
    override func scrollWheel(with e: NSEvent) { zoom(exp(e.scrollingDeltaY*(e.hasPreciseScrollingDeltas ? 0.004 : 0.08)), at(e)) }
    override func magnify(with e: NSEvent) { zoom(1 + e.magnification, at(e)) }
    func showAll() { panned = false; fit(); needsDisplay = true }
    override func menu(for e: NSEvent) -> NSMenu? {
        guard ed.built != nil else { return nil }; let m = NSMenu(), r = ed.nearestRow(world(at(e)), flat: true); if let h = pick(at(e)) { ed.selected = h }
        func add(_ t: String, _ f: @escaping () -> Void) { let i = Item(t, f); m.addItem(i) }
        add("Add Point Here") { [ed] in ed.addPoint(at: r) }; if ed.selected != nil { add("Delete Point") { [ed] in ed.deleteSelection() } }; m.addItem(.separator()); add("Go Here in 3D") { [ed] in ed.goTo(row: r) }; add("Ride from Here") { [ed] in ed.ride(from: r) }; m.addItem(.separator()); add("Show Whole Track") { [weak self] in self?.showAll() }; return m
    }
    private final class Item: NSMenuItem { private let f: () -> Void; init(_ t: String, _ f: @escaping () -> Void) { self.f = f; super.init(title: t, action: #selector(go), keyEquivalent: ""); target = self }; required init(coder: NSCoder) { fatalError() }; @objc func go() { f() } }
}

/// The lap laid out from the start line: drag points up or down.
final class ProfileCanvas: Canvas {
    override init(_ e: Editor) { super.init(e); setAccessibilityLabel("Height of the track along the lap") }
    required init?(coder: NSCoder) { fatalError() }
    private var frozen: (Double, Double)?
    private func range(_ b: Built) -> (Double, Double) { if let f = frozen { return f }; let y = b.row.map(\.y), lo = y.min()!, hi = y.max()!, c = (lo+hi)/2, h = max(3000, (hi-lo)*0.6); return (c-h, c+h) }
    private func x(_ row: Double, _ b: Built) -> Double { let n = Double(b.row.count); var r = row - Double(b.start); if r < 0 { r += n }; return 12 + (bounds.width-24)*r/n }
    private func y(_ v: Double, _ b: Built) -> Double { let (a, c) = range(b); return 8 + (bounds.height-16)*(v-a)/(c-a) }
    private func rows(_ b: Built) -> [(UUID, Double, Double)] { ed.doc.points.map { ($0.id, ed.doc.fresh ? ed.nearestRow($0.pos) : $0.key, $0.pos.y) } }
    override func draw(_ dirty: NSRect) {
        NSColor(white: 0.12, alpha: 1).setFill(); bounds.fill(); guard let b = ed.built else { return }; let n = b.row.count
        let fill = NSBezierPath(), line = NSBezierPath(); fill.move(to: CGPoint(x: 12, y: bounds.maxY)); for k in 0...n { let i = (b.start+k) % n, p = CGPoint(x: 12 + (bounds.width-24)*Double(k)/Double(n), y: y(b.row[i].y, b)); fill.line(to: p); if k == 0 || b.gap[(i-1+n) % n] { line.move(to: p) } else { line.line(to: p) } }
        fill.line(to: CGPoint(x: bounds.maxX-12, y: bounds.maxY)); fill.close(); NSColor(hue: 0.58, saturation: 0.4, brightness: 0.5, alpha: 0.35).setFill(); fill.fill(); NSColor(white: 0.8, alpha: 1).setStroke(); line.lineWidth = 1.5; line.stroke()
        for (id, r, h) in rows(b) { let on = id == ed.selected; dot(CGPoint(x: x(r, b), y: y(h, b)), on ? 6 : 4, on ? gold : cyan, ring: on) }
        let c = x(ed.riding ? ed.rideRow : ed.nearestRow(ed.renderer.camera.pos), b), m = NSBezierPath(); m.move(to: CGPoint(x: c, y: 0)); m.line(to: CGPoint(x: c, y: bounds.maxY)); NSColor.systemGreen.withAlphaComponent(0.8).setStroke(); m.stroke(); label("HEIGHT", CGPoint(x: 14, y: 4), NSColor(white: 1, alpha: 0.5))
    }
    override func mouseDown(with e: NSEvent) {
        window?.makeFirstResponder(self); guard let b = ed.built else { return }; last = at(e); let p = last
        holding = rows(b).map { (hypot(x($0.1, b)-p.x, y($0.2, b)-p.y), $0.0) }.filter { $0.0 < 12 }.min { $0.0 < $1.0 }?.1; if let h = holding { ed.selected = h; frozen = range(b); ed.grab() } else { go(p, b) }
    }
    private func go(_ p: CGPoint, _ b: Built) { let n = Double(b.row.count); ed.goTo(row: (Double(b.start) + max(0, min(0.9999, (p.x-12)/(bounds.width-24)))*n).truncatingRemainder(dividingBy: n)) }
    override func mouseDragged(with e: NSEvent) { guard let b = ed.built else { return }; let p = at(e); if let h = holding, let q = ed.doc.points.first(where: { $0.id == h }) { let (a, c) = range(b); ed.movePoint(h, to: q.pos + V3(0, (p.y-last.y)*(c-a)/(bounds.height-16), 0)) } else { go(p, b) }; last = p }
    override func mouseUp(with e: NSEvent) { if holding != nil { ed.release("Change Height") }; holding = nil; frozen = nil; needsDisplay = true }
}
