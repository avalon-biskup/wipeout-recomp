/* DirectDraw 1/2 and Direct3D 3 (execute buffers).  Surfaces are 16-bit images in guest memory; the screen's two surfaces are drawn by gl.c. */
#include "game.h"
#ifdef GAME_ATI                     /* the screen's 16 bits: this card has five of each colour */
#define RED 0x7c00
#define GREEN 0x3e0
#else
#define RED 0xf800
#define GREEN 0x7e0
#endif
typedef struct { int w, h, bpp, pitch, screen, dirty, used, hasalpha, locked, pal; u32 bits, obj, back, caps, key, mask[4]; } surf;    /* screen: 1 the visible one, 2 the one being drawn, 3 depth */
static surf surfs[2048]; static int nsurf; static int scr_w = 640, scr_h = 480;
static u32 pals[16][256], npal; static u32 g_bg; static int drawn;
extern const api dd_m[], sf_m[], pl_m[], cl_m[], d3_m[], dv_m[], vp_m[], eb_m[], tx_m[], mt_m[], lt_m[];
static surf *S(u32 o) { return &surfs[DATA(o)]; }
#define GUID(p) L32(m, p)
static surf *new_surf(int w, int h, int bpp) {
    int k = 1; while (k < nsurf && surfs[k].used) k++; if (k >= 2048) { app_error("Too many pictures."); quit(1); } if (k >= nsurf) nsurf = k + 1;
    surf *s = &surfs[k]; memset(s, 0, sizeof *s); s->used = 1; s->w = w; s->h = h; s->bpp = bpp; s->pitch = (w*bpp/8 + 7) & ~7; s->bits = heap_alloc((u32)(s->pitch*(h + 1)), 1); s->key = 0xffffffffu; s->dirty = 1; s->pal = -1;
    s->mask[0] = RED; s->mask[1] = GREEN; s->mask[2] = 0x1f; s->obj = com_new("IDirectDrawSurface", sf_m, 39, (u32)k); return s; }
static u32 chan(u32 v, u32 mask) { if (!mask) return 0; int sh = __builtin_ctz(mask); return ((v & mask) >> sh)*255/(mask >> sh); }
static u32 argb(surf *s, u32 v) { if (s->bpp == 8) return pals[s->pal < 0 ? 0 : s->pal][v & 255];
    return (s->mask[3] ? chan(v, s->mask[3]) : 255) << 24 | chan(v, s->mask[0]) << 16 | chan(v, s->mask[1]) << 8 | chan(v, s->mask[2]); }
static u32 px(surf *s, int x, int y) { u32 p = s->bits + (u32)(y*s->pitch); return s->bpp == 8 ? g_mem[p + (u32)x] : s->bpp == 16 ? L16(g_mem, p + 2*(u32)x) : L32(g_mem, p + 4*(u32)x); }
/* Texels of the key colour are holes; they take a neighbour's colour so that smoothing leaves no dark edge. */
static int upload(surf *s) {
    int id = (int)(s - surfs); if (!s->dirty) return id; s->dirty = 0; static u32 *t; static int cap; int n = s->w*s->h; if (n > cap) { t = realloc(t, (size_t)n*4); cap = n; }
    for (int y = 0; y < s->h; y++) for (int x = 0; x < s->w; x++) { u32 v = px(s, x, y); t[y*s->w + x] = v == s->key ? 0 : s->key != 0xffffffffu ? argb(s, v) | 0xff000000u : argb(s, v); }
    if (s->key != 0xffffffffu) for (int y = 0; y < s->h; y++) for (int x = 0; x < s->w; x++) { u32 *p = &t[y*s->w + x]; if (*p >> 24) continue; static const s8 d[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1}};
        for (int k = 0; k < 8; k++) { int X = x + d[k][0], Y = y + d[k][1]; if (X >= 0 && Y >= 0 && X < s->w && Y < s->h && t[Y*s->w + X] >> 24 == 255) { *p = t[Y*s->w + X] & 0xffffff; break; } } }
    gl_tex(id, s->w, s->h, t); return id; }

/* ---- drawing */
static u32 rs[64]; static vert *batch; static int nbatch, cbatch; static rstate bst; int stat_tris, stat_draws;
static void flush(void) { if (nbatch) { if (g_verbose > 2) { const vert *v = batch; fprintf(stderr, "draw %d tri tex %d blend %d(%d,%d) map %d z %d%d f%d cull %d key %d | %.1f %.1f %.4f %.5f %08x %08x %.2f %.2f\n", nbatch/3, bst.tex, bst.blend, bst.src, bst.dst, bst.map, bst.zon, bst.zwrite, bst.zfunc, bst.cull, bst.key, v->x, v->y, v->z, v->w, v->color, v->spec, v->u, v->v); } gl_tris(batch, nbatch, &bst); stat_draws++; stat_tris += nbatch/3; nbatch = 0; drawn = 1; } }
static rstate state(void) { rstate s = {.blend = rs[27] != 0, .src = (int)rs[19], .dst = (int)rs[20], .map = (int)rs[21], .zon = rs[7] != 0, .zwrite = rs[14] != 0, .zfunc = (int)rs[23], .linear = rs[17] > 1, .wrap = (int)rs[3], .cull = (int)rs[22],
        .atest = rs[15] != 0, .aref = (int)rs[24], .afunc = (int)rs[25], .flat = rs[9] == 1};
    if (rs[1] && rs[1] < (u32)nsurf && surfs[rs[1]].used) { surf *t = &surfs[rs[1]]; s.tex = upload(t); s.key = t->key != 0xffffffffu; if (s.map == 2 && t->mask[3] == 0) s.map = 2; } return s; }
