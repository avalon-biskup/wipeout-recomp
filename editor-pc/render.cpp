#include "render.h"
#include <algorithm>
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#define GLS(X) X(GenTextures) X(BindTexture) X(TexImage2D) X(TexParameteri) X(TexParameterf) X(GetIntegerv) X(GetFloatv) X(Enable) X(Disable) X(Viewport) X(ClearColor) X(ClearDepth) X(Clear) X(DepthFunc) X(DrawArrays) X(ReadPixels) X(PixelStorei) X(ReadBuffer)
#define GLX2(X) X(ActiveTexture, ACTIVETEXTURE) X(GenerateMipmap, GENERATEMIPMAP) X(CreateShader, CREATESHADER) X(ShaderSource, SHADERSOURCE) X(CompileShader, COMPILESHADER) X(GetShaderiv, GETSHADERIV) X(GetShaderInfoLog, GETSHADERINFOLOG) X(CreateProgram, CREATEPROGRAM) X(AttachShader, ATTACHSHADER) X(BindAttribLocation, BINDATTRIBLOCATION) \
    X(LinkProgram, LINKPROGRAM) X(GetProgramiv, GETPROGRAMIV) X(UseProgram, USEPROGRAM) X(GetUniformLocation, GETUNIFORMLOCATION) X(UniformMatrix4fv, UNIFORMMATRIX4FV) X(Uniform3f, UNIFORM3F) X(GenVertexArrays, GENVERTEXARRAYS) X(BindVertexArray, BINDVERTEXARRAY) X(GenBuffers, GENBUFFERS) X(BindBuffer, BINDBUFFER) X(BufferData, BUFFERDATA) \
    X(EnableVertexAttribArray, ENABLEVERTEXATTRIBARRAY) X(VertexAttribPointer, VERTEXATTRIBPOINTER) X(GenFramebuffers, GENFRAMEBUFFERS) X(BindFramebuffer, BINDFRAMEBUFFER) X(GenRenderbuffers, GENRENDERBUFFERS) X(BindRenderbuffer, BINDRENDERBUFFER) X(RenderbufferStorageMultisample, RENDERBUFFERSTORAGEMULTISAMPLE) \
    X(FramebufferRenderbuffer, FRAMEBUFFERRENDERBUFFER) X(FramebufferTexture2D, FRAMEBUFFERTEXTURE2D) X(BlitFramebuffer, BLITFRAMEBUFFER) X(CheckFramebufferStatus, CHECKFRAMEBUFFERSTATUS)
namespace gl {
#define X(n) decltype(&::gl##n) n;
GLS(X)
#undef X
#define X(n, N) PFNGL##N##PROC n;
GLX2(X)
#undef X
}
static u32 prog; static int uM, uRight, uOffset, samples; static float aniso;
static const char *vs = R"(#version 150
in vec4 p, uv, c; uniform mat4 m; uniform vec3 right, offset; out vec2 t; out vec3 k; flat out float tex;
void main() { vec4 q = m*vec4(p.xyz + right*uv.z + vec3(0, uv.w, 0) + offset, 1); gl_Position = vec4(q.xy, q.w - 50.0, q.w); t = uv.xy; k = c.rgb; tex = p.w; }
)", *fs = R"(#version 150
in vec2 t; in vec3 k; flat in float tex; uniform sampler2D s; out vec4 o;
void main() { gl_FragDepth = 25.0*gl_FragCoord.w; vec4 a = texture(s, t); if (tex < 0.5) { o = vec4(k, 1); return; } if (a.a < 0.5) discard; o = vec4(clamp(a.rgb/a.a*k, 0.0, 1.0), 1); }
)";     // depth is 1 at the near edge (25 units) and 0 at infinity: fine steps at any distance

