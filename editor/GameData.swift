// The game's own files: track geometry, scenery objects, texture archives. Everything is big-endian except textures.
import Foundation
import simd
typealias V3 = SIMD3<Double>
typealias I3 = SIMD3<Int32>

struct FormatError: LocalizedError { let text: String; init(_ t: String) { text = t }; var errorDescription: String? { text } }

struct Reader { // bounds-checked
    let d: [UInt8]
    init(_ d: Data) { self.d = [UInt8](d) }
    init(_ d: [UInt8]) { self.d = d }
    func u8(_ o: Int) throws -> Int { guard o >= 0, o < d.count else { throw FormatError("file ends too early") }; return Int(d[o]) }
    func u16(_ o: Int) throws -> Int { guard o >= 0, o + 1 < d.count else { throw FormatError("file ends too early") }; return Int(d[o]) << 8 | Int(d[o+1]) }
    func s16(_ o: Int) throws -> Int { Int(Int16(truncatingIfNeeded: try u16(o))) }
    func s32(_ o: Int) throws -> Int { Int(Int32(truncatingIfNeeded: try u16(o) << 16 | (try u16(o+2)))) }
    func le16(_ o: Int) throws -> Int { guard o >= 0, o + 1 < d.count else { throw FormatError("file ends too early") }; return Int(d[o]) | Int(d[o+1]) << 8 }
    func le32(_ o: Int) throws -> Int { try le16(o) | (try le16(o+2)) << 16 }
}
extension Array where Element == UInt8 {
    mutating func put16(_ v: Int) { append(UInt8(truncatingIfNeeded: v >> 8)); append(UInt8(truncatingIfNeeded: v)) }
    mutating func put32(_ v: Int) { put16(v >> 16); put16(v) }
    mutating func set16(_ o: Int, _ v: Int) { self[o] = UInt8(truncatingIfNeeded: v >> 8); self[o+1] = UInt8(truncatingIfNeeded: v) }
    mutating func set32(_ o: Int, _ v: Int) { set16(o, v >> 16); set16(o+2, v) }
}

// MARK: track

enum FaceFlag { static let road = 1, weaponLeft = 2, flip = 4, weaponRight = 8, boost = 32; static let pads = 2 | 8 | 32 }
enum SectionFlag { static let jump = 1, junctionEnd = 8, junctionStart = 16, junction = 32 }

struct Face { // corners: ahead right, ahead left, behind left, behind right
    var v: SIMD4<Int32>, n: SIMD3<Int32>, tile: Int, flags: Int, rgb: SIMD3<UInt8>, pad: UInt8 = 0
}
struct TrackSection {
    var raw: [UInt8]                // 156 bytes; the fields below replace theirs when written
    var junction = -1, prev = 0, next = 0, centre = I3(0,0,0), counts = [Int](repeating: 0, count: 15), near = [Int](repeating: 0, count: 8), first = 0, count = 0, flags = 0
    static let size = 156
}
struct TrackMesh {
    var verts: [I3] = [], faces: [Face] = [], sections: [TrackSection] = []
    var view: [[[Int]]] = []        // per section: 15 lists (level * 5 + direction, in file order) of visible sections

