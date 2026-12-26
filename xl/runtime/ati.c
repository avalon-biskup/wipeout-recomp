/* The ATI 3D Rage edition of the first Wipeout: ATI's 3D library (3DCIF), the settings it keeps in the registry, WAV files, and a controller that holds its keys. */
#ifdef GAME_ATI
#include "game.h"
#include <SDL3/SDL.h>
int game_racing(void) { return 0; }
void FN_MOVIE(CPU *restrict c, u8 *restrict m) { u32 name = c->eax; (void)POP(); if (opt.intro) movie_play(STR(name)); c->eax = 0; }

/* ---- 3DCIF. States are pointers to values; a primitive list is a list of pointers to vertices of ten floats: x y z s t w r g b a. */
enum { PRIM = 2, SOLID, SHADE, TMAP, TEXTURE, LIGHT, PERSP, FILTER, TEXOP, SRC, DST };
static u32 st[32], solid; static struct { u32 bits, w, h, fmt, key, frame, sum; int used; } tx[600]; static u32 frame_no;
#define TEX0 3000           /* in gl.c's numbering, after those of ddraw.c */
void ati_frame(void) { frame_no++; }
API(Info) { U W32(m, a[0] + 8, 0); W32(m, a[0] + 12, 8u << 20); W32(m, a[0] + 16, 8u << 20); W32(m, a[0] + 20, 0x4754); return 0; }
API(Context) { U return 0x4000; }
API(State) { U if (a[1] < 32) st[a[1]] = L32(m, a[2]); if (a[1] == SOLID) solid = L32(m, a[2]); if (g_verbose > 2) fprintf(stderr, "state %u = %x\n", a[1], L32(m, a[2])); return 0; }
API(TexReg) { U int k = 1; while (k < 599 && tx[k].used) k++; u32 p = a[0]; tx[k].used = 1; tx[k].frame = tx[k].sum = 0; tx[k].bits = L32(m, p + 8); tx[k].w = 1u << (L32(m, p + 0x34) & 15); tx[k].h = 1u << (L32(m, p + 0x38) & 15); tx[k].fmt = L32(m, p + 0x3c); tx[k].key = L32(m, p + 0x40);
    if (g_verbose) fprintf(stderr, "texture %d: %ux%u format %u key %x\n", k, tx[k].w, tx[k].h, tx[k].fmt, tx[k].key); W32(m, a[1], (u32)k); return 0; }
API(TexUnreg) { U if (a[0] < 600) { tx[a[0]].used = 0; gl_tex_free(TEX0 + (int)a[0]); } return 0; }
/* The game may write into a texture at any time: it is looked at again once a picture. Texels of the key colour are holes. */
static int texture(u32 k) {
    if (!k || k >= 600 || !tx[k].used) return 0; if (tx[k].frame == frame_no + 1) return TEX0 + (int)k; tx[k].frame = frame_no + 1; u32 n = tx[k].w*tx[k].h, s = 1;
    for (u32 j = 0; j < n/2; j++) s = (s ^ L32(g_mem, tx[k].bits + 4*j))*0x9e3779b1u + (s >> 15); if (s == tx[k].sum) return TEX0 + (int)k; tx[k].sum = s;
    static u32 t[256*256]; if (n > 65536) return 0; int w = (int)tx[k].w, h = (int)tx[k].h, five = tx[k].fmt == 3;
    for (u32 j = 0; j < n; j++) { u32 v = L16(g_mem, tx[k].bits + 2*j), r = five ? v >> 10 & 31 : v >> 11, g = five ? (v >> 5 & 31) << 1 : v >> 5 & 63, b = v & 31; t[j] = (five ? v & 0x7fff : v) ? 0xff000000u | r*255/31 << 16 | g*255/(five ? 62 : 63) << 8 | b*255/31 : 0; }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { u32 *p = &t[y*w + x]; if (*p >> 24) continue; static const s8 d[8][2] = {{1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1}};
        for (int j = 0; j < 8; j++) { int X = x + d[j][0], Y = y + d[j][1]; if (X >= 0 && Y >= 0 && X < w && Y < h && t[Y*w + X] >> 24 == 255) { *p = t[Y*w + X] & 0xffffff; break; } } }
    gl_tex(TEX0 + (int)k, w, h, t); return TEX0 + (int)k; }