void Renderer::setup() {
    auto need = [](const char *n) { auto f = SDL_GL_GetProcAddress(n); if (!f) throw Error(std::string("The graphics driver lacks ") + n + ". The editor needs OpenGL 3.2."); return f; };
#define X(n) gl::n = (decltype(gl::n))need("gl" #n);
    GLS(X)
#undef X
#define X(n, N) gl::n = (decltype(gl::n))need("gl" #n);
    GLX2(X)
#undef X
    prog = gl::CreateProgram();
    for (auto [type, src] : {std::pair{GL_VERTEX_SHADER, vs}, {GL_FRAGMENT_SHADER, fs}}) { u32 s = gl::CreateShader(type); gl::ShaderSource(s, 1, &src, nullptr); gl::CompileShader(s); int ok; gl::GetShaderiv(s, GL_COMPILE_STATUS, &ok); if (!ok) { char log[1000] = ""; gl::GetShaderInfoLog(s, sizeof log, nullptr, log); throw Error(std::string("Graphics driver: ") + log); } gl::AttachShader(prog, s); }
    gl::BindAttribLocation(prog, 0, "p"); gl::BindAttribLocation(prog, 1, "uv"); gl::BindAttribLocation(prog, 2, "c"); gl::LinkProgram(prog); int ok; gl::GetProgramiv(prog, GL_LINK_STATUS, &ok); if (!ok) throw Error("The graphics driver refused the editor's shaders.");
    uM = gl::GetUniformLocation(prog, "m"); uRight = gl::GetUniformLocation(prog, "right"); uOffset = gl::GetUniformLocation(prog, "offset"); gl::GetIntegerv(GL_MAX_SAMPLES, &samples); samples = std::min(samples, 4);
    if (SDL_GL_ExtensionSupported("GL_EXT_texture_filter_anisotropic")) { gl::GetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &aniso); aniso = std::min(aniso, 4.f); }
}

// --- camera

void Camera::axes(V3 &r, V3 &u, V3 &f) const { f = forward(); V3 a = flatRight(), b = cross(f, a); if (b.y > 0) b = -b; double c = std::cos(roll), s = std::sin(roll); r = a*c + b*s; u = b*c - a*s; }
Camera seat(const Built &b, double s, double side) {
    auto p = [&](double s) { auto a = b.at(s); return a.p + a.r*(side*a.half) + V3{0, -420, 0}; };
    Camera c; c.pos = p(s); c.look(p(s + 2.5) - c.pos); c.roll = -std::asin(clamp(b.at(s + 0.5).r.y, -1.0, 1.0))*0.8; return c;
}
bool Renderer::project(V3 p, P2 size, P2 &o) const { V3 r, u, f; camera.axes(r, u, f); V3 d = p - camera.pos; double z = dot(d, f), g = 1/std::tan(fov/2)*size.y/2; if (z <= 25) return false; o = {size.x/2 + dot(d, r)/z*g, size.y/2 - dot(d, u)/z*g}; return true; }
V3 Renderer::ray(P2 p, P2 size) const { V3 r, u, f; camera.axes(r, u, f); double g = 1/std::tan(fov/2)*size.y/2; return normalize(f + r*((p.x - size.x/2)/g) + u*((size.y/2 - p.y)/g)); }

// --- content