    static let files = ["TRACK.TRV", "TRACK.TRF", "TRACK.TRS", "TRACK.VEW"]
    init() {}
    init(folder: URL) throws {
        func rd(_ n: String) throws -> Reader { Reader(try Data(contentsOf: folder.appendingPathComponent(n))) }
        let v = try rd("TRACK.TRV"), f = try rd("TRACK.TRF"), s = try rd("TRACK.TRS"), w = try rd("TRACK.VEW")
        for o in stride(from: 0, to: v.d.count - 15, by: 16) { verts.append(I3(Int32(try v.s32(o)), Int32(try v.s32(o+4)), Int32(try v.s32(o+8)))) }
        for o in stride(from: 0, to: f.d.count - 19, by: 20) {
            let q = try (0..<4).map { Int32(try f.s16(o + 2*$0)) }
            guard q.allSatisfy({ $0 >= 0 && Int($0) < verts.count }) else { throw FormatError("a track surface points at a missing corner") }
            faces.append(Face(v: .init(q[0], q[1], q[2], q[3]), n: .init(Int32(try f.s16(o+8)), Int32(try f.s16(o+10)), Int32(try f.s16(o+12))), tile: try f.u8(o+14), flags: try f.u8(o+15),
                              rgb: .init(f.d[o+16], f.d[o+17], f.d[o+18]), pad: f.d[o+19]))
        }
        for o in stride(from: 0, to: s.d.count - 155, by: 156) {
            var x = TrackSection(raw: Array(s.d[o..<o+156])); x.junction = try s.s32(o); x.prev = try s.s32(o+4); x.next = try s.s32(o+8)
            x.centre = I3(Int32(try s.s32(o+12)), Int32(try s.s32(o+16)), Int32(try s.s32(o+20)))
            x.counts = try (0..<15).map { try s.s16(o + 0x60 + 2*$0) }; x.near = try (0..<8).map { try s.s16(o + 0x7e + 2*$0) }
            x.first = try s.s16(o+0x8e); x.count = try s.s16(o+0x90); x.flags = try s.s16(o+0x96); sections.append(x)
        }
        let n = sections.count
        for x in sections { guard x.next >= 0, x.next < n, x.prev >= 0, x.prev < n, x.junction < n, x.first >= 0, x.count >= 0, x.first + x.count <= faces.count else { throw FormatError("a track section points outside the file") } }
        // counts are stored by direction then level; the file lists them by level then direction
        var p = 0
        for x in sections {
            var lists = [[Int]](repeating: [], count: 15)
            for l in 0..<3 { for d in 0..<5 {
                let c = x.counts[d*3 + l]
                for k in stride(from: 0, to: c, by: 2) { var at = try w.s16((p+k)*2); let run = try w.s16((p+k+1)*2); for _ in 0..<run { guard at >= 0, at < n else { throw FormatError("bad visibility list") }; lists[l*5+d].append(at); at = sections[at].next } }
                p += c
            } }
            view.append(lists)
        }
    }
    /// Number the sections, pack the visibility lists and return the four files.
    func encode() -> [String: Data] {
        var tv: [UInt8] = [], tf: [UInt8] = [], ts: [UInt8] = [], vw: [UInt8] = []
        for p in verts { tv.put32(Int(p.x)); tv.put32(Int(p.y)); tv.put32(Int(p.z)); tv.put32(0) }
        for f in faces { for k in 0..<4 { tf.put16(Int(f.v[k])) }; for k in 0..<3 { tf.put16(Int(f.n[k])) }; tf.append(UInt8(f.tile)); tf.append(UInt8(f.flags)); tf += [f.rgb.x, f.rgb.y, f.rgb.z, f.pad] }
        for (i, s) in sections.enumerated() {
            var counts = [Int](repeating: 0, count: 15)
            for l in 0..<3 { for d in 0..<5 {
                let list = view[i][l*5+d]; var k = 0
                while k < list.count { var run = 1; while k + run < list.count && sections[list[k+run-1]].next == list[k+run] { run += 1 }; vw.put16(list[k]); vw.put16(run); counts[d*3+l] += 2; k += run }
            } }
            var r = s.raw; r.set32(0, s.junction); r.set32(4, s.prev); r.set32(8, s.next); for k in 0..<3 { r.set32(12 + 4*k, Int(s.centre[k])) }
            for k in 0..<15 { r.set16(0x60 + 2*k, counts[k]) }; for k in 0..<8 { r.set16(0x7e + 2*k, s.near[k]) }
            r.set16(0x8e, s.first); r.set16(0x90, s.count); r.set16(0x96, s.flags); r.set16(0x98, i); ts += r
        }
        return ["TRACK.TRV": Data(tv), "TRACK.TRF": Data(tf), "TRACK.TRS": Data(ts), "TRACK.VEW": Data(vw)]
    }
}

// MARK: scenery

