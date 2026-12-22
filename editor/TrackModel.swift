// What the user edits (TrackDoc) and how it becomes a track the game can load (Built).
import Foundation
import simd

struct ControlPoint: Codable, Identifiable, Equatable {
    var id = UUID()
    var pos: V3
    var width = 1.0
    var bank = 0.0      // bank in degrees, positive: right side down
    var key = 0.0                                       // reshaped originals: the row of the original lap this point holds
}
struct Pad: Codable, Identifiable, Equatable {
    enum Kind: String, Codable { case boost, weapon }; enum Side: String, Codable { case left, right }
    var id = UUID()
    var kind: Kind
    var side: Side
    var at: Double      // share of the lap, 0..<1
    var length: Int     // sections
}
struct TrackDoc: Codable, Equatable {
    var version = 1, name = "My Track", circuit = 2, rapier = false
    var fresh = false               // false: an original lap, reshaped; true: a new road
    var points: [ControlPoint] = [], pads: [Pad] = [], start = 0.0, scenery = true, autoBank = true
    var slot: Int { let c = circuits[max(0, min(circuits.count, circuit) - 1)]; return rapier ? c.rapier : c.venom }

    static func reshape(_ circuit: Int) throws -> TrackDoc {
        var d = TrackDoc(); d.circuit = circuit; d.name = circuits[circuit-1].name + " remix"; let o = try Original.load(d.slot), M = o.main.count, n = max(12, M/12)
        d.points = (0..<n).map { let k = $0*M/n; return ControlPoint(pos: o.row[k], key: Double(k)) }; d.pads = o.pads; return d
    }
    static func blank(_ circuit: Int) -> TrackDoc {
        var d = TrackDoc(); d.circuit = circuit; d.fresh = true; d.name = "New circuit";
        let shape: [(Double, Double, Double)] = [(0,-30,0), (0,0,0), (0,30,-1), (12,62,-3), (44,74,-4.5), (70,52,-5), (66,18,-3.5), (88,-12,-3), (84,-48,-5), (52,-66,-4), (20,-62,-1.5)]   // thousands; up is negative
        d.points = shape.map { ControlPoint(pos: V3(($0.0 - 42)*1000, $0.2*1000 - 2000, $0.1*1000)) }
        d.start = 0.1; d.pads = [Pad(kind: .boost, side: .left, at: 0.2, length: 2), Pad(kind: .weapon, side: .left, at: 0.35, length: 1), Pad(kind: .weapon, side: .right, at: 0.35, length: 1), Pad(kind: .boost, side: .right, at: 0.6, length: 2), Pad(kind: .weapon, side: .left, at: 0.8, length: 1), Pad(kind: .weapon, side: .right, at: 0.8, length: 1)]
        return d
    }
}
extension V3 { func rounded() -> V3 { V3(x.rounded(), y.rounded(), z.rounded()) } }

struct Issue: Identifiable { var id: String { text }; let blocking: Bool, text: String, row: Int }
struct Built {
    var original: Original, mesh: TrackMesh, objects: [SceneObject]
    var row: [V3], tangent: [V3], lateral: [V3], half: [Double], gap: [Bool]    // one per section of the lap, in lap order
    var start = 0, issues: [Issue] = [], length = 0.0, dropped = 0, pointShare: [Double] = []    // new circuits: where in the lap each point is, 0..<1
    var canDrive: Bool { !issues.contains { $0.blocking } }
    func files() -> [String: Data] { var f = mesh.encode(); f["SCENE.PRM"] = Scenery.encode(objects); return f }
    /// Place at a fractional row
    func at(_ s: Double) -> (p: V3, t: V3, r: V3, half: Double) {
        let n = row.count, m = (s.truncatingRemainder(dividingBy: Double(n)) + Double(n)).truncatingRemainder(dividingBy: Double(n)), i = min(Int(m), n-1), j = (i+1) % n, f = m - Double(i)
        return (mix(row[i], row[j], t: f), normalize(mix(tangent[i], tangent[j], t: f)), mix(lateral[i], lateral[j], t: f), half[i]*(1-f) + half[j]*f)
    }
}