static void tri(const vert *a, const vert *b, const vert *c) {
    if (nbatch + 3 > cbatch) { cbatch = cbatch ? cbatch*2 : 6000; batch = realloc(batch, (size_t)cbatch*sizeof *batch); }
    vert *o = batch + nbatch; o[0] = *a; o[1] = *b; o[2] = *c; if (bst.flat) o[1].color = o[2].color = a->color; if (!rs[29]) o[0].spec = o[1].spec = o[2].spec = 0; nbatch += 3; }
/* Wide pictures: the 3D scene shows more at the sides; flat pictures keep their shape, and those of the race move to the edges. */
static float narrow(void) { return 1333.f/(float)(g_wide > 1333 ? g_wide : 1333); }
typedef struct { float x0, y0, x1, y1; } box;
/* The race's display is drawn at depths up to .3; what lies deeper belongs to the scene although the game places it on the screen itself, like the light of an engine. */
static int inscene(const vert *v) { return v->z > .305f; }
static box around(const vert *t) { box b = {fminf(fminf(t[0].x, t[1].x), t[2].x), fminf(fminf(t[0].y, t[1].y), t[2].y), fmaxf(fmaxf(t[0].x, t[1].x), t[2].x), fmaxf(fmaxf(t[0].y, t[1].y), t[2].y)}; return b; }
static vert place(vert v, box b, int plain) {                   /* b: the whole word or drawing it belongs to */
    float k = narrow(), w = (float)scr_w, x = v.x; if (k > .999f) return gl_clip(v);
    float mid = (b.x0 + b.x1)/2/w, y = (b.y0 + b.y1)/2/(float)scr_h; int race = game_racing(), free = !race || (plain && b.x0 <= 0 && b.x1 >= w - 1);
    if (free && (x <= 0 || x >= w - 1)) return gl_clip(v);
    v.x = w/2 + (x - w/2)*k; if (race && !inscene(&v) && (y < .33f || y > .62f)) { float d = w/2*(1 - k), m = y > .62f ? .08f : .12f; if (mid < .5f - m) v.x -= d; else if (mid > .5f + m) v.x += d; }
    return gl_clip(v); }
/* Direct3D's own transformation, for the points the game does not project itself */
typedef struct { float m[4][4]; } mat; static mat mats4[16384];    /* the game may make new ones for every object: the oldest are used again */
static u32 nmatrix = 1, cur_mat[4]; static struct { float x, y, w, h, sx, sy; } vp = {0, 0, 640, 480, 320, 240};
static mat mul(const mat *a, const mat *b) { mat r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { float s = 0; for (int k = 0; k < 4; k++) s += a->m[i][k]*b->m[k][j]; r.m[i][j] = s; } return r; }
static const mat *matrix(u32 h) { static const mat one = {{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}}}; return h && h < 16384 ? &mats4[h] : &one; }
static void transform(vert *o, const u8 *in, u32 n) {
    mat t = mul(matrix(cur_mat[1]), matrix(cur_mat[2])); t = mul(&t, matrix(cur_mat[3])); float kx = vp.sx*2/(float)scr_w*narrow(), ky = vp.sy*2/(float)scr_h, cx = (vp.x + vp.w/2)*2/(float)scr_w - 1, cy = 1 - (vp.y + vp.h/2)*2/(float)scr_h;
    for (; n--; o++, in += 32) { vert v; memcpy(&v, in, 32); float p[4]; for (int k = 0; k < 4; k++) p[k] = v.x*t.m[0][k] + v.y*t.m[1][k] + v.z*t.m[2][k] + t.m[3][k];
        *o = v; if (opt.light != 100) { u32 c = 0xff000000u & v.color; for (int k = 0; k < 24; k += 8) { u32 q = (v.color >> k & 255)*(u32)opt.light/100; c |= (q > 255 ? 255 : q) << k; } o->color = c; } o->x = p[0]*kx + cx*p[3]; o->y = p[1]*ky + cy*p[3]; o->z = 2*p[2] - p[3]; o->w = p[3]; } }
static vert moved(vert v, float x, float y) { v.x += x*2/(float)scr_w*v.w; v.y -= y*2/(float)scr_h*v.w; return v; }        /* by pixels */
typedef struct { u32 mem, size, data[12]; } ebuf; static ebuf ebufs[64]; static int nebuf;
static vert *proc; static u8 *kind; static u32 nproc;       /* kind 1: a place on the screen, not yet in clip coordinates */
/* The flat triangles of a race wait here until something else is drawn, to find which of them make up one word. */
typedef struct { vert v[3]; rstate st; } flat_t; static flat_t *fl; static int nfl, cfl;
static void flats(void) {
    if (!nfl) return; flush(); rstate keep = bst; int n = nfl; nfl = 0;
    for (int from = 0, to; from < n; from = to) { box b = around(fl[from].v);
        for (to = from + 1; to < n; to++) { box q = around(fl[to].v); float near_ = (float)scr_w*.045f; if (inscene(fl[to].v) != inscene(fl[from].v) || q.y0 >= b.y1 || q.y1 <= b.y0 || q.x0 > b.x1 + near_ || q.x1 < b.x0 - near_) break; b.x0 = fminf(b.x0, q.x0); b.x1 = fmaxf(b.x1, q.x1); b.y0 = fminf(b.y0, q.y0); b.y1 = fmaxf(b.y1, q.y1); }
        for (int k = from; k < to; k++) { if (memcmp(&bst, &fl[k].st, sizeof bst)) { flush(); bst = fl[k].st; } vert o[3]; for (int j = 0; j < 3; j++) o[j] = place(fl[k].v[j], b, !bst.tex); tri(&o[0], &o[1], &o[2]); } }
    flush(); bst = keep; }
/* A picture that does not repeat must not take colours from its opposite edge. */
static void edges(const vert *t) {
    if (!bst.tex) return; int once = 1; for (int k = 0; k < 3; k++) if (t[k].u < -.001f || t[k].u > 1.001f || t[k].v < -.001f || t[k].v > 1.001f) once = 0;
    int w = once ? 3 : (int)rs[3]; if (w != bst.wrap) { flush(); bst.wrap = w; } }