struct PolyVertex { var index: Int, uv: SIMD2<Float>, rgb: SIMD3<UInt8> }
struct SceneObject {
    var name: String, raw: [UInt8], origin: SIMD3<Int32>, nverts: Int, nnormals: Int
    var tris: [PolyVertex] = [], triTex: [Int] = []                                         // three per triangle, texture per triangle (-1 none)
    var sprites: [(index: Int, size: SIMD2<Float>, top: Bool, tex: Int, rgb: SIMD3<UInt8>)] = []
    func vertex(_ i: Int) -> I3 { let o = 0x90 + 8*i; func s(_ k: Int) -> Int32 { Int32(Int16(bitPattern: UInt16(raw[o+k]) << 8 | UInt16(raw[o+k+1]))) }; return I3(s(0), s(2), s(4)) }
    func world(_ i: Int) -> V3 { let v = vertex(i) &+ origin; return V3(Double(v.x), Double(v.y), Double(v.z)) }
    /// Move the object; nil when it no longer fits the format (corners are 16-bit offsets from the origin).
    func moved(origin o: V3, verts: [V3]) -> SceneObject? {
        var x = self; x.origin = I3(Int32(o.x.rounded()), Int32(o.y.rounded()), Int32(o.z.rounded())); var ext = 0.0; let c = V3(Double(x.origin.x), Double(x.origin.y), Double(x.origin.z))
        for (i, p) in verts.enumerated() { let q = p - c; ext = max(ext, length(q)); for k in 0..<3 { let v = Int(q[k].rounded()); guard abs(v) < 32767 else { return nil }; x.raw.set16(0x90 + 8*i + 2*k, v) } }
        for k in 0..<3 { x.raw.set32(0x54 + 4*k, Int(x.origin[k])) }; x.raw.set32(0x34, max(Int(ext.rounded(.up)), (try? Reader(raw).s32(0x34)) ?? 0)); return x
    }
}
enum Scenery {
    static let size = [0, 16, 28, 16, 32, 24, 36, 28, 44, 0, 16, 16, 16, 28, 20, 32, 28, 40, 36, 52, 56, 16, 22+6, 40]
    static func parse(_ data: Data) throws -> [SceneObject] {
        let r = Reader(data); var p = 0, out: [SceneObject] = []
        while p < r.d.count {
            let nv = try r.s16(p+16), nn = try r.s16(p+24), np = try r.s16(p+32); guard nv >= 0, nn >= 0, np >= 0 else { throw FormatError("bad scenery object") }
            let name = String(decoding: r.d[p..<min(p+16, r.d.count)].prefix { $0 != 0 }, as: UTF8.self)
            var ob = SceneObject(name: name, raw: [], origin: I3(Int32(try r.s32(p+0x54)), Int32(try r.s32(p+0x58)), Int32(try r.s32(p+0x5c))), nverts: nv, nnormals: nn)
            var q = p + 0x90 + 8*(nv+nn)
            for _ in 0..<np {
                let t = try r.s16(q); guard t > 0, t < size.count, size[t] > 0 else { throw FormatError("unknown scenery shape \(t) in \(name)") }
                let b = q + 4
                func rgb(_ o: Int) throws -> SIMD3<UInt8> { _ = try r.u8(o+3); return .init(r.d[o], r.d[o+1], r.d[o+2]) }
                // (corners, corner offset, texture offset or -1, uv offset, colour offset, gouraud)
                let L: (Int, Int, Int, Int, Bool)? = [1: (3,-1,0,8,false), 2: (3,6,12,20,false), 3: (4,-1,0,8,false), 4: (4,8,14,24,false), 5: (3,-1,0,8,true), 6: (3,6,12,20,true), 7: (4,-1,0,8,true), 8: (4,8,14,24,true),
                    12: (3,-1,0,8,false), 13: (3,8,14,20,false), 14: (4,-1,0,12,false), 15: (4,10,16,24,false), 16: (3,-1,0,12,true), 17: (3,12,18,24,true), 18: (4,-1,0,16,true), 19: (4,16,22,32,true)][t]
                if let (n, tex, uv, col, g) = L {
                    var c: [PolyVertex] = []
                    for k in 0..<n { let ix = try r.s16(b+2*k); guard ix >= 0, ix < nv else { throw FormatError("bad corner in \(name)") }
                        c.append(PolyVertex(index: ix, uv: tex < 0 ? .zero : SIMD2(Float(try r.u8(b+uv+2*k)), Float(try r.u8(b+uv+2*k+1))), rgb: try rgb(b + col + (g ? 4*k : 0)))) }
                    let tx = tex < 0 ? -1 : try r.s16(b+tex)
                    ob.tris += [c[0], c[1], c[2]]; ob.triTex.append(tx); if n == 4 { ob.tris += [c[2], c[1], c[3]]; ob.triTex.append(tx) }
                } else if t == 10 || t == 11 {
                    let ix = try r.s16(b); guard ix >= 0, ix < nv else { throw FormatError("bad corner in \(name)") }
                    ob.sprites.append((ix, SIMD2(Float(try r.s16(b+2)), Float(try r.s16(b+4))), t == 10, try r.s16(b+6), try rgb(b+8)))
                }
                q += size[t]
            }
            guard q <= r.d.count else { throw FormatError("scenery file ends too early") }
            ob.raw = Array(r.d[p..<q]); out.append(ob); p = q
        }
        return out
    }
    static func encode(_ o: [SceneObject]) -> Data { var d = Data(); for x in o { d.append(contentsOf: x.raw) }; return d }
}