/// Smooth closed curve through values at increasing keys.
struct Loop {
    let k: [Double], v: [SIMD8<Double>], m: [SIMD8<Double>], period: Double
    init(_ keys: [Double], _ vals: [SIMD8<Double>], period P: Double) {
        k = keys; v = vals; period = P; let n = keys.count
        m = (0..<n).map { i in
            if n < 3 { return .zero }
            let h0 = keys[i] - keys[(i-1+n) % n] + (i == 0 ? P : 0), h1 = keys[(i+1) % n] - keys[i] + (i == n-1 ? P : 0), d0 = (vals[i] - vals[(i-1+n) % n])/h0, d1 = (vals[(i+1) % n] - vals[i])/h1
            return (d0*h1 + d1*h0)/(h0+h1)
        }
    }
    func at(_ x: Double) -> SIMD8<Double> {
        let n = k.count; if n == 1 { return v[0] }; var x = (x - k[0]).truncatingRemainder(dividingBy: period); if x < 0 { x += period }; x += k[0]
        var lo = 0, hi = n; while hi - lo > 1 { let c = (lo+hi)/2; if k[c] <= x { lo = c } else { hi = c } }
        let j = (lo+1) % n, h = (j == 0 ? k[0] + period : k[j]) - k[lo], t = (x - k[lo])/h, t2 = t*t, t3 = t2*t
        let a = v[lo]*(2*t3 - 3*t2 + 1), b = m[lo]*((t3 - 2*t2 + t)*h), c = v[j]*(3*t2 - 2*t3), d = m[j]*((t3 - t2)*h); return a + b + c + d
    }
}
private func pack(_ p: V3, _ w: Double, _ b: Double) -> SIMD8<Double> { SIMD8(p.x, p.y, p.z, w, b, 0, 0, 0) }
private extension SIMD8 where Scalar == Double { var xyz: V3 { V3(self[0], self[1], self[2]) } }
private func d3(_ p: I3) -> V3 { V3(Double(p.x), Double(p.y), Double(p.z)) }
private func i3(_ p: V3) -> I3 { let q = simd_clamp(p, V3(repeating: -1e9), V3(repeating: 1e9)); return I3(Int32(q.x.rounded()), Int32(q.y.rounded()), Int32(q.z.rounded())) }

extension Original {
    /// Position in the lap of each section, nil on alternate routes
    var lapPos: [Int: Int] { Dictionary(uniqueKeysWithValues: main.enumerated().map { ($1, $0) }) }
    /// The two road faces of a section: left, right
    func road(_ section: Int) -> [Int] { let s = mesh.sections[section]; return (s.first..<s.first+s.count).filter { mesh.faces[$0].flags & FaceFlag.road != 0 } }
    var pads: [Pad] {
        var out: [Pad] = []; let M = main.count
        for side in 0..<2 { for kind in [Pad.Kind.boost, .weapon] {
            func on(_ i: Int) -> Bool { let r = road(main[i % M]); return side < r.count && mesh.faces[r[side]].flags & (kind == .boost ? FaceFlag.boost : FaceFlag.weaponLeft | FaceFlag.weaponRight) != 0 }
            var i = 0; while i < M { if on(i) { var n = 1; while i+n < M && on(i+n) { n += 1 }; out.append(Pad(kind: kind, side: side == 0 ? .left : .right, at: (Double(i)+0.5)/Double(M), length: n)); i += n } else { i += 1 } }
        } }
        return out.sorted { $0.at < $1.at }
    }
    /// What pads and plain road look like here
    struct Look { var road = 0, pad: [String: (tile: Int, flip: Int)] = [:] }
    var look: Look {
        var l = Look(), plain: [Int: Int] = [:], c: [String: [Int: Int]] = [:]
        for i in main { for (k, f) in road(i).enumerated() where k < 2 { let x = mesh.faces[f], p = x.flags & FaceFlag.pads, side = k == 0 ? "left" : "right"
            if p == 0 { plain[x.tile, default: 0] += 1 } else { c[(p & FaceFlag.boost != 0 ? "boost" : "weapon") + side, default: [:]][x.tile*256 + x.flags & FaceFlag.flip, default: 0] += 1 } } }
        func top(_ d: [Int: Int]) -> Int? { d.max { ($0.value, $1.key) < ($1.value, $0.key) }?.key }
        l.road = top(plain) ?? 0; for (k, d) in c { if let t = top(d) { l.pad[k] = (t >> 8, t & 255) } }
        for k in ["boost", "weapon"] { for (a, b) in [("left", "right"), ("right", "left")] where l.pad[k+a] == nil { l.pad[k+a] = l.pad[k+b].map { ($0.tile, $0.flip ^ FaceFlag.flip) } } }
        return l
    }
}

enum Builder {
    static let wallOut = 580.0, wallUp = 490.0, spacing = 1530.0

    static func build(_ doc: TrackDoc) throws -> Built {
        let o = try Original.load(doc.slot); guard doc.points.count >= (doc.fresh ? 4 : 1) else { throw FormatError("A circuit needs at least 4 points.") }
        var b = doc.fresh ? try generate(doc, o) : try reshape(doc, o); check(&b, doc); return b
    }

    // MARK: reshape an original: everything keeps its place relative to the road