static void tri3(u32 a, u32 b, u32 c) { vert t[3] = {proc[a], proc[b], proc[c]}; edges(t);
    if (kind[a] && kind[b] && kind[c]) {
        if (g_wide > 1333 && game_racing()) { if (nfl == cfl) { cfl = cfl ? cfl*2 : 1024; fl = realloc(fl, (size_t)cfl*sizeof *fl); } if (!rs[29]) t[0].spec = t[1].spec = t[2].spec = 0; memcpy(fl[nfl].v, t, sizeof t); fl[nfl++].st = bst; return; }
        box q = around(t); for (int k = 0; k < 3; k++) t[k] = place(t[k], q, !bst.tex); }
    else if (nfl) flats();
    tri(&t[0], &t[1], &t[2]); }
static vert one(u32 a) { vert t[3] = {proc[a], proc[a], proc[a]}; if (nfl) flats(); return kind[a] ? place(t[0], around(t), 0) : t[0]; }
static void execute(u8 *m, ebuf *e) {
    u32 voff = e->data[1], nv = e->data[2], ip = e->mem + e->data[3], end = ip + e->data[4]; (void)voff; if (nv > 65536) nv = 65536; if (nv > nproc) { proc = realloc(proc, nv*sizeof *proc); kind = realloc(kind, nv); nproc = nv; }
    for (u32 k = 0; k < nv; k++) { memcpy(&proc[k], m + e->mem + e->data[1] + 32*k, 32); kind[k] = 1; } rstate now = state(); flush(); bst = now;
    while (ip + 4 <= end) { u8 op = m[ip], sz = m[ip+1]; u32 cnt = L16(m, ip+2), p = ip + 4; ip = p + sz*cnt;
        switch (op) {
        case 8: flush(); for (u32 k = 0; k < cnt; k++, p += sz) { u32 r = L32(m, p), v = L32(m, p+4); if (g_verbose > 2) fprintf(stderr, "rs %u=%x\n", r, v); if (r < 64) rs[r] = v; } bst = state(); break;
        case 3: for (u32 k = 0; k < cnt; k++, p += sz) { u32 a = L16(m, p), b = L16(m, p+2), c = L16(m, p+4); if (a < nv && b < nv && c < nv) tri3(a, b, c); } break;
        case 2: for (u32 k = 0; k < cnt; k++, p += sz) { u32 a = L16(m, p), b = L16(m, p+2); if (a >= nv || b >= nv) continue; vert A = one(a), B = one(b); if (A.w <= 0 || B.w <= 0) continue; float dx = (B.x/B.w - A.x/A.w)*(float)scr_w/2, dy = -(B.y/B.w - A.y/A.w)*(float)scr_h/2, l = sqrtf(dx*dx + dy*dy); if (l < .01f) { l = dx = 1; dy = 0; }
                float nx = -dy/l*.5f, ny = dx/l*.5f; vert q[4] = {moved(A, -nx, -ny), moved(A, nx, ny), moved(B, -nx, -ny), moved(B, nx, ny)}; int cu = bst.cull; if (cu > 1) { flush(); bst.cull = 1; } tri(&q[0], &q[1], &q[2]); tri(&q[2], &q[1], &q[3]); if (cu > 1) { flush(); bst.cull = cu; } } break;
        case 1: for (u32 k = 0; k < cnt; k++, p += sz) { u32 n = L16(m, p), f = L16(m, p+2); for (u32 j = f; j < f + n && j < nv; j++) { vert p1 = one(j), q[4] = {p1, moved(p1, 1, 0), moved(p1, 0, 1), moved(p1, 1, 1)}; tri(&q[0], &q[1], &q[2]); tri(&q[2], &q[1], &q[3]); } } break;
        case 9: for (u32 k = 0; k < cnt; k++, p += sz) { u32 f = L32(m, p), from = L16(m, p+4), to = L16(m, p+6), n = L32(m, p+8); const u8 *in = m + e->mem + e->data[1] + from*32;
                if (from + n > nv || to + n > nv) continue; if ((f & 7) == 2) for (u32 j = 0; j < n; j++) { memcpy(&proc[to + j], in + 32*j, 32); kind[to + j] = 1; } else { transform(proc + to, in, n); memset(kind + to, 0, n); } } break;
        case 6: for (u32 k = 0; k < cnt; k++, p += sz) { u32 t = L32(m, p); if (t < 4) cur_mat[t] = L32(m, p+4); if (g_verbose > 2) fprintf(stderr, "use matrix %u as %u\n", L32(m, p+4), t); } break;
        case 5: for (u32 k = 0; k < cnt; k++, p += sz) { u32 d = L32(m, p); mat r = mul(matrix(L32(m, p+4)), matrix(L32(m, p+8))); if (d && d < 16384) mats4[d] = r; } break;
        case 4: for (u32 k = 0; k < cnt; k++, p += sz) { u32 d = L32(m, p); mat r = *matrix(L32(m, p+4)); if (d && d < 16384) mats4[d] = r; } break;
        case 11: flush(); return;
        case 14: case 7: case 12: case 0: if (op == 0) { flush(); return; } break;
        default: { static u32 said; if (!(said >> (op & 31) & 1)) { said |= 1u << (op & 31); fprintf(stderr, "execute buffer: operation %u ignored\n", op); } } } }
    flush(); }

/* ---- IDirectDraw */
static void put_desc(u8 *m, u32 d, const surf *s, u32 bits) {
    memset(m + d, 0, 108); W32(m, d, 108); W32(m, d+4, 0x100f); W32(m, d+8, (u32)s->h); W32(m, d+12, (u32)s->w); W32(m, d+16, (u32)s->pitch); W32(m, d+36, bits);
    W32(m, d+72, 32); W32(m, d+76, s->bpp == 8 ? 0x60 : s->mask[3] ? 0x41 : 0x40); W32(m, d+84, (u32)s->bpp); if (s->bpp > 8) for (u32 k = 0; k < 4; k++) W32(m, d+88+4*k, s->mask[k]); W32(m, d+104, s->caps); }