const Renderer::Atlas &Renderer::atlasOf(const Original &o) {
    static std::map<int, Atlas> made; if (auto i = made.find(o.slot); i != made.end()) return i->second;
    const int W = 2048, pad = 8; std::vector<u32> px(W*W); int x = 0, y = 0, rowH = 0, n = 0; Atlas a;
    for (auto *set : {&o.tiles, &o.sceneTex, &o.skyTex}) { for (auto &p : *set) {
        int w = (p.w + 2*pad + 7) & ~7, h = (p.h + 2*pad + 7) & ~7; if (x + w > W) { x = 0; y += rowH; rowH = 0; } if (y + h > W || !p.w || !p.h) throw Error("The track has too many textures."); rowH = std::max(rowH, h);
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px[(y+j)*W + x+i] = p.px[clamp(j-pad, 0, p.h-1)*p.w + clamp(i-pad, 0, p.w-1)];
        a.rects[n].push_back({float(x+pad), float(y+pad), float(p.w), float(p.h)}); x += w; } n++; }
    gl::GenTextures(1, &a.tex); gl::BindTexture(GL_TEXTURE_2D, a.tex); gl::PixelStorei(GL_UNPACK_ROW_LENGTH, 0); gl::PixelStorei(GL_UNPACK_ALIGNMENT, 4); gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, W, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); gl::GenerateMipmap(GL_TEXTURE_2D);
    gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); gl::TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_LOD, 3); if (aniso > 1) gl::TexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, aniso);
    return made[o.slot] = a;
}
bool Renderer::uv(int set, int tex, float u, float v, float *o) const { auto &r = atlas->rects[set]; if (tex < 0 || tex >= int(r.size())) return false; o[0] = (r[tex][0] + std::min(u, r[tex][2]))/2048; o[1] = (r[tex][1] + std::min(v, r[tex][3]))/2048; return true; }
void Renderer::upload(Mesh &m, const std::vector<Vertex> &v) {
    if (!m.vao) { gl::GenVertexArrays(1, &m.vao); gl::GenBuffers(1, &m.vbo); gl::BindVertexArray(m.vao); gl::BindBuffer(GL_ARRAY_BUFFER, m.vbo); for (int i = 0; i < 3; i++) { gl::EnableVertexAttribArray(i); gl::VertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)(size_t(i)*16)); } }
    gl::BindBuffer(GL_ARRAY_BUFFER, m.vbo); gl::BufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size()*sizeof(Vertex)), v.data(), GL_DYNAMIC_DRAW); m.n = int(v.size());
}
void Renderer::append(const std::vector<SceneObject> &objects, int set, bool local, std::vector<Vertex> &out) const {
    for (auto &o : objects) {
        std::vector<V3> ps; for (int i = 0; i < o.nverts; i++) ps.push_back(local ? d3(o.vertex(i)) : o.world(i));
        auto at = [&](int i, float w) { V3 p = ps[i]; return Vertex{{float(p.x), float(p.y), float(p.z), w}, {}, {}}; }; auto tint = [](Vertex &x, const std::array<u8, 3> &c, float k) { for (int i = 0; i < 3; i++) x.c[i] = c[i]/k; };
        for (size_t t = 0; t < o.triTex.size(); t++) for (int k = 0; k < 3; k++) { auto &c = o.tris[t*3+k]; auto x = at(c.index, 1); bool tex = uv(set, o.triTex[t], c.u, c.v, x.uv); if (!tex) x.p[3] = 0; tint(x, c.rgb, tex ? 128 : 255); out.push_back(x); }
        for (auto &s : o.sprites) { if (s.tex < 0 || s.tex >= int(atlas->rects[set].size())) continue; auto &r = atlas->rects[set][s.tex]; float y0 = s.top ? 0 : -s.h;
            for (auto [a, b] : {std::pair{0, 0}, {1, 0}, {0, 1}, {0, 1}, {1, 0}, {1, 1}}) { auto x = at(s.index, 1); uv(set, s.tex, a*r[2], b*r[3], x.uv); x.uv[2] = (a-0.5f)*s.w; x.uv[3] = y0 + b*s.h; tint(x, s.rgb, 128); out.push_back(x); } }
    }
}
void Renderer::show(const Built &b) {
    static const int skyHeight[] = {0, -820, -2520, -1930, -5000, -5000, 0, -2260, -40, -2700, 0, -240, -2120, -2700}; auto &o = *b.original; atlas = &atlasOf(o); std::vector<Vertex> v; v.reserve(b.mesh.faces.size()*6 + 60000);
    for (auto &f : b.mesh.faces) { static const float plain[4][2] = {{128,0},{0,0},{0,128},{128,128}}, flip[4][2] = {{0,0},{128,0},{128,128},{0,128}}; auto q = f.flags & F_FLIP ? flip : plain;
        for (int k : {0, 1, 2, 0, 2, 3}) { I3 p = b.mesh.verts[f.v[k]]; Vertex x{{float(p.x), float(p.y), float(p.z), 1}, {}, {f.rgb[0]/128.f, f.rgb[1]/128.f, f.rgb[2]/128.f}}; uv(0, f.tile, q[k][0], q[k][1], x.uv); v.push_back(x); } }
    append(b.objects, 1, false, v); upload(world, v); if (slot == o.slot) return;
    slot = o.slot; v.clear(); append(o.sky, 2, true, v); upload(sky, v); skyDrop = skyHeight[slot-1];
    if (!o.skyTex.empty()) { auto &t = o.skyTex[0]; V3 c; double n = 0; for (size_t i = t.px.size() - std::min(t.px.size(), size_t(t.w)*6); i < t.px.size(); i++) { u32 p = t.px[i]; c = c + V3{double(p & 255), double(p >> 8 & 255), double(p >> 16 & 255)}; n += 255; } if (n) ground = c/n*0.45; }   // the sky's lowest colours, darker
}
void Renderer::marks(const std::vector<Mark> &list) {
    std::vector<Vertex> v; auto put = [&](V3 p, const std::array<float, 3> &c, float k) { v.push_back({{float(p.x), float(p.y), float(p.z), 0}, {}, {c[0]*k, c[1]*k, c[2]*k}}); };
    static const int tri[8][3] = {{0,1,2},{0,2,3},{0,3,4},{0,4,1},{5,2,1},{5,3,2},{5,4,3},{5,1,4}};
    for (auto &m : list) { double s = m.size; V3 a[] = {{0,-s,0}, {s*0.7,0,0}, {0,0,s*0.7}, {-s*0.7,0,0}, {0,0,-s*0.7}, {0,s,0}};
        for (int k = 0; k < 8; k++) for (int i : tri[k]) put(m.p + a[i], m.colour, float(0.62 + 0.38*(k % 4)/3 - (k > 3 ? 0.15 : 0)));
        if (m.pole > s) { double w = s*0.07; for (V3 d : {V3{w,0,0}, V3{0,0,w}}) { V3 t = m.p + V3{0,s,0}, e = m.p + V3{0,m.pole,0}; for (V3 p : {t-d, t+d, e-d, e-d, t+d, e+d}) put(p, m.colour, 0.8f); } } }
    upload(mark, v);
}