    struct Frame { var c0, t0, c1, t1: V3, w, bank: Double, still: Bool
        func move(_ p: V3) -> V3 {
            if still { return p }; let o = p - c0, along = dot(o, t0), lat = dot(o, right(t0))*w, cb = cos(bank), sb = sin(bank)
            return c1 + t1*along + right(t1)*(lat*cb - o.y*sb) + V3(0, lat*sb + o.y*cb, 0)
        }
    }
    static func frames(_ doc: TrackDoc, _ o: Original) -> [Frame] {
        let M = o.main.count, P = Double(M), pts = doc.points.sorted { $0.key < $1.key }
        let v = circuits[doc.circuit-1].venom, ref = v == o.slot ? o.row : { let r = (try? Original.load(v))?.row ?? o.row; return r.count == M ? r : o.row }()   // the two classes of a circuit can differ a little
        func c0(_ s: Double) -> V3 { let i = Int(s) % M; return mix(ref[i], ref[(i+1) % M], t: s - s.rounded(.down)) }
        let loop = Loop(pts.map(\.key), pts.map { pack($0.pos - c0($0.key), $0.width, $0.bank * .pi/180) }, period: P), d = (0..<M).map { loop.at(Double($0)) }
        let c1 = (0..<M).map { o.row[$0] + d[$0].xyz }, t1 = Curve.tangents(c1)
        return (0..<M).map { i in let w = min(3, max(0.3, d[i][3])), t = length(d[i].xyz) < 0.01 && distance(t1[i], o.tangent[i]) < 1e-9
            return Frame(c0: o.row[i], t0: o.tangent[i], c1: c1[i], t1: t1[i], w: w, bank: d[i][4], still: t && abs(w-1) < 1e-9 && abs(d[i][4]) < 1e-9) }
    }
    /// Middle of the road at a row of the original lap, after the edits (for new points)
    static func reshapedCentre(_ doc: TrackDoc, _ key: Double) throws -> V3 { let o = try Original.load(doc.slot), f = frames(doc, o), M = f.count, i = Int(key) % M; return mix(f[i].c1, f[(i+1) % M].c1, t: key - key.rounded(.down)) }