static u32 give(u8 *m, u32 out, u32 o) { W32(m, out, o); return 0; }
API(DirectDrawCreate) { U return give(m, a[1], com_new("IDirectDraw2", dd_m, 24, 0)); }
API(DirectDrawEnumerateA) { U u32 s = heap_alloc(64, 1); strcpy(STR(s), "Primary Display Driver"); strcpy(STR(s + 40), "display"); u32 g[4] = {0, s, s + 40, a[1]}; guest_call(a[0], 4, g); return 0; }
API(dd_QI) { U u32 g = GUID(a[1]); if (g == 0x3bba0080) return give(m, a[2], com_new("IDirect3D", d3_m, 9, 0)); if (g == 0x6c14db80 || g == 0xb3a6f3e0) { com_ref(c, m, a); return give(m, a[2], a[0]); }
    fprintf(stderr, "DirectDraw: interface %08x\n", g); W32(m, a[2], 0); return 0x80004002u; }
API(release) { U u32 r = L32(m, a[0] + 8) - 1; W32(m, a[0] + 8, r); return r; }
API(dd_CreatePalette) { U u32 k = npal < 15 ? npal++ : 15; if (a[2]) for (u32 j = 0; j < 256; j++) { u32 e = L32(m, a[2] + 4*j); pals[k][j] = 0xff000000u | (e & 255) << 16 | (e & 0xff00) | (e >> 16 & 255); } return give(m, a[3], com_new("IDirectDrawPalette", pl_m, 7, k)); }
API(dd_CreateClipper) { U return give(m, a[2], com_new("IDirectDrawClipper", cl_m, 9, 0)); }
API(dd_CreateSurface) { U u32 d = a[1], fl = L32(m, d+4), caps = fl & 0x21 ? L32(m, d+104) : 0; surf *s; int w = fl & 4 ? (int)L32(m, d+12) : scr_w, h = fl & 2 ? (int)L32(m, d+8) : scr_h, bpp = fl & 0x1000 && L32(m, d+84) ? (int)L32(m, d+84) : 16;
    if (caps & 0x20000) bpp = 16;
    s = new_surf(w, h, bpp); if (fl & 0x1000 && bpp > 8 && L32(m, d+88)) for (u32 k = 0; k < 4; k++) s->mask[k] = k < 3 || L32(m, d+76) & 1 ? L32(m, d+88+4*k) : 0;
    s->screen = caps & 0x200 ? 1 : caps & 0x20000 ? 3 : caps & 0x2000 && !(caps & 0x1000) ? 2 : 0; s->caps = caps;
    if (caps & 0x200 && fl & 0x20) { surf *b = new_surf(w, h, bpp); b->screen = 2; b->caps = (caps & ~0x200u) | 4; s->back = b->obj; }
    if (g_verbose) fprintf(stderr, "surface %d: %dx%dx%d caps %x screen %d masks %x %x %x %x\n", (int)DATA(s->obj), w, h, bpp, caps, s->screen, s->mask[0], s->mask[1], s->mask[2], s->mask[3]);
    return give(m, a[2], s->obj); }
static const int modes[][2] = {{320,200},{320,240},{512,384},{640,480},{800,600}};
API(dd_EnumDisplayModes) { U u32 d = heap_alloc(108, 1); for (int k = 0; k < 5; k++) { surf t = {.w = modes[k][0], .h = modes[k][1], .bpp = 16, .pitch = modes[k][0]*2, .mask = {RED, GREEN, 0x1f, 0}}; put_desc(m, d, &t, 0); u32 g[2] = {d, a[3]}; if (!guest_call(a[4], 2, g)) break; } heap_free(d); return 0; }
API(dd_GetDisplayMode) { U surf t = {.w = scr_w, .h = scr_h, .bpp = 16, .pitch = scr_w*2, .mask = {RED, GREEN, 0x1f, 0}}; put_desc(m, a[1], &t, 0); return 0; }
#ifdef GAME_ATI
#define MODE_ARGS 4     /* the first DirectDraw: no refresh rate, no flags */
#else
#define MODE_ARGS 6
#endif
API(dd_SetDisplayMode) { U if (g_verbose) fprintf(stderr, "display mode %ux%ux%u\n", a[1], a[2], a[3]); scr_w = (int)a[1]; scr_h = (int)a[2]; gl_size(scr_w, scr_h, opt.scale*480/scr_h > 1 ? opt.scale*480/scr_h : 1); return 0; }
API(dd_GetCaps) { U for (int k = 1; k < 3; k++) if (a[k]) { u32 n = L32(m, a[k]); if (n < 8 || n > 400) n = 364; memset(m + a[k], 0, n); W32(m, a[k], n); W32(m, a[k]+4, 0x1 | 0x40 | 0x80 | 0x400000 | 0x4000000); W32(m, a[k]+8, 0); W32(m, a[k]+12, 0x200); if (n > 64) { W32(m, a[k]+60, 64<<20); W32(m, a[k]+64, 60<<20); } } return 0; }
API(dd_GetAvailableVidMem) { U if (a[2]) W32(m, a[2], 64u<<20); if (a[3]) W32(m, a[3], 60u<<20); return 0; }
const api dd_m[24] = { {"QueryInterface",3,api_dd_QI},{"AddRef",1,com_ref},{"Release",1,api_release},{"Compact",1,api_ok},{"CreateClipper",4,api_dd_CreateClipper},{"CreatePalette",5,api_dd_CreatePalette},{"CreateSurface",4,api_dd_CreateSurface},
    {"DuplicateSurface"},{"EnumDisplayModes",5,api_dd_EnumDisplayModes},{"EnumSurfaces"},{"FlipToGDISurface",1,api_ok},{"GetCaps",3,api_dd_GetCaps},{"GetDisplayMode",2,api_dd_GetDisplayMode},{"GetFourCCCodes"},{"GetGDISurface"},{"GetMonitorFrequency"},
    {"GetScanLine"},{"GetVerticalBlankStatus"},{"Initialize"},{"RestoreDisplayMode",1,api_ok},{"SetCooperativeLevel",3,api_ok},{"SetDisplayMode",MODE_ARGS,api_dd_SetDisplayMode},{"WaitForVerticalBlank",3,api_ok},{"GetAvailableVidMem",4,api_dd_GetAvailableVidMem} };
