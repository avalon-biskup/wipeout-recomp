// Draws a built track with the game's textures, from a free camera or from a ship's seat. x right, y down, z ahead, as in the game.
import Foundation
import Metal
import MetalKit
import simd

private struct Vertex { var p: SIMD4<Float>, uv: SIMD4<Float>, c: SIMD4<Float> }   // p.w: 1 textured, 0 plain; uv.zw: sprite corner
private struct Uniforms { var m: simd_float4x4, right: SIMD4<Float>, offset: SIMD4<Float> }

private let shader = """
#include <metal_stdlib>
using namespace metal;
struct V { float4 p, uv, c; }; struct U { float4x4 m; float4 right, offset; }; struct O { float4 pos [[position]]; float2 uv; float3 c; float tex [[flat]]; };
vertex O vs(uint i [[vertex_id]], const device V*v [[buffer(0)]], constant U&u [[buffer(1)]]) {
  V a=v[i]; float3 p=a.p.xyz+u.right.xyz*a.uv.z+float3(0,a.uv.w,0)+u.offset.xyz; return { u.m*float4(p,1), a.uv.xy, a.c.rgb, a.p.w }; }
fragment float4 fs(O i [[stage_in]], texture2d<float> t [[texture(0)]]) {
  constexpr sampler s(mag_filter::nearest,min_filter::linear,mip_filter::linear,lod_clamp(0,3),max_anisotropy(4));
  if(i.tex<0.5) return float4(i.c,1); float4 k=t.sample(s,i.uv); if(k.a<0.5) discard_fragment(); return float4(saturate(k.rgb/k.a*i.c),1); }
"""

struct Camera {
    var pos = V3(0, -20000, 0), yaw = 0.0, pitch = -0.4, roll = 0.0    // yaw 0 looks along +z, positive turns right; pitch positive looks up
    var forward: V3 { V3(sin(yaw)*cos(pitch), -sin(pitch), cos(yaw)*cos(pitch)) }
    var flatRight: V3 { V3(cos(yaw), 0, -sin(yaw)) }
    mutating func look(_ d: V3) { yaw = atan2(d.x, d.z); pitch = atan2(-d.y, (d.x*d.x + d.z*d.z).squareRoot()) }
    /// Screen axes: right, up, forward
    var axes: (V3, V3, V3) { let f = forward, r = flatRight, u = cross(f, r); let up = u.y > 0 ? -u : u, c = cos(roll), s = sin(roll); return (r*c + up*s, up*c - r*s, f) }
}

final class Renderer: NSObject {
    static let device = MTLCreateSystemDefaultDevice(), queue = device?.makeCommandQueue()
    private let pipe: MTLRenderPipelineState, depthOn: MTLDepthStencilState, depthOff: MTLDepthStencilState
    private var world: MTLBuffer?, worldN = 0, sky: MTLBuffer?, skyN = 0, marks: MTLBuffer?, marksN = 0, atlas: MTLTexture?, atlasSlot = 0, rects: [[SIMD4<Float>]] = []
    private static var atlases: [Int: (MTLTexture, [[SIMD4<Float>]])] = [:]
    private var skyDrop = 0.0
    private(set) var ground = V3(0.05, 0.06, 0.09)      // below the sky's edge: the sky's lowest colours, darker
    static let samples = 4, fov = 62.0 * .pi/180
    private static let skyHeight = [0, -820, -2520, -1930, -5000, -5000, 0, -2260, -40, -2700, 0, -240, -2120, -2700]
    var camera = Camera()