    static func reshape(_ doc: TrackDoc, _ o: Original) throws -> Built {
        let M = o.main.count, f = frames(doc, o), moved = f.contains { !$0.still }; var m = o.mesh; let pos = o.lapPos
        func move(_ p: V3, _ s: Double) -> V3 { let s = s.truncatingRemainder(dividingBy: Double(M)), i = min(Int(s), M-1), t = s - Double(i), a = f[i]; if t < 1e-9 { return a.move(p) }; let b = f[(i+1) % M]; return a.still && b.still ? p : mix(a.move(p), b.move(p), t: t) }
        if moved {
            var bind = [Double](repeating: -1, count: m.verts.count)
            func take(_ sec: Int, _ back: Double, _ front: Double) { let s = m.sections[sec]
                for x in m.faces[s.first..<s.first+s.count] { for k in 0..<4 { let v = Int(x.v[k]); guard bind[v] < 0 else { continue }; var e = k < 2 ? front : back
                    if k < 2, s.flags & SectionFlag.jump != 0, let p = pos[sec] { let a = o.row[p], d = o.row[(p+1) % M] - a; e = Double(p) + min(1, max(0, dot(d3(m.verts[v]) - a, d)/length_squared(d))) }   // road ends before a gap
                    bind[v] = e } }
                let e = (back+front)/2, i = i3(move(d3(s.centre), e)); m.sections[sec].centre = i }
            for (p, sec) in o.main.enumerated() { take(sec, Double(p), Double(p+1)) }
            var seen = Set(o.main)
            for (p, sec) in o.main.enumerated() { // alternate routes slide between the two places they join the lap
                var at = m.sections[sec].junction, chain: [Int] = []; while at >= 0, !seen.contains(at) { seen.insert(at); chain.append(at); at = m.sections[at].next }
                guard !chain.isEmpty, let q = pos[at] else { continue }; var a = Double(p+1); let e = Double(q < p ? q + M : q); if e < a { a = e }
                for (k, c) in chain.enumerated() { take(c, a + (e-a)*Double(k)/Double(chain.count), a + (e-a)*Double(k+1)/Double(chain.count)) }
            }
            for sec in m.sections.indices where !seen.contains(sec) { let c = d3(m.sections[sec].centre), n = (0..<M).min { distance_squared(o.row[$0], c) < distance_squared(o.row[$1], c) }!; take(sec, Double(n), Double(n)) }
            let old = m.verts; for v in m.verts.indices where bind[v] >= 0 { m.verts[v] = i3(move(d3(old[v]), bind[v])) }
            for i in m.faces.indices where (0..<4).contains(where: { let v = Int(m.faces[i].v[$0]); return old[v] != m.verts[v] }) { m.faces[i].n = normal(m, m.faces[i]) ?? m.faces[i].n }
        }
        // pads: those still where the original has them keep their look
        let look = o.look; var want: [Int: (Pad.Kind, Int)] = [:]   // face -> kind, side
        for p in doc.pads { let a = Int(p.at*Double(M)); for k in 0..<max(1, p.length) { let r = o.road(o.main[(a+k) % M]), s = p.side == .left ? 0 : 1; if s < r.count { want[r[s]] = (p.kind, s) } } }
        for sec in o.main { for f in o.road(sec) { let have = m.faces[f].flags & FaceFlag.pads, w = want[f]
            if let w, have != 0, (have & FaceFlag.boost != 0) == (w.0 == .boost) { continue }
            if have != 0 { m.faces[f].flags &= ~FaceFlag.pads; m.faces[f].tile = look.road }
            if let w { setPad(&m.faces[f], w.0, w.1, look) } } }
        let shift = ((Int((doc.start*Double(M)).rounded()) % M) + M) % M; if shift != 0 { renumber(&m, o.main, shift) }
        var b = Built(original: o, mesh: m, objects: o.objects, row: f.map(\.c1), tangent: f.map(\.t1), lateral: f.map { right($0.t1)*cos($0.bank) + V3(0, sin($0.bank), 0) }, half: zip(o.halfWidth, f).map { $0*$1.w }, gap: o.main.map { o.mesh.sections[$0].flags & SectionFlag.jump != 0 })
        b.start = ((pos[startSection[o.slot]] ?? 0) + shift) % M
        if !doc.scenery { b.objects = [] }
        else if moved { // scenery follows the nearby road, smoothly, so neighbouring pieces stay joined
            let anchors = stride(from: 0, to: M, by: 3).map { f[$0] }
            func skin(_ p: V3) -> V3 { var sum = V3.zero, w = 0.0; for a in anchors { let q = max(2.25e6, length_squared(p - a.c0)), k = 1/(q*q); sum += (a.move(p) - p)*k; w += k }; return p + sum/w }
            b.objects = parallel(o.objects) { x in x.moved(origin: skin(d3(x.origin)), verts: (0..<x.nverts).map { skin(x.world($0)) }) }.compactMap { $0 }; b.dropped = o.objects.count - b.objects.count
        }
        return b
    }
    static func parallel<T, R>(_ a: [T], _ f: (T) -> R) -> [R] {
        var out = [R?](repeating: nil, count: a.count); out.withUnsafeMutableBufferPointer { p in let q = UncheckedBox(p); DispatchQueue.concurrentPerform(iterations: a.count) { q.v[$0] = f(a[$0]) } }; return out.map { $0! }
    }
    struct UncheckedBox<T>: @unchecked Sendable { let v: T; init(_ v: T) { self.v = v } }

    static func normal(_ m: TrackMesh, _ f: Face) -> I3? { let a = d3(m.verts[Int(f.v[0])]), b = d3(m.verts[Int(f.v[1])]), c = d3(m.verts[Int(f.v[2])]), n = cross(b-a, c-a), l = length(n); return l < 1 ? nil : i3(n/l*4096) }
    static func setPad(_ f: inout Face, _ k: Pad.Kind, _ side: Int, _ look: Original.Look) {
        f.flags &= ~(FaceFlag.pads | FaceFlag.flip); f.flags |= k == .boost ? FaceFlag.boost : side == 0 ? FaceFlag.weaponLeft : FaceFlag.weaponRight
        if let t = look.pad[k.rawValue + (side == 0 ? "left" : "right")] { f.tile = t.tile; f.flags |= t.flip }
    }
    /// Move the start line: the game has it at a fixed section number, so the numbers move instead.
    static func renumber(_ m: inout TrackMesh, _ main: [Int], _ shift: Int) {
        let M = main.count; var to = Array(0..<m.sections.count); for p in 0..<M { to[main[p]] = main[(p - shift + M) % M] }
        var s = m.sections, v = m.view
        for i in m.sections.indices { var x = m.sections[i]; x.prev = to[x.prev]; x.next = to[x.next]; if x.junction >= 0 { x.junction = to[x.junction] }; x.near = x.near.map { $0 > 0 && $0 < to.count ? to[$0] : $0 }; s[to[i]] = x; v[to[i]] = m.view[i].map { $0.map { to[$0] } } }
        m.sections = s; m.view = v
    }

    // MARK: a new road