static u32 byte(float f) { f = f*(float)opt.light/100; return f < 0 ? 0 : f > 255 ? 255 : (u32)f; }
static vert point(u8 *m, u32 p, int lit) {
    float f[10]; memcpy(f, m + p, 40); float w = f[5] > 0 ? f[5] : 1; vert v = {f[0], f[1], .5f, w, 0xffffffffu, 0, f[3]/w, f[4]/w};
    if (st[SHADE] == 1) v.color = 0xff000000u | byte((float)(solid & 255)) << 16 | byte((float)(solid >> 8 & 255)) << 8 | byte((float)(solid >> 16 & 255)); else if (lit) v.color = 0xff000000u | byte(f[6]) << 16 | byte(f[7]) << 8 | byte(f[8]); else if (opt.light != 100) { u32 q = byte(255); v.color = 0xff000000u | q << 16 | q << 8 | q; }
    return gl_clip(v); }
API(Prims) { U
    static vert o[6*4096]; u32 n = a[1], prim = st[PRIM], per = prim == 1 ? 3 : prim == 2 ? 4 : prim == 0 ? 2 : 0; int t = st[TMAP] ? texture(st[TEXTURE]) : 0, c0 = 0;
    if (!per) { static int said; if (!said++) fprintf(stderr, "3DCIF: primitive %u ignored\n", prim); return 0; }
    rstate s = {.tex = t, .map = 2, .key = st[TEXOP] == 1, .linear = opt.filter, .wrap = 3, .blend = !(st[SRC] == 1 && st[DST] == 0)};
    static const u8 src[] = {1, 2, 9, 10, 5, 6, 7, 8}, dst[] = {1, 2, 3, 4, 5, 6, 7, 8}; s.src = src[st[SRC] & 7]; s.dst = dst[st[DST] & 7];
    for (u32 k = 0; k + per <= n; k += per) { vert v[4]; for (u32 j = 0; j < per; j++) v[j] = point(m, L32(m, a[0] + 4*(k + j)), !t || st[LIGHT]);
        if (per == 2) { float px = 2/640.f; v[2] = v[1]; v[2].x += px*v[1].w; v[2].y += px*v[1].w; v[3] = v[0]; v[3].x += px*v[0].w; v[3].y += px*v[0].w; }
        o[c0++] = v[0]; o[c0++] = v[1]; o[c0++] = v[2]; if (per != 3) { o[c0++] = v[0]; o[c0++] = v[2]; o[c0++] = v[3]; }
        if (c0 > 6*4095) { gl_tris(o, c0, &s); c0 = 0; } }
    if (g_verbose > 3) for (u32 k = 0; k < n; k++) { float f[10]; memcpy(f, m + L32(m, a[0] + 4*k), 40); fprintf(stderr, "   %u: %.1f %.1f %.3f  s %.3f t %.3f w %.3f  %.0f %.0f %.0f %.0f\n", k, f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8], f[9]); }
    if (g_verbose > 2) { const vert *v = o; fprintf(stderr, "prims %u of %u: tex %d op %u light %u shade %u blend %u %u | %.2f %.2f %.3f %08x %.3f %.3f\n", n, prim, t, st[TEXOP], st[LIGHT], st[SHADE], st[SRC], st[DST], v->x/v->w, v->y/v->w, v->w, v->color, v->u, v->v); }
    gl_tris(o, c0, &s); return 0; }

