// The 3D view: fly freely or ride the lap; points can be picked and dragged here too.
import SwiftUI
import simd
import MetalKit
import GameController

struct View3D: NSViewRepresentable {
    @ObservedObject var editor: Editor
    func makeNSView(context: Context) -> FlyView { FlyView(editor) }
    func updateNSView(_ v: FlyView, context: Context) {}
}

final class FlyView: MTKView, MTKViewDelegate {
    private let ed: Editor; private var keys = Set<UInt16>(), last = CACurrentMediaTime(), velocity = V3.zero, lookOff = (0.0, 0.0), steer = 0.0, down = CGPoint.zero, moved = false, holding: UUID?, orbit = false, stale = false, ticked = 0.0
    init(_ e: Editor) {
        ed = e; super.init(frame: .zero, device: Renderer.device); delegate = self; colorPixelFormat = .bgra8Unorm; depthStencilPixelFormat = .depth32Float; clearDepth = 0; sampleCount = Renderer.samples; preferredFramesPerSecond = 60; clearColor = MTLClearColor(red: 0.05, green: 0.06, blue: 0.09, alpha: 1)
        setAccessibilityElement(true); setAccessibilityRole(.group); setAccessibilityLabel("3D view of the track")
    }
    required init(coder: NSCoder) { fatalError() }
    override var acceptsFirstResponder: Bool { true }
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
    override func resignFirstResponder() -> Bool { keys = []; return true }
    override func viewDidMoveToWindow() { super.viewDidMoveToWindow(); if let w = window { NotificationCenter.default.addObserver(forName: NSWindow.didResignKeyNotification, object: w, queue: .main) { [weak self] _ in self?.keys = [] } } }