    static func generate(_ doc: TrackDoc, _ o: Original) throws -> Built {
        let pts = doc.points, n = pts.count; var keys = [0.0]; for i in 0..<n { keys.append(keys[i] + max(1, distance(pts[i].pos, pts[(i+1) % n].pos).squareRoot())) }
        let loop = Loop(Array(keys[0..<n]), pts.map { pack($0.pos, $0.width, $0.bank * .pi/180) }, period: keys[n])
        // walk the curve in equal steps
        let fine = n*64, samp = (0...fine).map { loop.at(keys[n]*Double($0)/Double(fine)) }; var d = [0.0]; for i in 0..<fine { d.append(d[i] + distance(samp[i].xyz, samp[i+1].xyz)) }
        let len = d[fine], N = min(4000, max(8, Int((len/spacing).rounded()))); var v: [SIMD8<Double>] = [], j = 0
        for i in 0..<N { let x = len*Double(i)/Double(N); while d[j+1] < x { j += 1 }; v.append(mix8(samp[j], samp[j+1], (x - d[j])/max(1e-9, d[j+1]-d[j]))) }
        let row = v.map(\.xyz), tan = Curve.tangents(row); var bank = v.map { $0[4] }
        if doc.autoBank { // lean into curves, as the originals do
            let turn = (0..<N).map { i in let a = tan[i], b = tan[(i+3) % N]; return max(-0.3, min(0.3, 4*(a.z*b.x - a.x*b.z))) }
            for i in 0..<N { bank[i] += (-4...4).map { turn[(i+$0+N) % N] }.reduce(0, +)/9 } }
        let lat = (0..<N).map { right(tan[$0])*cos(bank[$0]) + V3(0, sin(bank[$0]), 0) }, half = o.halfWidth.sorted()[o.main.count/2], hw = v.map { half*min(2.2, max(0.5, $0[3])) }
        let startRow = ((Int((doc.start*Double(N)).rounded()) % N) + N) % N, S = startSection[o.slot] % N

        // looks come from the original: the same around the start line, spread over the rest of the lap
        let look = o.look
        let lap = Dressed.of(o), D = lap.rows.count, keep = 14, rounds = max(1, Int(Double(N - 2*keep)/Double(D - 2*keep) + 0.4))   // long circuits go through the original's lap more than once, all but its start
        func source(_ r: Int) -> Int { var d = (r - startRow + N) % N
            if d <= keep || d >= N - keep { if d > keep { d -= N }; return lap.rows[(d + D) % D] }
            let x = Double(d - keep)/Double(N - 2*keep)*Double(rounds), c = min(rounds-1, Int(x)); return lap.rows[(keep + Int((x - Double(c))*Double(D - 2*keep))) % D] }
        let plain = o.main.map { i -> [Face]? in let s = o.mesh.sections[i]; guard s.count == 4 else { return nil }; let f = Array(o.mesh.faces[s.first..<s.first+4]); return f.map { $0.flags & 1 } == [0, 1, 1, 0] ? f : nil }
        guard var last = plain.first(where: { $0 != nil })! else { throw FormatError("This theme has no plain road.") }
        let src = (0..<N).map(source), looks = src.map { i -> [Face] in if let f = plain[i] { last = f }; return last }

        var m = TrackMesh(), want: [Int: Pad.Kind] = [:]
        for p in doc.pads { let a = Int(p.at*Double(N)); for k in 0..<max(1, p.length) { want[((a+k) % N)*2 + (p.side == .left ? 0 : 1)] = p.kind } }
        for r in 0..<N { let l = lat[r], up = V3(0, -1, 0); for p in [row[r] - l*(hw[r]+wallOut) + up*wallUp, row[r] - l*hw[r], row[r], row[r] + l*hw[r], row[r] + l*(hw[r]+wallOut) + up*wallUp] { m.verts.append(i3(p)) } }
        guard m.verts.count < 32768 else { throw FormatError("The circuit is too long for the game.") }
        m.sections = .init(repeating: TrackSection(raw: .init(repeating: 0, count: TrackSection.size)), count: N); m.view = .init(repeating: [], count: N)
        for i in 0..<N { // section numbers count from behind the start line
            let r = (i - S + startRow + N) % N, a = Int32(5*r), b = Int32(5*((r+1) % N)), first = m.faces.count
            for k in 0..<4 { let L = looks[r][k], q = Int32(k); var f = Face(v: .init(b+q+1, b+q, a+q, a+q+1), n: .zero, tile: L.tile, flags: L.flags & ~FaceFlag.pads, rgb: L.rgb)
                if L.flags & FaceFlag.pads != 0 { f.tile = look.road }
                if k == 1 || k == 2, let p = want[r*2 + k-1] { setPad(&f, p, k-1, look) }
                f.n = normal(m, f) ?? I3(0, -4096, 0); m.faces.append(f) }
            func w(_ k: Int) -> Int { (i + k + 4*N) % N }
            var s = m.sections[i]; s.prev = w(-1); s.next = w(1); s.centre = i3((row[r] + row[(r+1) % N])/2 - V3(0, 122, 0)); s.near = [w(3), w(-3), 0, 0, w(7), w(-7), 0, 0]; s.first = first; s.count = 4
            s.raw.set16(0x18, 8); s.raw.set16(0x92, 32767); s.raw.set16(0x94, 32767); s.flags = i == (S + N*3/4) % N ? SectionFlag.jump : 0   // the game looks for one
            m.sections[i] = s
            func run(_ from: Int, _ n: Int) -> [Int] { (0..<n).map { w(from+$0) } }
            let all = [run(-2, 4), run(-4, 2) + run(2, 2), run(-24, 20) + run(4, 24)]
            for (l, (ahead, behind)) in [(run(0, 4), run(-3, 4)), (run(4, 4), run(-7, 4)), (run(8, 24), run(-24, 17))].enumerated() { m.view[i] += [ahead, behind, all[l], all[l], all[l]] }
        }
        var b = Built(original: o, mesh: m, objects: [], row: row, tangent: tan, lateral: lat, half: hw, gap: .init(repeating: false, count: N)); b.start = startRow
        b.pointShare = (0..<n).map { let x = keys[$0]/keys[n]*Double(fine), i = min(fine-1, Int(x)); return (d[i] + (d[i+1]-d[i])*(x - Double(i)))/len }
        if doc.scenery { // each object goes to the same part of the new lap; whatever would stand on the road is left out
            /// Where a dressed row of the original lap comes to lie in the new one
            func place(_ rel: Double, _ round: Int) -> Double { let k = Double(keep), m = Double(D)
                if round == 0, rel <= k { return Double(startRow) + rel }; if round == rounds-1, rel >= m - k { return Double(startRow + N) + rel - m }
                return Double(startRow) + k + (Double(round) + (rel - k)/(m - 2*k))/Double(rounds)*Double(N - 2*keep) }
            func spot(_ s: Double) -> (V3, V3) { let x = (s.truncatingRemainder(dividingBy: Double(N)) + Double(N)).truncatingRemainder(dividingBy: Double(N)), i = min(Int(x), N-1), j = (i+1) % N, f = x - Double(i); return (mix(row[i], row[j], t: f), normalize(mix(tan[i], tan[j], t: f))) }
            let near = RoadIndex(row, tan, hw), oldNear = RoadIndex(o.row, o.tangent, o.halfWidth)
            let placed = parallel(Array(zip(o.objects, lap.home))) { x, rel -> [SceneObject?] in guard rel >= 0 else { return [] }
                let c = d3(x.origin), vs = (0..<x.nverts).map { x.world($0) }, away = min(rel, D - rel), here = rel <= D/2 ? 0 : rounds-1
                return (0..<rounds).map { round -> SceneObject? in if away <= keep, round != here { return nil }   // one start line
                // carried by the road around it, each point mostly by the nearest part, so that neighbouring pieces stay joined
                let bones = stride(from: -24, through: 24, by: 2).map { k -> (V3, V3, V3, V3) in let a = lap.rows[(rel + k + D) % D], b = spot(place(Double(rel + k), round)); return (o.row[a], o.tangent[a], b.0, b.1) }
                func mv(_ p: V3) -> V3 { var sum = V3.zero, w = 0.0; for b in bones { let q = p - b.0, e = 1/pow(max(1e6, length_squared(q)), 2); sum += (b.2 + b.3*dot(q, b.1) + right(b.3)*dot(q, right(b.1)) + V3(0, q.y, 0))*e; w += e }; return sum/w }
                let new = vs.map(mv); func mids(_ v: [V3]) -> [V3] { v + stride(from: 0, to: x.tris.count, by: 3).map { (v[x.tris[$0].index] + v[x.tris[$0+1].index] + v[x.tris[$0+2].index])/3 } }
                if mids(new).contains(where: near.blocks) && !mids(vs).contains(where: oldNear.blocks) { return nil }
                return x.moved(origin: mv(c), verts: new) }
            }; b.objects = (0..<rounds).flatMap { c in placed.compactMap { c < $0.count ? $0[c] : nil } }; b.dropped = placed.filter { !$0.contains { $0 != nil } }.count
        }
        return b
    }
    /// The original lap from its start line, without the stretches that have nothing beside the road (bridges, big drops); a new road would look unfinished there.
    struct Dressed { var rows: [Int] = [], home: [Int] = []    // rows in lap order; for each object its place in `rows`, or -1
        private static var made: [Int: Dressed] = [:]; private static let lock = NSLock()
        static func of(_ o: Original) -> Dressed {
            lock.lock(); defer { lock.unlock() }; if let d = made[o.slot] { return d }
            let M = o.main.count, s0 = o.lapPos[startSection[o.slot]] ?? 0, idx = RoadIndex(o.row, o.tangent, o.halfWidth); var seen = [Bool](repeating: false, count: M)
            let spots = [(0.33,0.33), (0.6,0.2), (0.2,0.6), (0.2,0.2), (0.5,0.5), (0.5,0), (0,0.5)]
            let hit = parallel(o.objects) { x -> (Int, [Int]) in let vs = (0..<x.nverts).map { x.world($0) }, home = idx.nearest(vs.isEmpty ? d3(x.origin) : vs.reduce(.zero, +)/Double(vs.count)); var at: [Int] = []
                for i in stride(from: 0, to: x.tris.count - 2, by: 3) { let a = vs[x.tris[i].index], b = vs[x.tris[i+1].index], c = vs[x.tris[i+2].index]
                    for (u, v) in spots { let p = a*(1-u-v) + b*u + c*v, h = idx.nearest(p), d = p - o.row[h], side = abs(dot(d, right(o.tangent[h]))); if side > 1500, side < 9000, abs(dot(d, o.tangent[h])) < 2500, d.y > -2500, d.y < 4000 { at.append(h) } } }
                return (home, at) }
            for (_, at) in hit { for h in at { for k in -2...2 { seen[(h+k+M) % M] = true } } }
            var d = Dressed(), r = 0, place = [Int](repeating: -1, count: M)
            while r < M { var n = 0; while r+n < M, !seen[(s0+r+n) % M] { n += 1 }
                if n >= 10, r > 20, r+n < M-20 { r += n } else { for k in 0..<max(1, n) { place[(s0+r+k) % M] = d.rows.count; d.rows.append((s0+r+k) % M) }; r += max(1, n) } }
            d.home = hit.map { place[$0.0] }; made[o.slot] = d; return d
        }
    }
    private static func mix8(_ a: SIMD8<Double>, _ b: SIMD8<Double>, _ t: Double) -> SIMD8<Double> { a + (b-a)*t }

