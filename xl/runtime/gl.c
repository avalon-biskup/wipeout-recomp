/* The picture: triangles with Direct3D's rules, drawn by OpenGL 3.2 at `scale` times the game's resolution. */
#include "runtime.h"
#ifdef __APPLE__
#include <OpenGL/gl3.h>
#else
#include <SDL3/SDL_opengl.h>
#endif
#define FUNCS X(GenTextures,void,(GLsizei,GLuint*)) X(BindTexture,void,(GLenum,GLuint)) X(TexImage2D,void,(GLenum,GLint,GLint,GLsizei,GLsizei,GLint,GLenum,GLenum,const void*)) \
 X(TexParameteri,void,(GLenum,GLenum,GLint)) X(DeleteTextures,void,(GLsizei,const GLuint*)) X(Enable,void,(GLenum)) X(Disable,void,(GLenum)) X(BlendFuncSeparate,void,(GLenum,GLenum,GLenum,GLenum)) \
 X(DepthFunc,void,(GLenum)) X(DepthMask,void,(GLboolean)) X(CullFace,void,(GLenum)) X(ClearColor,void,(GLfloat,GLfloat,GLfloat,GLfloat)) X(ClearDepth,void,(GLdouble)) X(Clear,void,(GLbitfield)) \
 X(Viewport,void,(GLint,GLint,GLsizei,GLsizei)) X(DrawArrays,void,(GLenum,GLint,GLsizei)) X(ReadPixels,void,(GLint,GLint,GLsizei,GLsizei,GLenum,GLenum,void*)) X(PixelStorei,void,(GLenum,GLint)) \
 X(GetError,GLenum,(void)) X(GetIntegerv,void,(GLenum,GLint*)) X(GenVertexArrays,void,(GLsizei,GLuint*)) X(BindVertexArray,void,(GLuint)) X(GenBuffers,void,(GLsizei,GLuint*)) X(BindBuffer,void,(GLenum,GLuint)) \
 X(BufferData,void,(GLenum,GLsizeiptr,const void*,GLenum)) X(EnableVertexAttribArray,void,(GLuint)) X(VertexAttribPointer,void,(GLuint,GLint,GLenum,GLboolean,GLsizei,const void*)) \
 X(CreateShader,GLuint,(GLenum)) X(ShaderSource,void,(GLuint,GLsizei,const char*const*,const GLint*)) X(CompileShader,void,(GLuint)) X(GetShaderiv,void,(GLuint,GLenum,GLint*)) \
 X(GetShaderInfoLog,void,(GLuint,GLsizei,GLsizei*,char*)) X(CreateProgram,GLuint,(void)) X(AttachShader,void,(GLuint,GLuint)) X(BindAttribLocation,void,(GLuint,GLuint,const char*)) \
 X(LinkProgram,void,(GLuint)) X(GetProgramiv,void,(GLuint,GLenum,GLint*)) X(UseProgram,void,(GLuint)) X(GetUniformLocation,GLint,(GLuint,const char*)) X(Uniform1i,void,(GLint,GLint)) \
 X(Uniform1f,void,(GLint,GLfloat)) X(GenFramebuffers,void,(GLsizei,GLuint*)) X(BindFramebuffer,void,(GLenum,GLuint)) \
 X(FramebufferTexture2D,void,(GLenum,GLenum,GLenum,GLuint,GLint)) X(GenRenderbuffers,void,(GLsizei,GLuint*)) X(BindRenderbuffer,void,(GLenum,GLuint)) \
 X(RenderbufferStorageMultisample,void,(GLenum,GLsizei,GLenum,GLsizei,GLsizei)) X(FramebufferRenderbuffer,void,(GLenum,GLenum,GLenum,GLuint)) X(CheckFramebufferStatus,GLenum,(GLenum)) \
 X(BlitFramebuffer,void,(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum))