    // keys by position, so they work on any keyboard layout
    private static let used: Set<UInt16> = [13, 1, 0, 2, 12, 14, 49, 123, 124, 125, 126]
    override func keyDown(with e: NSEvent) {
        if e.modifierFlags.contains(.command) { super.keyDown(with: e); return }
        switch e.keyCode { case 51, 117: ed.deleteSelection(); case 53: if ed.riding { ed.riding = false } else { ed.selected = nil; ed.selectedPad = nil }; case 36: ed.riding ? (ed.riding = false) : ed.ride(from: ed.viewRow); case let k where Self.used.contains(k): keys.insert(k); default: super.keyDown(with: e) }
    }
    override func keyUp(with e: NSEvent) { keys.remove(e.keyCode) }
    private func on(_ k: UInt16...) -> Double { k.contains { keys.contains($0) } ? 1 : 0 }

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}
    func draw(in view: MTKView) {
        let now = CACurrentMediaTime(), dt = min(0.05, now - last); last = now; step(dt)
        let g = ed.renderer.ground; if clearColor.red != g.x || clearColor.blue != g.z { clearColor = MTLClearColor(red: g.x, green: g.y, blue: g.z, alpha: 1) }
        guard let p = currentRenderPassDescriptor, let d = currentDrawable, let c = Renderer.queue?.makeCommandBuffer() else { return }; ed.renderer.draw(p, c, drawableSize); c.present(d); c.commit()
    }
    private func step(_ dt: Double) {
        guard let b = ed.built else { return }; let g = window?.isKeyWindow == true ? GCController.current?.extendedGamepad : nil; func ax(_ v: Float?) -> Double { let x = Double(v ?? 0); return abs(x) < 0.12 ? 0 : x }
        let fast = NSEvent.modifierFlags.contains(.shift) && window?.isKeyWindow == true ? 4.0 : 1.0, r = ed.renderer, old = r.camera.pos, oldYaw = r.camera.yaw
        if ed.riding {
            let N = Double(b.row.count), v = max(0, min(20000, ed.speed + (on(13, 126) - on(1, 125) + ax(g?.rightTrigger.value) - ax(g?.leftTrigger.value))*9000*dt)); if v != ed.speed { ed.speed = v }
            let i = Int(ed.rideRow) % b.row.count, len = max(200, distance(b.row[i], b.row[(i+1) % b.row.count])); ed.rideRow = (ed.rideRow + ed.speed*dt/len).truncatingRemainder(dividingBy: N)
            let want = on(2, 124) - on(0, 123) + ax(g?.leftThumbstick.xAxis.value); steer += (want - steer)*min(1, dt*6); ed.rideSide = max(-0.8, min(0.8, ed.rideSide + steer*dt*1.1))
            var c = Renderer.seat(b, ed.rideRow, side: ed.rideSide); if !orbit { lookOff.0 *= max(0, 1 - dt*4); lookOff.1 *= max(0, 1 - dt*4) }; let gx = ax(g?.rightThumbstick.xAxis.value), gy = ax(g?.rightThumbstick.yAxis.value); if gx != 0 || gy != 0 { lookOff = (gx*1.4, gy*0.6) }
            c.yaw += lookOff.0; c.pitch = max(-1.5, min(1.5, c.pitch + lookOff.1)); c.roll += steer*0.10; r.camera = c
        } else {
            r.camera.roll *= max(0, 1 - dt*8); r.camera.yaw += (on(124) - on(123) + ax(g?.rightThumbstick.xAxis.value))*1.5*dt; r.camera.pitch = max(-1.55, min(1.55, r.camera.pitch + ax(g?.rightThumbstick.yAxis.value)*1.1*dt))
            let (_, _, f) = r.camera.axes, s = r.camera.flatRight; let want = (f*(on(13, 126) - on(1, 125) + ax(g?.leftThumbstick.yAxis.value)) + s*(on(2) - on(0) + ax(g?.leftThumbstick.xAxis.value)) + V3(0, -1, 0)*(on(14, 49) - on(12) + ax(g?.rightTrigger.value) - ax(g?.leftTrigger.value)))*14000*fast
            velocity += (want - velocity)*min(1, dt*8); if length(velocity) < 20 { velocity = .zero }; r.camera.pos += velocity*dt; r.camera.pos = simd_clamp(r.camera.pos, V3(repeating: -600_000), V3(repeating: 600_000))
        }
        if r.camera.pos != old || r.camera.yaw != oldYaw { stale = true }; if stale, last - ticked > 0.06 { stale = false; ticked = last; ed.cameraMoved() }   // the map need not follow every frame
    }

    // MARK: mouse

    private func at(_ e: NSEvent) -> CGPoint { let p = convert(e.locationInWindow, from: nil); return CGPoint(x: p.x, y: bounds.height - p.y) }
    private func pick(_ p: CGPoint) -> UUID? { guard ed.showPoints else { return nil }; var best: (Double, UUID)?
        for q in ed.doc.points { let up = q.id == ed.selected ? 2600.0 : 2200; if let s = ed.renderer.project(q.pos - V3(0, up, 0), bounds.size) { let d = hypot(s.x-p.x, s.y-p.y), far = distance(q.pos, ed.renderer.camera.pos); if d < 18, best == nil || d + far/20000 < best!.0 { best = (d + far/20000, q.id) } } }; return best?.1 }
    override func mouseDown(with e: NSEvent) { window?.makeFirstResponder(self); down = at(e); moved = false; holding = pick(down); orbit = holding == nil; if let h = holding { ed.selected = h; ed.grab() } }
    override func mouseDragged(with e: NSEvent) {
        let p = at(e); if !moved, hypot(p.x-down.x, p.y-down.y) < 4 { return }; moved = true
        if let h = holding, let q = ed.doc.points.first(where: { $0.id == h }) { let r = ed.renderer
            if e.modifierFlags.contains(.option) { let d = dot(q.pos - r.camera.pos, r.camera.forward), k = 2*tan(Renderer.fov/2)/bounds.height*max(1000, d); ed.movePoint(h, to: q.pos + V3(0, e.deltaY*k, 0)) }
            else { let a = r.ray(CGPoint(x: p.x - e.deltaX, y: p.y - e.deltaY), bounds.size), c = r.ray(p, bounds.size), y = q.pos.y - 2600 - r.camera.pos.y; guard a.y*y > 0, c.y*y > 0 else { return }; var m = c*(y/c.y) - a*(y/a.y); let l = length(m); if l > 12000 { m *= 12000/l }; ed.movePoint(h, to: q.pos + V3(m.x, 0, m.z)) }
        } else if ed.riding { lookOff.0 += e.deltaX*0.005; lookOff.1 -= e.deltaY*0.005 } else { turn(e) }
    }
    private func turn(_ e: NSEvent) { ed.renderer.camera.yaw += e.deltaX*0.004; ed.renderer.camera.pitch = max(-1.55, min(1.55, ed.renderer.camera.pitch - e.deltaY*0.004)) }
    override func mouseUp(with e: NSEvent) { if holding != nil { ed.release("Move Point") } else if !moved { ed.selected = nil; ed.selectedPad = nil }; holding = nil; orbit = false }
    override func rightMouseDown(with e: NSEvent) { window?.makeFirstResponder(self) }
    override func rightMouseDragged(with e: NSEvent) { if !ed.riding { turn(e) } }
    override func scrollWheel(with e: NSEvent) { guard !ed.riding else { return }; let k = e.hasPreciseScrollingDeltas ? 90.0 : 1200; ed.renderer.camera.pos += ed.renderer.camera.forward*(e.scrollingDeltaY*k); ed.cameraMoved() }
    override func magnify(with e: NSEvent) { guard !ed.riding else { return }; ed.renderer.camera.pos += ed.renderer.camera.forward*(e.magnification*40000); ed.cameraMoved() }
}