/* ---- IDirectDrawSurface */
static void rect(u8 *m, u32 p, surf *s, int *r) { if (p) for (u32 k = 0; k < 4; k++) r[k] = (int)L32(m, p + 4*k); else { r[0] = r[1] = 0; r[2] = s->w; r[3] = s->h; } }
static void blit(u8 *m, surf *d, const int *dr, surf *s, const int *sr, int key) {
    if (d->screen && d->screen < 3) { if (s->screen) return; int id = upload(s); flats(); flush(); float k = narrow(), mx = (float)scr_w/2; gl_image(id, mx + ((float)dr[0] - mx)*k, (float)dr[1], mx + ((float)dr[2] - mx)*k, (float)dr[3], (float)sr[0]/(float)s->w, (float)sr[1]/(float)s->h, (float)sr[2]/(float)s->w, (float)sr[3]/(float)s->h, key && s->key != 0xffffffffu); drawn = 1; return; }
    int dw = dr[2]-dr[0], dh = dr[3]-dr[1], sw = sr[2]-sr[0], sh = sr[3]-sr[1], B = d->bpp/8; if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0 || d->bpp != s->bpp) return; d->dirty = 1;
    for (int y = 0; y < dh; y++) { int dy = dr[1] + y, sy = sr[1] + y*sh/dh; if (dy < 0 || dy >= d->h || sy < 0 || sy >= s->h) continue;
        for (int x = 0; x < dw; x++) { int dx = dr[0] + x, sx = sr[0] + x*sw/dw; if (dx < 0 || dx >= d->w || sx < 0 || sx >= s->w) continue; u32 v = px(s, sx, sy); if (key && v == s->key) continue; memcpy(m + d->bits + (u32)(dy*d->pitch + dx*B), &v, (size_t)B); } } }
API(sf_QI) { U u32 g = GUID(a[1]);
    if (g == 0x6c14db81 || g == 0x57805885) { com_ref(c, m, a); return give(m, a[2], a[0]); }
    if (g == 0x2cdcd9e0) return give(m, a[2], com_new("IDirect3DTexture", tx_m, 9, DATA(a[0])));
    if (g == 0x84e63de0 || g == 0xa4665c60 || g == 0xf2086b20) return give(m, a[2], com_new("IDirect3DDevice", dv_m, 22, 0));
    fprintf(stderr, "surface: interface %08x\n", g); W32(m, a[2], 0); return 0x80004002u; }
API(sf_Blt) { U surf *d = S(a[0]); int dr[4], sr[4]; rect(m, a[1], d, dr);
    if (g_verbose > 2) { surf *s = a[2] ? S(a[2]) : 0; if (s) rect(m, a[3], s, sr); fprintf(stderr, "blt %x: surface %d (%d) %d,%d-%d,%d from %d (%dx%d key %x)", a[4], (int)(d - surfs), d->screen, dr[0], dr[1], dr[2], dr[3], s ? (int)(s - surfs) : 0, s ? s->w : 0, s ? s->h : 0, s ? s->key : 0); if (s) fprintf(stderr, " %d,%d-%d,%d", sr[0], sr[1], sr[2], sr[3]); fprintf(stderr, "\n"); }
    if (a[4] & 0x2000000) { flats(); flush(); gl_clear(0, 0, 1); return 0; }
    if (a[4] & 0x400) { u32 v = L32(m, a[5] + 80); if (d->screen == 3) return 0; if (d->screen) { flats(); flush(); gl_rect((float)dr[0], (float)dr[1], (float)dr[2], (float)dr[3], argb(d, v)); drawn = 1; return 0; }
        d->dirty = 1; for (int y = dr[1] < 0 ? 0 : dr[1]; y < dr[3] && y < d->h; y++) for (int x = dr[0] < 0 ? 0 : dr[0]; x < dr[2] && x < d->w; x++) memcpy(m + d->bits + (u32)(y*d->pitch + x*d->bpp/8), &v, (size_t)d->bpp/8); }
    else if (a[2]) { surf *s = S(a[2]); rect(m, a[3], s, sr); blit(m, d, dr, s, sr, (a[4] & 0x8000) != 0); if (d->screen == 1) { video_swap(); drawn = 0; } }
    return 0; }