/* ---- the registry: what the installer wrote, and the player's choices, kept in settings.txt */
static struct { char name[64], value[256]; } reg[40]; static int nreg = -1;
static void reg_put(const char *n, const char *v) { int k = 0; while (k < nreg && SDL_strcasecmp(reg[k].name, n)) k++; if (k == 40) return; if (k == nreg) nreg++; snprintf(reg[k].name, 64, "%s", n); snprintf(reg[k].value, 256, "%s", v); }
static void reg_load(void) { if (nreg >= 0) return; nreg = 0; char p[1200], l[400]; snprintf(p, sizeof p, "%s/settings.txt", opt.save); FILE *f = fopen(p, "r");
    if (f) { while (fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; char *e = strchr(l, '='); if (e) { *e = 0; reg_put(l, e + 1); } } fclose(f); }
    reg_put("Game Directory", "C:\\WIPEOUT"); reg_put("CD Directory", "C:\\WIPEOUT"); reg_put("Movie Directory", "C:\\WIPEOUT"); reg_put("Resolution", "HIGH"); }
API(RegOpenKeyExA) { U reg_load(); W32(m, a[4], 0x3000); return 0; }
API(RegEnumValueA) { U if ((int)a[1] >= nreg) return 259; strcpy(STR(a[2]), reg[a[1]].name); W32(m, a[3], (u32)strlen(reg[a[1]].name)); if (a[5]) W32(m, a[5], 1); if (a[6]) strcpy(STR(a[6]), reg[a[1]].value); if (a[7]) W32(m, a[7], (u32)strlen(reg[a[1]].value) + 1); return 0; }
API(RegSetValueExA) { U reg_load(); reg_put(STR(a[1]), STR(a[4])); char p[1200]; snprintf(p, sizeof p, "%s/settings.txt", opt.save); FILE *f = fopen(p, "w"); if (f) { for (int k = 0; k < nreg; k++) fprintf(f, "%s=%s\n", reg[k].name, reg[k].value); fclose(f); } return 0; }

/* ---- WAV files, read in chunks */
static FILE *wavs[16];
API(mmioOpenA) { U for (u32 k = 1; k < 16; k++) if (!wavs[k]) { wavs[k] = open_guest(STR(a[0]), 0); if (g_verbose) fprintf(stderr, "wave %s -> %s\n", STR(a[0]), wavs[k] ? "ok" : "not found"); return wavs[k] ? k : 0; } return 0; }
API(mmioClose) { U if (a[0] < 16 && wavs[a[0]]) { fclose(wavs[a[0]]); wavs[a[0]] = 0; } return 0; }
API(mmioRead) { U return a[0] < 16 && wavs[a[0]] ? (u32)fread(m + a[1], 1, a[2], wavs[a[0]]) : 0xffffffffu; }
API(mmioSeek) { U if (a[0] >= 16 || !wavs[a[0]]) return 0xffffffffu; fseek(wavs[a[0]], (s32)a[1], (int)a[2]); return (u32)ftell(wavs[a[0]]); }
API(mmioDescend) { U FILE *f = a[0] < 16 ? wavs[a[0]] : 0; u8 h[12]; if (!f) return 1; u32 want = L32(m, a[1]);
    for (;;) { long at = ftell(f); if (fread(h, 1, 8, f) != 8) return 265; u32 id = L32(h, 0), n = L32(h, 4), type = 0; if (id == 0x46464952) { if (fread(h + 8, 1, 4, f) != 4) return 265; type = L32(h, 8); }
        if (!(a[3] & 0x70) || (a[3] & 0x10 && id == want) || (a[3] & 0x20 && id == 0x46464952)) { W32(m, a[1], id); W32(m, a[1] + 4, n); W32(m, a[1] + 8, type); W32(m, a[1] + 12, (u32)at + 8); W32(m, a[1] + 16, 0); return 0; }
        fseek(f, at + 8 + (long)((n + 1) & ~1u), SEEK_SET); } }
API(mmioAscend) { U FILE *f = a[0] < 16 ? wavs[a[0]] : 0; if (f) fseek(f, (long)(L32(m, a[1] + 12) + ((L32(m, a[1] + 4) + 1) & ~1u)), SEEK_SET); return 0; }

