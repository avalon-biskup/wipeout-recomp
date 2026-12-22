// Track editor icon: swift app/editor-icon.swift OUT.iconset
import AppKit
let out = CommandLine.arguments[1]; try! FileManager.default.createDirectory(atPath: out, withIntermediateDirectories: true)
func draw(_ n: Int) -> Data {
    let r = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: n, pixelsHigh: n, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r); let k = CGFloat(n)/1024, t = NSAffineTransform(); t.scale(by: k); t.concat()
    let box = NSBezierPath(roundedRect: NSRect(x: 100, y: 100, width: 824, height: 824), xRadius: 185, yRadius: 185); NSGradient(colors: [NSColor(red: 0.10, green: 0.13, blue: 0.24, alpha: 1), NSColor(red: 0.25, green: 0.31, blue: 0.52, alpha: 1)])!.draw(in: box, angle: 90)
    let p = NSBezierPath(); p.move(to: NSPoint(x: 270, y: 400)); p.curve(to: NSPoint(x: 470, y: 740), controlPoint1: NSPoint(x: 270, y: 620), controlPoint2: NSPoint(x: 330, y: 740)); p.curve(to: NSPoint(x: 610, y: 560), controlPoint1: NSPoint(x: 600, y: 740), controlPoint2: NSPoint(x: 560, y: 640)); p.curve(to: NSPoint(x: 750, y: 400), controlPoint1: NSPoint(x: 650, y: 495), controlPoint2: NSPoint(x: 750, y: 510)); p.curve(to: NSPoint(x: 510, y: 270), controlPoint1: NSPoint(x: 750, y: 300), controlPoint2: NSPoint(x: 640, y: 270)); p.curve(to: NSPoint(x: 270, y: 400), controlPoint1: NSPoint(x: 370, y: 270), controlPoint2: NSPoint(x: 270, y: 290)); p.close(); p.lineJoinStyle = .round
    p.lineWidth = 92; NSColor(white: 0.95, alpha: 1).setStroke(); p.stroke(); p.lineWidth = 62; NSColor(red: 0.16, green: 0.17, blue: 0.25, alpha: 1).setStroke(); p.stroke()
    for (x, y, sel) in [(270, 400, false), (470, 740, true), (610, 560, false), (750, 400, false), (510, 270, false)] as [(CGFloat, CGFloat, Bool)] { let q: CGFloat = sel ? 52 : 38, d = NSBezierPath(ovalIn: NSRect(x: x-q, y: y-q, width: 2*q, height: 2*q)); (sel ? NSColor(red: 1, green: 0.8, blue: 0.1, alpha: 1) : NSColor(red: 0.25, green: 0.8, blue: 1, alpha: 1)).setFill(); d.fill(); NSColor.white.setStroke(); d.lineWidth = 12; d.stroke() }
    NSGraphicsContext.restoreGraphicsState(); return r.representation(using: .png, properties: [:])!
}
for s in [16, 32, 128, 256, 512] { try! draw(s).write(to: URL(fileURLWithPath: "\(out)/icon_\(s)x\(s).png")); try! draw(2*s).write(to: URL(fileURLWithPath: "\(out)/icon_\(s)x\(s)@2x.png")) }