// --- drawing

u32 Renderer::draw(int W, int H) {
    W = std::max(W, 1); H = std::max(H, 1);
    if (W != w || H != h) { w = W; h = H; if (!fbo) { gl::GenFramebuffers(1, &fbo); gl::GenFramebuffers(1, &outFbo); gl::GenRenderbuffers(1, &colour); gl::GenRenderbuffers(1, &depth); gl::GenTextures(1, &out); }
        gl::BindRenderbuffer(GL_RENDERBUFFER, colour); gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, w, h); gl::BindRenderbuffer(GL_RENDERBUFFER, depth); gl::RenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT32F, w, h);
        gl::BindFramebuffer(GL_FRAMEBUFFER, fbo); gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour); gl::FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth); if (gl::CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) throw Error("The graphics driver cannot draw the 3D view.");
        gl::BindTexture(GL_TEXTURE_2D, out); gl::TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr); gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gl::TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl::BindFramebuffer(GL_FRAMEBUFFER, outFbo); gl::FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out, 0); }
    gl::BindFramebuffer(GL_FRAMEBUFFER, fbo); gl::Viewport(0, 0, w, h); gl::Disable(GL_SCISSOR_TEST); gl::Disable(GL_BLEND); gl::Disable(GL_CULL_FACE); gl::ClearColor(float(ground.x), float(ground.y), float(ground.z), 1); gl::ClearDepth(0); gl::Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl::UseProgram(prog); gl::ActiveTexture(GL_TEXTURE0); V3 rt = camera.flatRight(), r, u, f; gl::Uniform3f(uRight, float(rt.x), float(rt.y), float(rt.z)); camera.axes(r, u, f);
    auto part = [&](Mesh &m, bool isSky) { if (!m.n) return; V3 e = isSky ? V3{} : camera.pos; double g = 1/std::tan(fov/2); float M[16] = {}; int k = 0; auto row = [&](V3 a, double s) { M[k] = float(a.x*s); M[k+1] = float(a.y*s); M[k+2] = float(a.z*s); M[k+3] = float(-dot(a, e)*s); k += 4; };
        row(r, g*h/w); row(u, g); row({}, 0); row(f, 1); gl::UniformMatrix4fv(uM, 1, GL_TRUE, M); gl::Uniform3f(uOffset, 0, isSky ? float(skyDrop) : 0, 0); gl::BindVertexArray(m.vao); gl::DrawArrays(GL_TRIANGLES, 0, m.n); };
    if (atlas) { gl::BindTexture(GL_TEXTURE_2D, atlas->tex); gl::Disable(GL_DEPTH_TEST); part(sky, true); }
    gl::Enable(GL_DEPTH_TEST); gl::DepthFunc(GL_GEQUAL); if (atlas) part(world, false); part(mark, false); gl::Disable(GL_DEPTH_TEST);
    gl::BindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gl::BindFramebuffer(GL_DRAW_FRAMEBUFFER, outFbo); gl::BlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST); gl::BindFramebuffer(GL_FRAMEBUFFER, 0); gl::BindVertexArray(0); return out;
}
void screenshot(const std::string &file, int w, int h) {
    std::vector<u32> px(size_t(w)*h), up(px.size()); gl::PixelStorei(GL_PACK_ALIGNMENT, 4); gl::ReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); for (int y = 0; y < h; y++) std::copy_n(&px[size_t(h-1-y)*w], w, &up[size_t(y)*w]);
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_XBGR8888, up.data(), w*4); SDL_SaveBMP(s, file.c_str()); SDL_DestroySurface(s);
}