API(sf_BltFast) { U surf *d = S(a[0]), *s = S(a[3]); int sr[4]; rect(m, a[4], s, sr); int dr[4] = {(int)a[1], (int)a[2], (int)a[1]+sr[2]-sr[0], (int)a[2]+sr[3]-sr[1]}; blit(m, d, dr, s, sr, a[5] & 1); if (d->screen == 1) video_swap(); return 0; }
API(sf_Flip) { U flats(); flush(); video_swap(); if (g_verbose > 1) fprintf(stderr, "flip: %d triangles in %d draws\n", stat_tris, stat_draws); stat_tris = stat_draws = 0; drawn = 0; return 0; }
API(sf_GetAttachedSurface) { U surf *s = S(a[0]); if (!s->back) return 0x887600ffu; return give(m, a[2], s->back); }
/* The screen is locked to draw into it by hand: the picture is read back, and what the game leaves there replaces it. */
API(sf_Lock) { U surf *s = S(a[0]); int r[4]; rect(m, a[1], s, r); if (r[0] < 0 || r[1] < 0 || r[0] >= s->w || r[1] >= s->h) r[0] = r[1] = 0;
#ifdef GAME_ATI         /* This edition holds the screen while the card draws on it. A value it never writes shows what it draws by hand. */
    if (s->screen == 1 || s->screen == 2) { flats(); flush(); for (u32 k = 0; k < (u32)(s->h*s->pitch); k += 4) W32(m, s->bits + k, 0x80008000u); s->locked = 1; put_desc(m, a[2], s, s->bits + (u32)(r[1]*s->pitch + r[0]*2)); return 0; }
#endif
    if (s->screen == 1 || s->screen == 2) { flats(); flush(); static u32 *t; t = realloc(t, (size_t)(s->w*s->h)*4); gl_read(t, s->w, s->h); static int said; if (!said++ && g_verbose) fprintf(stderr, "the screen was locked\n");
        for (int y = 0; y < s->h; y++) for (int x = 0; x < s->w; x++) { u32 v = t[y*s->w + x]; W16(m, s->bits + (u32)(y*s->pitch + 2*x), (u16)((v >> (RED == 0xf800 ? 8 : 9) & RED) | (v >> (RED == 0xf800 ? 5 : 6) & GREEN) | (v >> 3 & 0x1f))); } s->locked = 1; }
    put_desc(m, a[2], s, s->bits + (u32)(r[1]*s->pitch + r[0]*s->bpp/8)); return 0; }
API(sf_Unlock) { U surf *s = S(a[0]); s->dirty = 1;
#ifdef GAME_ATI
    if (s->locked) { u32 k = 0, n = (u32)(s->h*s->pitch); s->locked = 0; while (k < n && L32(m, s->bits + k) == 0x80008000u) k += 4; if (k == n) return 0;
        s->key = 0x8000; int id = upload(s); s->key = 0xffffffffu; float q = narrow(), w = (float)s->w; gl_image(id, w/2*(1 - q), 0, w/2*(1 + q), (float)s->h, 0, 0, 1, 1, 1); if (s->screen == 1) video_swap(); return 0; }
#endif
    if (s->locked) { s->locked = 0; int id = upload(s); float k = narrow(), w = (float)s->w; gl_image(id, w/2*(1 - k), 0, w/2*(1 + k), (float)s->h, 0, 0, 1, 1, 0); drawn = 1; if (s->screen == 1) video_swap(); } return 0; }
API(sf_GetSurfaceDesc) { U put_desc(m, a[1], S(a[0]), 0); return 0; }
API(sf_GetPixelFormat) { U u32 d = heap_alloc(108, 1); put_desc(m, d, S(a[0]), 0); memcpy(m + a[1], m + d + 72, 32); heap_free(d); return 0; }
API(sf_GetCaps) { U W32(m, a[1], S(a[0])->caps); return 0; }
API(sf_SetColorKey) { U surf *s = S(a[0]); if (a[1] & 8) { s->key = a[2] ? L32(m, a[2]) : 0xffffffffu; s->dirty = 1; } return 0; }
API(sf_SetPalette) { U surf *s = S(a[0]); s->pal = a[1] ? (int)DATA(a[1]) : -1; s->dirty = 1; return 0; }
API(sf_Release) { U u32 r = L32(m, a[0] + 8); if (!r) return 0; W32(m, a[0] + 8, --r); if (r) return r; surf *s = S(a[0]); if (s->used && !s->screen) { gl_tex_free((int)DATA(a[0])); heap_free(s->bits); s->bits = 0; s->used = 0; } return 0; }
API(fail) { U return 0x80004005u; }
const api sf_m[39] = { {"QueryInterface",3,api_sf_QI},{"AddRef",1,com_ref},{"Release",1,api_sf_Release},{"AddAttachedSurface",2,api_ok},{"AddOverlayDirtyRect"},{"Blt",6,api_sf_Blt},{"BltBatch"},{"BltFast",6,api_sf_BltFast},{"DeleteAttachedSurface",3,api_ok},
    {"EnumAttachedSurfaces"},{"EnumOverlayZOrders"},{"Flip",3,api_sf_Flip},{"GetAttachedSurface",3,api_sf_GetAttachedSurface},{"GetBltStatus",2,api_ok},{"GetCaps",2,api_sf_GetCaps},{"GetClipper"},{"GetColorKey"},{"GetDC",2,api_fail},{"GetFlipStatus",2,api_ok},
    {"GetOverlayPosition"},{"GetPalette"},{"GetPixelFormat",2,api_sf_GetPixelFormat},{"GetSurfaceDesc",2,api_sf_GetSurfaceDesc},{"Initialize"},{"IsLost",1,api_ok},{"Lock",5,api_sf_Lock},{"ReleaseDC",2,api_ok},{"Restore",1,api_ok},{"SetClipper",2,api_ok},
    {"SetColorKey",3,api_sf_SetColorKey},{"SetOverlayPosition"},{"SetPalette",2,api_sf_SetPalette},{"Unlock",2,api_sf_Unlock},{"UpdateOverlay"},{"UpdateOverlayDisplay"},{"UpdateOverlayZOrder"},{"GetDDInterface"},{"PageLock",2,api_ok},{"PageUnlock",2,api_ok} };