// MARK: textures

struct Picture { var w: Int, h: Int, px: [UInt32] } // RGBA, 0 = see-through
enum Textures {
    /// .CMP: sizes, then LZSS (8K window)
    static func unpack(_ data: Data) throws -> [Picture] {
        let r = Reader(data), n = try r.le32(0); guard n > 0, n < 4096 else { throw FormatError("bad texture archive") }
        let sizes = try (0..<n).map { try r.le32(4 + 4*$0) }, total = sizes.reduce(0, +), start = 4 + 4*n, d = r.d
        guard sizes.allSatisfy({ $0 >= 0 }), total < 1 << 26 else { throw FormatError("bad texture archive") }
        var out: [UInt8] = []; out.reserveCapacity(total); var win = [UInt8](repeating: 0, count: 8192), w = 1, bit = start * 8; let end = d.count * 8
        func get(_ k: Int) throws -> Int { guard bit + k <= end else { throw FormatError("texture archive ends too early") }; var v = 0; for _ in 0..<k { v = v << 1 | Int(d[bit >> 3] >> (7 - UInt8(bit & 7)) & 1); bit += 1 }; return v }
        while out.count < total {
            if try get(1) == 1 { let c = UInt8(try get(8)); out.append(c); win[w] = c; w = (w+1) & 8191 }
            else { let p = try get(13); if p == 0 { break }; let l = try get(4) + 3; for i in 0..<l { let c = win[(p+i) & 8191]; out.append(c); win[w] = c; w = (w+1) & 8191 } }
        }
        guard out.count >= total else { throw FormatError("texture archive is incomplete") }
        var o = 0; return try sizes.map { s in defer { o += s }; return try tim(Reader(Array(out[o..<o+s]))) }
    }
    static func tim(_ r: Reader) throws -> Picture {
        let type = try r.le32(4), mode = type & 7; var o = 8, pal: [UInt32] = []
        func colour(_ c: Int) -> UInt32 { if c == 0 { return 0 }; func e(_ v: Int) -> UInt32 { UInt32((v & 31) * 255 / 31) }; return e(c) | e(c >> 5) << 8 | e(c >> 10) << 16 | 0xff000000 }
        if type & 8 != 0 { let len = try r.le32(o), n = (try r.le16(o+8)) * (try r.le16(o+10)); pal = try (0..<n).map { colour(try r.le16(o+12+2*$0)) }; o += len }
        let w16 = try r.le16(o+8), h = try r.le16(o+10), w = w16 * (mode == 0 ? 4 : mode == 1 ? 2 : 1), b = o + 12; var px = [UInt32](repeating: 0, count: w*h)
        for y in 0..<h { for x in 0..<w {
            let row = b + y*w16*2
            if mode == 2 { px[y*w+x] = colour(try r.le16(row + 2*x)) } else { let v = mode == 0 ? (try r.u8(row + x/2)) >> (x & 1 == 0 ? 0 : 4) & 15 : try r.u8(row + x); guard v < pal.count else { throw FormatError("bad palette") }; px[y*w+x] = pal[v] }
        } }
        return Picture(w: w, h: h, px: px)
    }
    /// LIBRARY.CMP + .TTF: 128x128 road surfaces, each made of 16 pieces
    static func tiles(_ pieces: [Picture], _ ttf: Data) throws -> [Picture] {
        let r = Reader(ttf)
        return try (0..<r.d.count/42).map { t in
            var p = Picture(w: 128, h: 128, px: .init(repeating: 0, count: 128*128))
            for k in 0..<16 { let i = try r.u16(t*42 + 2*k); guard i < pieces.count, pieces[i].w == 32, pieces[i].h == 32 else { throw FormatError("bad road surface") }
                for y in 0..<32 { for x in 0..<32 { p.px[(k/4*32+y)*128 + k%4*32 + x] = pieces[i].px[y*32+x] } } }
            return p
        }
    }
}