    /// Quick "which part of the road is this near"
    struct RoadIndex {
        let row, tan: [V3], half: [Double]; private var grid: [SIMD2<Int32>: [Int]] = [:]; private static let cell = 8000.0
        init(_ r: [V3], _ t: [V3], _ h: [Double]) { row = r; tan = t; half = h; for i in r.indices { let k = Self.key(r[i]); for x in -1...1 { for z in -1...1 { grid[k &+ SIMD2(Int32(x), Int32(z)), default: []].append(i) } } } }
        static func key(_ p: V3) -> SIMD2<Int32> { SIMD2(Int32(max(-1e9, min(1e9, (p.x/cell).rounded(.down)))), Int32(max(-1e9, min(1e9, (p.z/cell).rounded(.down))))) }
        func nearest(_ p: V3) -> Int { row.indices.min { distance_squared(row[$0], p) < distance_squared(row[$1], p) }! }
        func blocks(_ p: V3) -> Bool { for i in grid[Self.key(p)] ?? [] { let d = p - row[i]; if abs(dot(d, tan[i])) < 900, abs(dot(d, right(tan[i]))) < half[i] + 300, d.y < 400, d.y > -1500 { return true } }; return false }
    }

    /// When a new circuit changes shape, its start line and pads stay put relative to the points around them.
    static func keepPlaces(_ new: inout TrackDoc, from old: TrackDoc) {
        guard new.fresh, old.fresh, new.points != old.points, old.points.count > 3, new.points.count > 3 else { return }
        func shares(_ d: TrackDoc) -> [UUID: Double]? { var d = d; d.scenery = false; d.pads = []; guard let b = try? build(d) else { return nil }; return Dictionary(zip(d.points.map(\.id), b.pointShare)) { a, _ in a } }
        guard let a = shares(old), let b = shares(new) else { return }; let ids = old.points.map(\.id).filter { b[$0] != nil }; guard ids.count > 1 else { return }
        func wrap(_ x: Double) -> Double { let v = x - x.rounded(.down); return v < 1 ? v : 0 }
        func move(_ s: Double) -> Double {
            for i in ids.indices { let j = ids[(i+1) % ids.count], a0 = a[ids[i]]!, b0 = b[ids[i]]!, la = wrap(a[j]! - a0), x = wrap(s - a0); if la > 1e-9, x < la { return wrap(b0 + x/la*wrap(b[j]! - b0)) } }; return s
        }
        if new.start == old.start { new.start = move(old.start) }
        let was = Dictionary(old.pads.map { ($0.id, $0.at) }) { a, _ in a }; for i in new.pads.indices where was[new.pads[i].id] == new.pads[i].at { new.pads[i].at = min(0.999999, move(new.pads[i].at)) }
    }