API(pl_SetEntries) { U u32 *p = pals[DATA(a[0])]; for (u32 k = 0; k < a[3] && a[2] + k < 256; k++) { u32 e = L32(m, a[4] + 4*k); p[a[2] + k] = 0xff000000u | (e & 255) << 16 | (e & 0xff00) | (e >> 16 & 255); } for (int k = 1; k < nsurf; k++) if (surfs[k].bpp == 8) surfs[k].dirty = 1; return 0; }
API(pl_GetEntries) { U u32 *p = pals[DATA(a[0])]; for (u32 k = 0; k < a[3] && a[2] + k < 256; k++) { u32 e = p[a[2] + k]; W32(m, a[4] + 4*k, (e >> 16 & 255) | (e & 0xff00) | (e & 255) << 16); } return 0; }
const api pl_m[7] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"GetCaps"},{"GetEntries",5,api_pl_GetEntries},{"Initialize"},{"SetEntries",5,api_pl_SetEntries} };
const api cl_m[9] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"GetClipList"},{"GetHWnd"},{"Initialize"},{"IsClipListChanged"},{"SetClipList",3,api_ok},{"SetHWnd",3,api_ok} };
/* ---- Direct3D: one hardware device that can do everything the game asks about */
static void caps(u8 *m, u32 d, int hw) {
    memset(m + d, 0, 172); W32(m, d, 172); if (!hw) return; W32(m, d+4, 0x7ff); W32(m, d+8, 2); W32(m, d+12, 0xff0); W32(m, d+16, 8); W32(m, d+20, 1); W32(m, d+24, 1); W32(m, d+28, 16); W32(m, d+32, 7); W32(m, d+36, 1); W32(m, d+40, 8);
    for (u32 p = d + 44; p < d + 156; p += 56) { W32(m, p, 56); W32(m, p+4, 0x72); W32(m, p+8, 0x31); W32(m, p+12, 0xff); W32(m, p+16, 0x1fff); W32(m, p+20, 0x1fff); W32(m, p+24, 0xff); W32(m, p+28, 0xfffff); W32(m, p+32, 0xf); W32(m, p+36, 0x3f); W32(m, p+40, 0xff); W32(m, p+44, 0x1f); }
    W32(m, d+156, 0x400); W32(m, d+160, 0x400); W32(m, d+164, 0); W32(m, d+168, 65535); }
static u32 hal_guid(u8 *m) { static u32 g; if (!g) { g = heap_alloc(16, 0); static const u8 hal[16] = {0xe0,0x3d,0xe6,0x84,0xaa,0x46,0xcf,0x11,0x81,0x6f,0,0,0xc0,0x20,0x15,0x6e}; memcpy(m + g, hal, 16); } return g; }
API(d3_EnumDevices) { U u32 t = heap_alloc(64, 1), h = heap_alloc(172, 0), e = heap_alloc(172, 0); strcpy(STR(t), "Direct3D HAL"); strcpy(STR(t + 32), "HAL"); caps(m, h, 1); caps(m, e, 0); u32 g[6] = {hal_guid(m), t + 32, t, h, e, a[2]}; guest_call(a[1], 6, g); return 0; }
API(d3_CreateLight) { U return give(m, a[1], com_new("IDirect3DLight", lt_m, 6, 0)); }
static u32 mats[64], nmat = 1;
API(d3_CreateMaterial) { U return give(m, a[1], com_new("IDirect3DMaterial", mt_m, 9, nmat < 63 ? nmat++ : 63)); }
API(d3_CreateViewport) { U return give(m, a[1], com_new("IDirect3DViewport", vp_m, 16, 0)); }
API(d3_FindDevice) { U u32 r = a[2]; W32(m, r, 364); memcpy(m + r + 4, m + hal_guid(m), 16); caps(m, r + 20, 1); caps(m, r + 192, 0); return 0; }
const api d3_m[9] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"Initialize",2,api_ok},{"EnumDevices",3,api_d3_EnumDevices},{"CreateLight",3,api_d3_CreateLight},{"CreateMaterial",3,api_d3_CreateMaterial},{"CreateViewport",3,api_d3_CreateViewport},{"FindDevice",3,api_d3_FindDevice} };
API(dv_GetCaps) { U if (a[1]) caps(m, a[1], 1); if (a[2]) caps(m, a[2], 0); return 0; }
API(dv_CreateExecuteBuffer) { U u32 n = L32(m, a[1] + 4) & 1 || L32(m, a[1] + 12) ? L32(m, a[1] + 12) : 65536; if (nebuf == 63) return 0x8007000eu; ebuf *e = &ebufs[nebuf]; e->mem = heap_alloc(n, 1); e->size = n; if (g_verbose) fprintf(stderr, "execute buffer of %u bytes\n", n); return give(m, a[2], com_new("IDirect3DExecuteBuffer", eb_m, 10, (u32)nebuf++)); }
API(dv_Execute) { U execute(m, &ebufs[DATA(a[1])]); return 0; }
API(dv_EnumTextureFormats) { U static const u32 f[][5] = {{0x40,0xf800,0x7e0,0x1f,0},{0x40,0x7c00,0x3e0,0x1f,0},{0x41,0x7c00,0x3e0,0x1f,0x8000},{0x41,0xf00,0xf0,0xf,0xf000}}; u32 d = heap_alloc(108, 1);
    for (int k = 0; k < 4; k++) { memset(m + d, 0, 108); W32(m, d, 108); W32(m, d+4, 0x1001); W32(m, d+72, 32); W32(m, d+76, f[k][0]); W32(m, d+84, 16); for (u32 j = 0; j < 4; j++) W32(m, d+88+4*j, f[k][1+j]); W32(m, d+104, 0x1000); u32 g[2] = {d, a[2]}; if (!guest_call(a[1], 2, g)) break; } heap_free(d); return 0; }