#ifndef APIENTRY
#define APIENTRY
#endif
#define X(n,r,a) static r (APIENTRY *g##n) a;
FUNCS
#undef X
static GLuint prog, vao, vbo, fbo, cbuf, zbuf, out, outf, tex[4096]; static int W = 640, H = 480, fw = 640, fh = 480, samples;       /* the game's screen, and the picture in real points */ static GLint uMode, uKey, uRef, uTest, uTex;
static struct { u8 linear, wrap; } tstate[4096];
static const char *VS = "#version 150\nin vec4 p; in vec4 c; in vec4 s; in vec2 t; out vec4 col, spec; out vec2 uv; \n"
 "void main(){ gl_Position = p; col = c; spec = s; uv = t; }\n";
/* mode: the texture blend of Direct3D 5 (0: no texture). A texel with alpha 0 is a hole when a colour key is in use. */
static const char *FS = "#version 150\nin vec4 col, spec; in vec2 uv; out vec4 o; uniform sampler2D tex; uniform int mode, key, atest; uniform float aref;\n"
 "void main(){ vec4 c = col; if (mode != 0) { vec4 t = texture(tex, uv); if (key != 0) { if (t.a < 0.5) discard; t = vec4(t.rgb/t.a, 1.0); }\n"
 " if (mode == 1 || mode == 7) c = t; else if (mode == 2) c = vec4(t.rgb*col.rgb, key != 0 ? col.a : t.a*col.a); else if (mode == 3) c = vec4(mix(col.rgb, t.rgb, t.a), col.a);\n"
 " else if (mode == 8) c = vec4(min(t.rgb + col.rgb, 1.0), col.a); else c = t*col; }\n"
 " c.rgb = min(c.rgb + spec.rgb, 1.0);\n"
 " if (atest == 1) discard; if (atest == 2 && !(c.a < aref)) discard; if (atest == 3 && abs(c.a-aref) > 0.002) discard; if (atest == 4 && !(c.a <= aref)) discard;\n"
 " if (atest == 5 && !(c.a > aref)) discard; if (atest == 6 && abs(c.a-aref) <= 0.002) discard; if (atest == 7 && !(c.a >= aref)) discard; o = c; }\n";