    override init() {
        guard let dev = Renderer.device else { fatalError("This Mac has no Metal graphics.") }
        do {
            let lib = try dev.makeLibrary(source: shader, options: nil), d = MTLRenderPipelineDescriptor(); d.vertexFunction = lib.makeFunction(name: "vs"); d.fragmentFunction = lib.makeFunction(name: "fs")
            d.colorAttachments[0].pixelFormat = .bgra8Unorm; d.depthAttachmentPixelFormat = .depth32Float; d.rasterSampleCount = Renderer.samples; pipe = try dev.makeRenderPipelineState(descriptor: d)
        } catch { fatalError("\(error)") }
        func z(_ f: MTLCompareFunction, _ w: Bool) -> MTLDepthStencilState { let d = MTLDepthStencilDescriptor(); d.depthCompareFunction = f; d.isDepthWriteEnabled = w; return dev.makeDepthStencilState(descriptor: d)! }
        depthOn = z(.greaterEqual, true); depthOff = z(.always, false)
    }

    // MARK: content

    private static func atlas(_ o: Original) -> (MTLTexture, [[SIMD4<Float>]]) {
        if let a = atlases[o.slot] { return a }
        let W = 2048, pad = 8; var px = [UInt32](repeating: 0, count: W*W), x = 0, y = 0, rowH = 0, rects: [[SIMD4<Float>]] = []
        for set in [o.tiles, o.sceneTex, o.skyTex] { rects.append(set.map { p in
            let w = (p.w + 2*pad + 7) & ~7, h = (p.h + 2*pad + 7) & ~7; if x + w > W { x = 0; y += rowH; rowH = 0 }; precondition(y + h <= W); rowH = max(rowH, h)
            for j in 0..<h { let sy = min(p.h-1, max(0, j-pad)); for i in 0..<w { px[(y+j)*W + x+i] = p.px[sy*p.w + min(p.w-1, max(0, i-pad))] } }
            defer { x += w }; return SIMD4(Float(x+pad), Float(y+pad), Float(p.w), Float(p.h)) }) }
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: W, height: W, mipmapped: true); d.usage = [.shaderRead]
        let t = device!.makeTexture(descriptor: d)!; t.replace(region: MTLRegionMake2D(0, 0, W, W), mipmapLevel: 0, withBytes: px, bytesPerRow: W*4)
        let c = queue!.makeCommandBuffer()!, b = c.makeBlitCommandEncoder()!; b.generateMipmaps(for: t); b.endEncoding(); c.commit(); atlases[o.slot] = (t, rects); return (t, rects)
    }
    private func uv(_ set: Int, _ tex: Int, _ u: Float, _ v: Float) -> SIMD4<Float>? { guard tex >= 0, tex < rects[set].count else { return nil }; let r = rects[set][tex]; return SIMD4((r.x + min(u, r.z))/2048, (r.y + min(v, r.w))/2048, 0, 0) }
    private func buffer(_ v: [Vertex]) -> MTLBuffer? { v.isEmpty ? nil : Renderer.device!.makeBuffer(bytes: v, length: v.count*MemoryLayout<Vertex>.stride) }
    private func f4(_ p: V3, _ w: Float) -> SIMD4<Float> { SIMD4(Float(p.x), Float(p.y), Float(p.z), w) }

    private func append(_ objects: [SceneObject], _ set: Int, local: Bool, to v: inout [Vertex]) {
        for o in objects {
            let ps = (0..<o.nverts).map { i -> V3 in local ? { let q = o.vertex(i); return V3(Double(q.x), Double(q.y), Double(q.z)) }() : o.world(i) }
            for t in o.triTex.indices { for k in 0..<3 { let c = o.tris[t*3+k], g = SIMD4(Float(c.rgb.x), Float(c.rgb.y), Float(c.rgb.z), 0)
                if let u = uv(set, o.triTex[t], c.uv.x, c.uv.y) { v.append(Vertex(p: f4(ps[c.index], 1), uv: u, c: g/128)) } else { v.append(Vertex(p: f4(ps[c.index], 0), uv: .zero, c: g/255)) } } }
            for s in o.sprites { guard s.tex >= 0, s.tex < rects[set].count else { continue }; let r = rects[set][s.tex], y0: Float = s.top ? 0 : -s.size.y, g = SIMD4(Float(s.rgb.x), Float(s.rgb.y), Float(s.rgb.z), 0)/128
                let q = [(0, 0), (1, 0), (0, 1), (0, 1), (1, 0), (1, 1)] as [(Float, Float)]
                for (a, b) in q { var u = uv(set, s.tex, a*r.z, b*r.w)!; u.z = (a-0.5)*s.size.x; u.w = y0 + b*s.size.y; v.append(Vertex(p: f4(ps[s.index], 1), uv: u, c: g)) } }
        }
    }
    func show(_ b: Built) {
        let o = b.original; (atlas, rects) = Renderer.atlas(o)
        var v: [Vertex] = []; v.reserveCapacity(b.mesh.faces.count*6 + 60000)
        for f in b.mesh.faces { let c = SIMD4(Float(f.rgb.x), Float(f.rgb.y), Float(f.rgb.z), 0)/128, q: [SIMD2<Float>] = f.flags & FaceFlag.flip != 0 ? [[0,0],[128,0],[128,128],[0,128]] : [[128,0],[0,0],[0,128],[128,128]]
            for k in [0, 1, 2, 0, 2, 3] { let p = b.mesh.verts[Int(f.v[k])]; v.append(Vertex(p: SIMD4(Float(p.x), Float(p.y), Float(p.z), 1), uv: uv(0, f.tile, q[k].x, q[k].y) ?? .zero, c: c)) } }
        append(b.objects, 1, local: false, to: &v); world = buffer(v); worldN = v.count
        if atlasSlot != o.slot { atlasSlot = o.slot; var s: [Vertex] = []; append(o.sky, 2, local: true, to: &s); sky = buffer(s); skyN = s.count; skyDrop = Double(Renderer.skyHeight[o.slot-1])
            if let t = o.skyTex.first { var c = V3.zero, n = 0.0; for p in t.px.suffix(t.w*6) { c += V3(Double(p & 255), Double(p >> 8 & 255), Double(p >> 16 & 255)); n += 255 }; ground = c/n*0.45 } }
    }
    struct Mark { var p: V3, size: Double, colour: SIMD3<Float>, pole: Double }   // diamond on a pole down to the road
    func show(marks list: [Mark]) {
        var v: [Vertex] = []
        for m in list { let s = m.size, a = [V3(0,-s,0), V3(s*0.7,0,0), V3(0,0,s*0.7), V3(-s*0.7,0,0), V3(0,0,-s*0.7), V3(0,s,0)]
            for (k, t) in [[0,1,2],[0,2,3],[0,3,4],[0,4,1],[5,2,1],[5,3,2],[5,4,3],[5,1,4]].enumerated() { let c = m.colour*Float(0.62 + 0.38*Double(k % 4)/3 - (k > 3 ? 0.15 : 0)); for i in t { v.append(Vertex(p: f4(m.p + a[i], 0), uv: .zero, c: SIMD4(c, 0))) } }
            if m.pole > s { let w = s*0.07; for d in [V3(w,0,0), V3(0,0,w)] { let t = m.p + V3(0,s,0), e = m.p + V3(0,m.pole,0); for p in [t-d, t+d, e-d, e-d, t+d, e+d] { v.append(Vertex(p: f4(p, 0), uv: .zero, c: SIMD4(m.colour*0.8, 0))) } } } }
        marks = buffer(v); marksN = v.count
    }

    // MARK: drawing

    private func matrix(_ aspect: Double, sky: Bool) -> simd_float4x4 {
        let (r, u, f) = camera.axes, e = sky ? V3.zero : camera.pos, g = 1/tan(Renderer.fov/2), near = 25.0
        func row(_ a: V3, _ s: Double) -> SIMD4<Float> { SIMD4(Float(a.x*s), Float(a.y*s), Float(a.z*s), Float(-dot(a, e)*s)) }
        return simd_float4x4(rows: [row(r, g/aspect), row(u, g), SIMD4(0, 0, 0, Float(near)), row(f, 1)])    // depth 1 near, 0 at infinity
    }
    /// Where a point appears, in a view of this size (y down); nil behind the camera
    func project(_ p: V3, _ size: CGSize) -> CGPoint? {
        let (r, u, f) = camera.axes, d = p - camera.pos, z = dot(d, f); guard z > 25 else { return nil }; let g = 1/tan(Renderer.fov/2)*size.height/2; return CGPoint(x: size.width/2 + dot(d, r)/z*g, y: size.height/2 - dot(d, u)/z*g)
    }
    func ray(_ p: CGPoint, _ size: CGSize) -> V3 { let (r, u, f) = camera.axes, g = 1/tan(Renderer.fov/2)*size.height/2; return normalize(f + r*((p.x - size.width/2)/g) + u*((size.height/2 - p.y)/g)) }

    func draw(_ pass: MTLRenderPassDescriptor, _ cmd: MTLCommandBuffer, _ size: CGSize) {
        guard let e = cmd.makeRenderCommandEncoder(descriptor: pass) else { return }; e.setRenderPipelineState(pipe); let a = Double(size.width/max(1, size.height)), rt = camera.flatRight, r4 = SIMD4(Float(rt.x), Float(rt.y), Float(rt.z), 0)
        func part(_ b: MTLBuffer?, _ n: Int, _ z: MTLDepthStencilState, sky: Bool) { guard let b, n > 0 else { return }; var u = Uniforms(m: matrix(a, sky: sky), right: r4, offset: sky ? SIMD4(0, Float(skyDrop), 0, 0) : .zero)
            e.setDepthStencilState(z); e.setVertexBuffer(b, offset: 0, index: 0); e.setVertexBytes(&u, length: MemoryLayout<Uniforms>.stride, index: 1); e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n) }
        e.setFragmentTexture(atlas, index: 0); if atlas != nil { part(sky, skyN, depthOff, sky: true); part(world, worldN, depthOn, sky: false) }; part(marks, marksN, depthOn, sky: false); e.endEncoding()
    }
    /// A picture of the current view (tests)
    func picture(_ w: Int, _ h: Int) -> CGImage? {
        let dev = Renderer.device!; func tex(_ f: MTLPixelFormat, _ ms: Bool) -> MTLTexture { let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: f, width: w, height: h, mipmapped: false); d.usage = .renderTarget; d.storageMode = ms ? .private : .shared; if ms { d.textureType = .type2DMultisample; d.sampleCount = Renderer.samples }; return dev.makeTexture(descriptor: d)! }
        let out = tex(.bgra8Unorm, false), p = MTLRenderPassDescriptor(); p.colorAttachments[0].texture = tex(.bgra8Unorm, true); p.colorAttachments[0].resolveTexture = out; p.colorAttachments[0].loadAction = .clear; p.colorAttachments[0].clearColor = MTLClearColor(red: ground.x, green: ground.y, blue: ground.z, alpha: 1); p.colorAttachments[0].storeAction = .multisampleResolve
        p.depthAttachment.texture = tex(.depth32Float, true); p.depthAttachment.clearDepth = 0; p.depthAttachment.loadAction = .clear
        let c = Renderer.queue!.makeCommandBuffer()!; draw(p, c, CGSize(width: w, height: h)); c.commit(); c.waitUntilCompleted(); var px = [UInt8](repeating: 0, count: w*h*4); out.getBytes(&px, bytesPerRow: w*4, from: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0)
        return px.withUnsafeMutableBytes { CGContext(data: $0.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w*4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.noneSkipFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)?.makeImage() }
    }
    /// The view from a ship at a fractional row: `side` -1...1 across the road
    static func seat(_ b: Built, _ s: Double, side: Double) -> Camera {
        func p(_ s: Double) -> V3 { let a = b.at(s); let up = V3(0, -1, 0); return a.p + a.r*(side*a.half) + up*420 }
        var c = Camera(); c.pos = p(s); c.look(p(s + 2.5) - c.pos); let l = b.at(s + 0.5).r; c.roll = -asin(max(-1, min(1, l.y)))*0.8; return c
    }
}