// MARK: an original track

struct Circuit: Identifiable, Hashable { let id: Int, name: String, venom: Int, rapier: Int }
/// The game's seven circuits and the two folders (race classes) of each.
let circuits = [Circuit(id: 1, name: "Altima VII", venom: 2, rapier: 3), Circuit(id: 2, name: "Karbonis V", venom: 4, rapier: 5), Circuit(id: 3, name: "Terramax", venom: 1, rapier: 6), Circuit(id: 4, name: "Korodera", venom: 12, rapier: 7),
                Circuit(id: 5, name: "Arridos IV", venom: 8, rapier: 11), Circuit(id: 6, name: "Silverstream", venom: 9, rapier: 13), Circuit(id: 7, name: "Firestar", venom: 10, rapier: 14)]
/// Where the game expects the start line, by folder (fixed in the program).
let startSection = [0, 27, 27, 27, 16, 16, 27, 16, 16, 16, 27, 16, 16, 16, 27]

final class Original {
    let slot: Int, mesh: TrackMesh, objects: [SceneObject], sky: [SceneObject], tiles: [Picture], sceneTex: [Picture], skyTex: [Picture]
    let main: [Int], row: [V3], tangent: [V3], halfWidth: [Double]        // main lap: sections in order; middle of the road where each begins
    static let root = URL(fileURLWithPath: ProcessInfo.processInfo.environment["WIPEOUT_FILES"] ?? Bundle.main.resourceURL!.appendingPathComponent("extracted").path)
    static func folder(_ slot: Int) -> URL { root.appendingPathComponent(String(format: "WIPEOUT/TRACK%02d", slot)) }
    private static var cache: [Int: Original] = [:]; private static let lock = NSLock()
    static func load(_ slot: Int) throws -> Original { lock.lock(); defer { lock.unlock() }; if let o = cache[slot] { return o }; let o = try Original(slot); cache[slot] = o; return o }
    private init(_ slot: Int) throws {
        self.slot = slot; let f = Original.folder(slot); func rd(_ n: String) throws -> Data { try Data(contentsOf: f.appendingPathComponent(n)) }
        let m = try TrackMesh(folder: f); mesh = m; objects = try Scenery.parse(rd("SCENE.PRM")); sky = try Scenery.parse(rd("SKY.PRM"))
        tiles = try Textures.tiles(Textures.unpack(rd("LIBRARY.CMP")), rd("LIBRARY.TTF")); sceneTex = try Textures.unpack(rd("SCENE.CMP")); skyTex = try Textures.unpack(rd("SKY.CMP"))
        var lap: [Int] = [], at = 0; repeat { lap.append(at); at = m.sections[at].next } while at != 0 && lap.count <= m.sections.count
        guard at == 0 else { throw FormatError("the lap is not closed") }; main = lap
        var r: [V3] = [], hw: [Double] = []
        for i in lap { let s = m.sections[i], road = m.faces[s.first..<s.first+s.count].filter { $0.flags & FaceFlag.road != 0 }
            let p = road.flatMap { f in [2, 3].map { m.verts[Int(f.v[$0])] } }.map { V3(Double($0.x), Double($0.y), Double($0.z)) }
            guard !p.isEmpty else { throw FormatError("section \(i) has no road") }
            // the two road corners furthest apart are the edges
            var a = p[0], b = p[0]; for x in p { for y in p where distance_squared(x, y) > distance_squared(a, b) { a = x; b = y } }; r.append((a+b)/2); hw.append(distance(a, b)/2) }
        row = r; halfWidth = hw; tangent = Curve.tangents(r)
    }
}
enum Curve {
    /// Horizontal direction of a closed line of points.
    static func tangents(_ p: [V3]) -> [V3] { let n = p.count; return (0..<n).map { i in var t = p[(i+2) % n] - p[(i-2+n) % n]; t.y = 0; let l = length(t); return l > 1e-6 ? t/l : V3(0,0,1) } }
}
func right(_ t: V3) -> V3 { V3(t.z, 0, -t.x) }