int gl_init(void *(*proc)(const char *)) {
#define X(n,r,a) if (!(g##n = (r (APIENTRY *) a)proc("gl" #n))) { fprintf(stderr, "graphics driver lacks gl" #n "\n"); return 0; }
    FUNCS
#undef X
    prog = gCreateProgram(); const char *src[2] = {VS, FS}; GLint ok;
    for (int k = 0; k < 2; k++) { GLuint s = gCreateShader(k ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER); gShaderSource(s, 1, &src[k], 0); gCompileShader(s); gGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char l[2000]; gGetShaderInfoLog(s, sizeof l, 0, l); fprintf(stderr, "shader: %s\n", l); return 0; } gAttachShader(prog, s); }
    gBindAttribLocation(prog, 0, "p"); gBindAttribLocation(prog, 1, "c"); gBindAttribLocation(prog, 2, "s"); gBindAttribLocation(prog, 3, "t"); gLinkProgram(prog); gGetProgramiv(prog, GL_LINK_STATUS, &ok); if (!ok) return 0;
    gUseProgram(prog); uMode = gGetUniformLocation(prog, "mode"); uKey = gGetUniformLocation(prog, "key"); uRef = gGetUniformLocation(prog, "aref"); uTest = gGetUniformLocation(prog, "atest"); uTex = gGetUniformLocation(prog, "tex");
    gUniform1i(uTex, 0); gGenVertexArrays(1, &vao); gGenBuffers(1, &vbo); gBindVertexArray(vao); gBindBuffer(GL_ARRAY_BUFFER, vbo);
    for (GLuint k = 0; k < 4; k++) gEnableVertexAttribArray(k);
    gVertexAttribPointer(0, 4, GL_FLOAT, 0, 32, (void *)0); gVertexAttribPointer(1, GL_BGRA, GL_UNSIGNED_BYTE, 1, 32, (void *)16);
    gVertexAttribPointer(2, GL_BGRA, GL_UNSIGNED_BYTE, 1, 32, (void *)20); gVertexAttribPointer(3, 2, GL_FLOAT, 0, 32, (void *)24);
    gGenFramebuffers(1, &fbo); gGenFramebuffers(1, &outf); gGenTextures(1, &out); gGenRenderbuffers(1, &cbuf); gGenRenderbuffers(1, &zbuf); gGetIntegerv(GL_MAX_SAMPLES, &samples); if (samples > 4) samples = 4; return 1;
}
void gl_dims(float *w, float *h) { *w = (float)W; *h = (float)H; }
vert gl_clip(vert v) { float w = v.w > 0 ? 1/v.w : 1, z = v.z < 0 ? 0 : v.z > 1 ? 1 : v.z; v.x = (v.x/(float)W*2 - 1)*w; v.y = (1 - v.y/(float)H*2)*w; v.z = (z*2 - 1)*w; v.w = w; return v; }
static void target(void) { gBindFramebuffer(GL_FRAMEBUFFER, fbo); gViewport(0, 0, fw, fh); }
void gl_size(int w, int h, int s) {
    GLint most; gGetIntegerv(GL_MAX_TEXTURE_SIZE, &most); while (s > 1 && (h*s*2 > most || h*s*g_wide/1000 > most)) s--;
    W = w; H = h; fh = h*s; fw = fh*g_wide/1000;
    gBindRenderbuffer(GL_RENDERBUFFER, cbuf); gRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, fw, fh);
    gBindRenderbuffer(GL_RENDERBUFFER, zbuf); gRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, fw, fh);
    gBindFramebuffer(GL_FRAMEBUFFER, fbo); gFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, cbuf); gFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, zbuf);
    if (gCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { app_error("The graphics driver cannot draw the game's picture."); quit(1); }
    gBindTexture(GL_TEXTURE_2D, out); gTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, fw, fh, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gBindFramebuffer(GL_FRAMEBUFFER, outf); gFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out, 0);
    gl_clear(1, 0xff000000, 1);
}
void gl_tex(int id, int w, int h, const u32 *argb) {
    if (id <= 0 || id >= 4096) return; if (!tex[id]) { gGenTextures(1, &tex[id]); tstate[id].linear = tstate[id].wrap = 255; }
    gBindTexture(GL_TEXTURE_2D, tex[id]); gPixelStorei(GL_UNPACK_ALIGNMENT, 4); gTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, argb);
    if (tstate[id].linear == 255) { gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); tstate[id].linear = 0; }
}
void gl_tex_free(int id) { if (id > 0 && id < 4096 && tex[id]) { gDeleteTextures(1, &tex[id]); tex[id] = 0; } }
static GLenum factor(int f) { static const GLenum t[] = {GL_ONE, GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA_SATURATE};
    return f > 0 && f < 12 ? t[f] : GL_ONE; }