/* reading through the library's own buffer: MMIOINFO says where the next byte is and where the buffer ends */
static u32 wavbuf;
API(mmioGetInfo) { U if (!wavbuf) wavbuf = heap_alloc(8192, 0); memset(m + a[1], 0, 72); W32(m, a[1] + 20, 8192); W32(m, a[1] + 24, wavbuf); W32(m, a[1] + 28, wavbuf); W32(m, a[1] + 32, wavbuf); return 0; }
API(mmioAdvance) { U u32 n = a[0] < 16 && wavs[a[0]] ? (u32)fread(m + wavbuf, 1, 8192, wavs[a[0]]) : 0; W32(m, a[1] + 28, wavbuf); W32(m, a[1] + 32, wavbuf + n); return 0; }
API(mmioSetInfo) { U FILE *f = a[0] < 16 ? wavs[a[0]] : 0; if (f) fseek(f, -(long)(L32(m, a[1] + 32) - L32(m, a[1] + 28)), SEEK_CUR); return 0; }

/* ---- start-up code of the compiler */
static u32 tls[64], ntls = 1;
API(TlsAlloc) { U return ntls < 64 ? ntls++ : 0xffffffffu; }
API(TlsGetValue) { U return a[0] < 64 ? tls[a[0]] : 0; }
API(TlsSetValue) { U if (a[0] < 64) tls[a[0]] = a[1]; return 1; }
API(GetShortPathNameA) { U if (a[1] != a[0]) strcpy(STR(a[1]), STR(a[0])); return (u32)strlen(STR(a[1])); }
API(lstrcpyA) { U strcpy(STR(a[0]), STR(a[1])); return a[0]; }
API(GetFileSize) { U u32 g[4] = {a[0], 0, 0, 2}; (void)g; if (a[1]) W32(m, a[1], 0); return file_size(a[0]); }
API(FindFirstFileA) { U FILE *f = open_guest(STR(a[0]), 0); if (g_verbose) fprintf(stderr, "find %s -> %s\n", STR(a[0]), f ? "ok" : "not found"); int dir = !f && !SDL_strcasecmp(STR(a[0]), "wipeout"); if (!f && !dir) return 0xffffffffu; u32 n = 0; if (f) { fseek(f, 0, SEEK_END); n = (u32)ftell(f); fclose(f); }
    memset(m + a[1], 0, 318); W32(m, a[1], dir ? 0x10 : 0x80); W32(m, a[1] + 32, n); const char *b = STR(a[0]), *e = strrchr(b, '\\'); snprintf(STR(a[1] + 44), 260, "%s", e ? e + 1 : b); return 0x6000; }
API(filetime) { U W32(m, a[1], L32(m, a[0])); W32(m, a[1] + 4, L32(m, a[0] + 4)); return 1; }
API(dostime) { U W16(m, a[1], 0x21); W16(m, a[2], 0); return 1; }
API(none) { U return 0xffffffffu; }
API(event) { U return 0x5000; }
API(nojoy) { U return 165; }
API(LoadStringA) { U fprintf(stderr, "message %u\n", a[1]); if (a[3]) snprintf(STR(a[2]), a[3], "Wipeout cannot go on (%u).", a[1]); return (u32)strlen(STR(a[2])); }
API(SetForegroundWindow) { U return 1; }
API(GetSystemMetrics) { U return a[0] == 0 ? 640 : a[0] == 1 ? 480 : 0; }
API(Sleep) { U u64 t = now_us() + a[0]*1000ull; while (now_us() < t) { pump(); sleep_us(4000); } return 0; }
API(PostMessageA) { U post_msg(a[1], a[2], a[3]); return 1; }