API(dv_CreateMatrix) { U give(m, a[1], nmatrix); if (++nmatrix == 16384) nmatrix = 1; return 0; }
API(dv_SetMatrix) { U if (g_verbose > 2) { fprintf(stderr, "matrix %u:", a[1]); for (u32 k = 0; k < 16; k++) fprintf(stderr, " %g", f32(L32(m, a[2] + 4*k))); fprintf(stderr, "\n"); } if (a[1] && a[1] < 16384) memcpy(&mats4[a[1]], m + a[2], 64); return 0; }
API(dv_GetMatrix) { U memcpy(m + a[2], matrix(a[1]), 64); return 0; }
API(dv_SwapTextureHandles) { U fprintf(stderr, "SwapTextureHandles\n"); return 0; }
API(dv_GetStats) { U memset(m + a[1] + 4, 0, 24); return 0; }
const api dv_m[22] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"Initialize",4,api_ok},{"GetCaps",3,api_dv_GetCaps},{"SwapTextureHandles",3,api_dv_SwapTextureHandles},{"CreateExecuteBuffer",4,api_dv_CreateExecuteBuffer},{"GetStats",2,api_dv_GetStats},
    {"Execute",4,api_dv_Execute},{"AddViewport",2,api_ok},{"DeleteViewport",2,api_ok},{"NextViewport"},{"Pick"},{"GetPickRecords"},{"EnumTextureFormats",3,api_dv_EnumTextureFormats},{"CreateMatrix",2,api_dv_CreateMatrix},{"SetMatrix",3,api_dv_SetMatrix},{"GetMatrix",3,api_dv_GetMatrix},
    {"DeleteMatrix",2,api_ok},{"BeginScene",1,api_ok},{"EndScene",1,api_ok},{"GetDirect3D"} };
API(vp_GetViewport) { U memset(m + a[1] + 4, 0, 40); W32(m, a[1] + 12, (u32)scr_w); W32(m, a[1] + 16, (u32)scr_h); return 0; }
API(vp_SetViewport) { U if (g_verbose) fprintf(stderr, "viewport %d,%d %dx%d\n", (int)L32(m, a[1]+4), (int)L32(m, a[1]+8), (int)L32(m, a[1]+12), (int)L32(m, a[1]+16));
    vp.x = (float)L32(m, a[1]+4); vp.y = (float)L32(m, a[1]+8); vp.w = (float)L32(m, a[1]+12); vp.h = (float)L32(m, a[1]+16); vp.sx = f32(L32(m, a[1]+20)); vp.sy = f32(L32(m, a[1]+24)); if (g_verbose) fprintf(stderr, "  scale %g %g max %g %g z %g %g\n", vp.sx, vp.sy, f32(L32(m, a[1]+28)), f32(L32(m, a[1]+32)), f32(L32(m, a[1]+36)), f32(L32(m, a[1]+40))); return 0; }
API(vp_SetBackground) { U g_bg = mats[a[1] & 63]; return 0; }
API(vp_Clear) { U flats(); flush(); gl_clear(a[3] & 1, g_bg, (a[3] & 2) != 0); return 0; }
const api vp_m[16] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"Initialize",2,api_ok},{"GetViewport",2,api_vp_GetViewport},{"SetViewport",2,api_vp_SetViewport},{"TransformVertices"},{"LightElements"},{"SetBackground",2,api_vp_SetBackground},{"GetBackground"},
    {"SetBackgroundDepth",2,api_ok},{"GetBackgroundDepth"},{"Clear",4,api_vp_Clear},{"AddLight",2,api_ok},{"DeleteLight",2,api_ok},{"NextLight"} };
API(eb_Lock) { U ebuf *e = &ebufs[DATA(a[0])]; W32(m, a[1] + 4, 7); W32(m, a[1] + 8, 2); W32(m, a[1] + 12, e->size); W32(m, a[1] + 16, e->mem); return 0; }
API(eb_SetExecuteData) { U memcpy(ebufs[DATA(a[0])].data, m + a[1], 48); return 0; }
API(eb_GetExecuteData) { U memcpy(m + a[1], ebufs[DATA(a[0])].data, 48); return 0; }
const api eb_m[10] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"Initialize",3,api_ok},{"Lock",2,api_eb_Lock},{"Unlock",1,api_ok},{"SetExecuteData",2,api_eb_SetExecuteData},{"GetExecuteData",2,api_eb_GetExecuteData},{"Validate",5,api_ok},{"Optimize",2,api_ok} };
API(tx_GetHandle) { U W32(m, a[2], DATA(a[0])); return 0; }
API(tx_Load) { U surf *d = &surfs[DATA(a[0])], *s = &surfs[DATA(a[1])]; if (d->w == s->w && d->h == s->h && d->bpp == s->bpp) { memcpy(m + d->bits, m + s->bits, (size_t)(s->pitch*s->h)); memcpy(d->mask, s->mask, sizeof d->mask); if (s->key != 0xffffffffu) d->key = s->key; d->dirty = 1; } else fprintf(stderr, "texture of another size\n"); return 0; }
const api tx_m[9] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"Initialize",3,api_ok},{"GetHandle",3,api_tx_GetHandle},{"PaletteChanged",3,api_ok},{"Load",2,api_tx_Load},{"Unload",1,api_ok} };
API(mt_SetMaterial) { U u32 v = 0; for (u32 k = 0; k < 3; k++) { float f; memcpy(&f, m + a[1] + 4 + 4*k, 4); v = v << 8 | (u32)((f < 0 ? 0 : f > 1 ? 1 : f)*255); } mats[DATA(a[0])] = v; return 0; }
API(mt_GetHandle) { U W32(m, a[2], DATA(a[0])); return 0; }
const api mt_m[9] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"Initialize",2,api_ok},{"SetMaterial",2,api_mt_SetMaterial},{"GetMaterial",2,api_ok},{"GetHandle",3,api_mt_GetHandle},{"Reserve",1,api_ok},{"Unreserve",1,api_ok} };
const api lt_m[6] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"Initialize",2,api_ok},{"SetLight",2,api_ok},{"GetLight",2,api_ok} };
const api ddraw_apis[] = { E(DirectDrawCreate,3) E(DirectDrawEnumerateA,2) {0} };