void gl_tris(const vert *v, int n, const rstate *s) {
    static const GLenum cmp[] = {GL_LEQUAL, GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS}; if (n <= 0) return;
    target(); int t = s->tex > 0 && s->tex < 4096 && tex[s->tex] ? s->tex : 0; gUseProgram(prog);
    if (t) { gBindTexture(GL_TEXTURE_2D, tex[t]);
        if (tstate[t].linear != s->linear) { GLint f = s->linear ? GL_LINEAR : GL_NEAREST; gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f); gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f); tstate[t].linear = (u8)s->linear; }
        if (tstate[t].wrap != s->wrap) { GLint f = s->wrap == 2 ? GL_MIRRORED_REPEAT : s->wrap == 3 ? GL_CLAMP_TO_EDGE : GL_REPEAT; gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, f); gTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, f); tstate[t].wrap = (u8)s->wrap; } }
    gUniform1i(uMode, t ? s->map : 0); gUniform1i(uKey, s->key); gUniform1i(uTest, s->atest && s->afunc < 8 ? s->afunc : 0); gUniform1f(uRef, (float)s->aref/255);
    if (s->blend) { gEnable(GL_BLEND); int a = s->src, b = s->dst; if (a == 12) { a = 5; b = 6; } else if (a == 13) { a = 6; b = 5; } gBlendFuncSeparate(factor(a), factor(b), GL_ONE, GL_ZERO); } else gDisable(GL_BLEND);
    if (s->zon) { gEnable(GL_DEPTH_TEST); gDepthFunc(cmp[s->zfunc > 0 && s->zfunc < 9 ? s->zfunc : 4]); } else gDisable(GL_DEPTH_TEST);
    gDepthMask(s->zwrite != 0);
    if (s->cull == 2 || s->cull == 3) { gEnable(GL_CULL_FACE); gCullFace(s->cull == 2 ? GL_BACK : GL_FRONT); } else gDisable(GL_CULL_FACE);     /* clockwise on screen is the front of OpenGL turned over */
    gBindVertexArray(vao); gBindBuffer(GL_ARRAY_BUFFER, vbo); gBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)n*32, v, GL_STREAM_DRAW); gDrawArrays(GL_TRIANGLES, 0, n);
}
void gl_clear(int color, u32 c, int depth) { target(); gDepthMask(1); gClearColor((float)(c >> 16 & 255)/255, (float)(c >> 8 & 255)/255, (float)(c & 255)/255, 1); gClearDepth(1);
    gClear((color ? GL_COLOR_BUFFER_BIT : 0) | (depth ? GL_DEPTH_BUFFER_BIT : 0)); }
static void quad(vert *q, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, u32 c) {
    static const u8 k[6] = {0,1,2,2,1,3}; for (int i = 0; i < 6; i++) q[i] = gl_clip((vert){k[i] & 1 ? x1 : x0, k[i] & 2 ? y1 : y0, 0, 1, c, 0, k[i] & 1 ? u1 : u0, k[i] & 2 ? v1 : v0}); }
void gl_rect(float x0, float y0, float x1, float y1, u32 argb) { vert q[6]; quad(q, x0, y0, x1, y1, 0, 0, 0, 0, argb | 0xff000000u); rstate s = {0}; gl_tris(q, 6, &s); }
void gl_image(int t, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, int key) {
    vert q[6]; quad(q, x0, y0, x1, y1, u0, v0, u1, v1, 0xffffffffu); rstate s = {.tex = t, .map = 1, .key = key, .linear = opt.filter, .wrap = 3}; gl_tris(q, 6, &s); }
static void resolve(void) { gBindFramebuffer(GL_READ_FRAMEBUFFER, fbo); gBindFramebuffer(GL_DRAW_FRAMEBUFFER, outf); gBlitFramebuffer(0, 0, fw, fh, 0, 0, fw, fh, GL_COLOR_BUFFER_BIT, GL_NEAREST); }
void gl_read(u32 *argb, int w, int h) { resolve(); int bw = fw, bh = fh; u32 *t = malloc((size_t)(bw*bh)*4); gBindFramebuffer(GL_FRAMEBUFFER, outf); gPixelStorei(GL_PACK_ALIGNMENT, 4); gReadPixels(0, 0, bw, bh, GL_BGRA, GL_UNSIGNED_BYTE, t);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) argb[y*w + x] = t[(bh - 1 - (y*2 + 1)*bh/(2*h))*bw + (x*2 + 1)*bw/(2*w)] | 0xff000000u; free(t); }
void gl_present(int ww, int wh, int stretch) {
    resolve(); gBindFramebuffer(GL_READ_FRAMEBUFFER, outf); gBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0); gClearColor(0, 0, 0, 1); gViewport(0, 0, ww, wh); gClear(GL_COLOR_BUFFER_BIT);
    int w = ww, h = wh; long long r = g_wide; if (!stretch) { if ((long long)ww*1000 > wh*r) w = (int)(wh*r/1000); else h = (int)((long long)ww*1000/r); }
    int x = (ww - w)/2, y = (wh - h)/2; gBlitFramebuffer(0, 0, fw, fh, x, y, x + w, y + h, GL_COLOR_BUFFER_BIT, GL_LINEAR);
}
