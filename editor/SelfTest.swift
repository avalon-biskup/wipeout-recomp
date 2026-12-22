// --selftest: checks that need no window. "--selftest export DIR TRACKFILE" writes a track's game files.
import Foundation
import simd

enum SelfTest {
    static func run(_ a: [String]) -> Never {
        do {
            if a.first == "export", a.count == 3 { let d = try JSONDecoder().decode(TrackDoc.self, from: Data(contentsOf: URL(fileURLWithPath: a[2]))), b = try Builder.build(d); for (n, x) in b.files() { try x.write(to: URL(fileURLWithPath: a[1]).appendingPathComponent(n)) }; print(b.original.slot); exit(0) }
            var bad = 0; func check(_ ok: Bool, _ t: String) { if !ok { bad += 1; print("FAILED", t) } }
            for c in circuits { for rapier in [false, true] {
                var d = try TrackDoc.reshape(c.id); d.rapier = rapier; if rapier { d.pads = try Original.load(d.slot).pads }; let b = try Builder.build(d), o = b.original, name = "\(c.name) \(rapier ? "Rapier" : "Venom")"
                check(b.mesh.encode() == o.mesh.encode() && Scenery.encode(b.objects) == Scenery.encode(o.objects), "\(name): unedited track changes"); check(b.issues.isEmpty, "\(name): original has issues")
                for k in stride(from: 0, to: d.points.count, by: 5) { var e = d; e.points[k].pos += V3(5000, -2000, 3000); e.points[k].width = 1.3; e.points[k].bank = 10; e.start = Double(k)/Double(d.points.count); let b = try Builder.build(e); check(sound(b), "\(name): edit at point \(k)") }
                for s in 0..<5 { var e = TrackDoc.blank(c.id); e.rapier = rapier; for i in e.points.indices { e.points[i].pos += V3(sin(Double(i*s))*8000, cos(Double(i+s))*1500, cos(Double(i*s+1))*8000) }; e.start = Double(s)/5; check(sound(try Builder.build(e)), "\(name): new circuit \(s)") }
                var big = TrackDoc.blank(c.id); for i in big.points.indices { big.points[i].pos *= V3(3.4, 1, 3.4) }; check(try !Builder.build(big).canDrive, "\(name): an overlong circuit is let through")
                var p = TrackDoc.blank(c.id); let was = try Builder.build(p), s0 = was.at(p.start*Double(was.row.count)).p, q = p; p.points[6].pos += V3(-30000, 0, 0); Builder.keepPlaces(&p, from: q); let now = try Builder.build(p); check(distance(now.at(p.start*Double(now.row.count)).p, s0) < 1500, "\(name): start line drifts")
                let j = try JSONDecoder().decode(TrackDoc.self, from: JSONEncoder().encode(d)); check(j == d, "\(name): save and open")
            } }
            print(bad == 0 ? "all checks passed" : "\(bad) failed"); exit(bad == 0 ? 0 : 1)
        } catch { print("FAILED", error.localizedDescription); exit(1) }
    }
    /// Every link, corner and list is in range and the files read back the same.
    static func sound(_ b: Built) -> Bool {
        let m = b.mesh, n = m.sections.count, dir = FileManager.default.temporaryDirectory.appendingPathComponent("wipetrack-test-\(getpid())"); try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true); defer { try? FileManager.default.removeItem(at: dir) }
        for (f, x) in b.files() { try? x.write(to: dir.appendingPathComponent(f)) }
        guard let r = try? TrackMesh(folder: dir), r.encode() == m.encode(), (try? Scenery.parse(Data(contentsOf: dir.appendingPathComponent("SCENE.PRM"))))?.count == b.objects.count else { return false }
        var i = 0, lap = 0; repeat { guard m.sections[m.sections[i].next].prev == i || m.sections[m.sections[i].next].flags & SectionFlag.junctionEnd != 0 else { return false }; i = m.sections[i].next; lap += 1 } while i != 0 && lap <= n
        return lap == b.row.count && m.sections.contains { $0.flags & SectionFlag.jump != 0 } && m.faces.allSatisfy { f in let l = length(V3(Double(f.n.x), Double(f.n.y), Double(f.n.z))); return abs(l - 4096) < 8 && f.tile < b.original.tiles.count }
    }
}