/* ---- a controller holds the keys that the game starts with */
void game_pad(const padstate *p) {
    #define ON(b) (p->buttons >> SDL_GAMEPAD_BUTTON_##b & 1)
    pad_key(0xcb, ON(DPAD_LEFT) || p->x < -.35f); pad_key(0xcd, ON(DPAD_RIGHT) || p->x > .35f); pad_key(0xc8, ON(DPAD_UP) || p->y < -.5f); pad_key(0xd0, ON(DPAD_DOWN) || p->y > .5f);
    pad_key(PAD_THRUST, ON(SOUTH)); pad_key(PAD_FIRE, ON(WEST)); pad_key(PAD_LEFT, ON(LEFT_SHOULDER) || p->l > .3f); pad_key(PAD_RIGHT, ON(RIGHT_SHOULDER) || p->r > .3f);
    pad_key(PAD_VIEW, ON(NORTH)); pad_key(1, ON(EAST)); pad_key(0x1c, ON(START) || ON(SOUTH)); pad_key(PAD_PAUSE, ON(BACK)); }
const api game_apis[] = {
    {"_ATI3DCIF_Init@0",0,api_ok},{"_ATI3DCIF_Term@0",0,api_ok},{"_ATI3DCIF_GetInfo@4",1,api_Info},{"_ATI3DCIF_ContextCreate@0",0,api_Context},{"_ATI3DCIF_ContextDestroy@4",1,api_ok},{"_ATI3DCIF_ContextSetState@12",3,api_State},
    {"_ATI3DCIF_RenderBegin@4",1,api_ok},{"_ATI3DCIF_RenderEnd@0",0,api_ok},{"_ATI3DCIF_RenderPrimList@8",2,api_Prims},{"_ATI3DCIF_TextureReg@8",2,api_TexReg},{"_ATI3DCIF_TextureUnreg@4",1,api_TexUnreg},
    E(RegOpenKeyExA,5) E(RegEnumValueA,8) E(RegSetValueExA,6) E(mmioOpenA,3) E(mmioClose,2) E(mmioRead,3) E(mmioSeek,3) E(mmioDescend,4) E(mmioAscend,3) E(mmioGetInfo,3) E(mmioAdvance,3) E(mmioSetInfo,3) E(TlsAlloc,0) E(TlsGetValue,1) E(TlsSetValue,2) E(GetShortPathNameA,3) E(lstrcpyA,2) E(GetFileSize,2)
    E(LoadStringA,4) E(SetForegroundWindow,1) E(GetSystemMetrics,1) E(PostMessageA,4) E(Sleep,1)
    {"RegCloseKey",1,api_ok},{"TlsFree",1,api_one},{"GetProcessHeap",0,api_event},{"GlobalLock",1,api_same},{"GlobalUnlock",1,api_ok},{"GlobalHandle",1,api_same},{"CreateDCA",4,api_event},{"ExtEscape",6,api_none},{"DeleteDC",1,api_one},{"PatBlt",6,api_one},
    {"SetCursor",1,api_ok},{"SetConsoleMode",2,api_one},{"WriteConsoleA",5,api_one},E(FindFirstFileA,2) {"FileTimeToLocalFileTime",2,api_filetime},{"FileTimeToDosDateTime",3,api_dostime},{"FindClose",1,api_one},{"FindNextFileA",2,api_ok},{"CreateEventA",4,api_event},{"CreateMutexA",3,api_event},{"SetEvent",1,api_one},{"ReleaseMutex",1,api_one},{"WaitForSingleObject",2,api_ok},{"GetCurrentThread",0,api_event},{"GetCurrentProcessId",0,api_one},{"SetConsoleCtrlHandler",2,api_one},{"GetConsoleMode",2,api_ok},
    {"joyGetDevCapsA",3,api_nojoy},{"joyGetPos",2,api_nojoy},{"joySetCapture",4,api_nojoy},{"joySetThreshold",2,api_nojoy},{"joyReleaseCapture",1,api_ok},{"SystemParametersInfoA",4,api_one},{"GetKeyState",1,api_ok},{"SetCursorPos",2,api_one},{"GetActiveWindow",0,api_ok},{"InvalidateRect",3,api_one},{"MessageBeep",1,api_one},{"timeBeginPeriod",1,api_ok},{"timeEndPeriod",1,api_ok},{0} };
#endif