    // MARK: checks

    static func check(_ b: inout Built, _ doc: TrackDoc) {
        let N = b.row.count, o = b.original, r = b.row; var steep = (0.0, 0), tight = (Double.infinity, 0), stretch = (0.0, 0), issues: [Issue] = []
        for i in 0..<N { let j = (i+1) % N, d = r[j] - r[i], l = length(d); b.length += l; if b.gap[i] { continue }
            let h = (d.x*d.x + d.z*d.z).squareRoot(), s = abs(d.y)/max(1, h), s0 = doc.fresh ? 0 : { let e = o.row[j] - o.row[i]; return abs(e.y)/max(1, (e.x*e.x + e.z*e.z).squareRoot()) }(); if s > steep.0, s > s0 + 0.05 { steep = (s, i) }
            if !doc.fresh { let k = l/max(1, distance(o.row[i], o.row[j])); if k > stretch.0 { stretch = (k, i) } }
            let a = b.tangent[i], c = b.tangent[j], ang = abs(asin(max(-1, min(1, a.z*c.x - a.x*c.z)))), rad = h/max(1e-6, ang)/(b.half[i] + wallOut)
            let rad0 = doc.fresh ? Double.infinity : { let a = o.tangent[i], c = o.tangent[j]; return distance(o.row[i], o.row[j])/max(1e-6, abs(asin(max(-1, min(1, a.z*c.x - a.x*c.z)))))/(o.halfWidth[i] + wallOut) }(); if rad < tight.0, rad < rad0 - 0.05 { tight = (rad, i) } }
        func add(_ block: Bool, _ t: String, _ i: Int) { issues.append(Issue(blocking: block, text: t, row: i)) }
        if N < 80 { add(true, "The circuit is too short: the grid alone needs a long straight. Make it at least \(Int(80*spacing/1000)) units long.", 0) }
        if N > 775 { add(true, "The circuit is too long: \(N) sections, and the game takes 775.", 0) }   // 777 raced, 790 hung while loading
        if tight.0 < 1 { add(true, "A curve is so tight that the road folds over itself.", tight.1) } else if tight.0 < 1.8 { add(false, "A curve is very tight; ships may hit the wall.", tight.1) }
        if steep.0 > 1 { add(true, "A slope is too steep.", steep.1) } else if steep.0 > 0.55 { add(false, "A slope is very steep; ships may lose touch with the road.", steep.1) }
        if stretch.0 > 3 { add(true, "The road is stretched too far. Move the neighbouring points too, or start a new circuit.", stretch.1) } else if stretch.0 > 1.8 { add(false, "The road is stretched; its surface will look coarse.", stretch.1) }
        if r.contains(where: { max(abs($0.x), abs($0.z), abs($0.y)) > 400_000 }) { add(true, "Part of the circuit is too far from the centre of the map.", 0) }
        // two parts of the road in the same place
        func hits(_ r: [V3], _ h: [Double]) -> Set<Int> { var out = Set<Int>(), g: [SIMD2<Int32>: [Int]] = [:]; for i in r.indices { g[SIMD2(Int32((r[i].x/6000).rounded(.down)), Int32((r[i].z/6000).rounded(.down))), default: []].append(i) }
            for (k, a) in g { for x in -1...1 { for z in -1...1 { guard let c = g[k &+ SIMD2(Int32(x), Int32(z))] else { continue }; for i in a { for j in c where j > i { let gap = min(j-i, r.count-j+i); guard gap > 6 else { continue }; let d = r[i]-r[j]; if abs(d.y) < 1300, (d.x*d.x + d.z*d.z).squareRoot() < h[i] + h[j] + wallOut { out.insert(i); out.insert(j) } } } } } }; return out }
        if r.allSatisfy({ max(abs($0.x), abs($0.z)) < 1e8 }) { let old = doc.fresh ? [] : hits(o.row, o.halfWidth); if let i = hits(r, b.half).subtracting(old).min() { add(true, "Two parts of the road run into each other. Move them apart, or raise one to make a bridge.", i) } }
        if doc.fresh { let s = b.start; let t = b.tangent[s]; if (1...14).contains(where: { dot(t, b.tangent[(s - $0 + N) % N]) < 0.94 }) { add(false, "The grid (just before the start line) is on a curve.", s) } }
        b.issues = issues
    }
}
