/* The films: MPEG-1 pictures, without sound on the discs of 2097 and XL (ISO 11172-2), decoded here and shown in place of the game's own player. */
#include "runtime.h"
#define MINIMP3_IMPLEMENTATION
#include "minimp3/minimp3.h"
#include <SDL3/SDL_stdinc.h>
typedef struct { const u8 *p, *end; u32 bits; int n; } bs;
static u32 peek(bs *b, int n) { while (b->n < n) { b->bits = b->bits << 8 | (b->p < b->end ? *b->p : 0); b->p++; b->n += 8; } return b->bits >> (b->n - n) & ((1u << n) - 1); }
static u32 get(bs *b, int n) { if (!n) return 0; u32 v = peek(b, n); b->n -= n; return v; }
/* Codes as text: "bits value" in the order of the standard's tables. Looked up through a table of 16 (17 with sign apart) bits. */
typedef struct { s16 v; u8 len; } code;
static code tab_inc[2048], tab_i[64], tab_p[64], tab_b[64], tab_cbp[512], tab_mv[2048], tab_dcl[512], tab_dcc[512]; static struct { u8 run, len; s16 lev; } tab_ac[65536];
static void put(code *t, int w, const char *s, int v) { int l = (int)strlen(s), x = 0; for (const char *c = s; *c; c++) x = x*2 + (*c - '0'); for (int k = 0; k < 1 << (w - l); k++) t[(x << (w - l)) + k] = (code){(s16)v, (u8)l}; }
static int vlc(bs *b, const code *t, int w) { code c = t[peek(b, w)]; if (!c.len) return -999; b->n -= c.len; return c.v; }
static void tables(void) {
    static const char *inc[] = {"1","011","010","0011","0010","00011","00010","0000111","0000110","00001011","00001010","00001001","00001000","00000111","00000110","0000010111","0000010110","0000010101","0000010100","0000010011","0000010010","00000100011","00000100010","00000100001","00000100000","00000011111","00000011110","00000011101","00000011100","00000011011","00000011010","00000011001","00000011000"};
    for (int k = 0; k < 33; k++) put(tab_inc, 11, inc[k], k + 1); put(tab_inc, 11, "00000001000", 100); put(tab_inc, 11, "00000001111", 0);
    /* macroblock kinds: 1 intra, 2 pattern, 4 backward, 8 forward, 16 new quantiser */
    put(tab_i, 6, "1", 1); put(tab_i, 6, "01", 17);
    static const struct { const char *s; int v; } p[] = {{"1",10},{"01",2},{"001",8},{"00011",1},{"00010",26},{"00001",18},{"000001",17}}, b[] = {{"10",12},{"11",14},{"010",4},{"011",6},{"0010",8},{"0011",10},{"00011",1},{"00010",30},{"000011",26},{"000010",22},{"000001",17}};
    for (int k = 0; k < 7; k++) put(tab_p, 6, p[k].s, p[k].v); for (int k = 0; k < 11; k++) put(tab_b, 6, b[k].s, b[k].v);
    static const struct { u8 v; const char *s; } cbp[] = {{60,"111"},{4,"1101"},{8,"1100"},{16,"1011"},{32,"1010"},{12,"10011"},{48,"10010"},{20,"10001"},{40,"10000"},{28,"01111"},{44,"01110"},{52,"01101"},{56,"01100"},{1,"01011"},{61,"01010"},{2,"01001"},{62,"01000"},{24,"001111"},{36,"001110"},{3,"001101"},{63,"001100"},
        {5,"0010111"},{9,"0010110"},{17,"0010101"},{33,"0010100"},{6,"0010011"},{10,"0010010"},{18,"0010001"},{34,"0010000"},{7,"00011111"},{11,"00011110"},{19,"00011101"},{35,"00011100"},{13,"00011011"},{49,"00011010"},{21,"00011001"},{41,"00011000"},{14,"00010111"},{50,"00010110"},{22,"00010101"},{42,"00010100"},
        {15,"00010011"},{51,"00010010"},{23,"00010001"},{43,"00010000"},{25,"00001111"},{37,"00001110"},{26,"00001101"},{38,"00001100"},{29,"00001011"},{45,"00001010"},{53,"00001001"},{57,"00001000"},{30,"00000111"},{46,"00000110"},{54,"00000101"},{58,"00000100"},{31,"000000111"},{47,"000000110"},{55,"000000101"},{59,"000000100"},{27,"000000011"},{39,"000000010"}};
    for (unsigned k = 0; k < sizeof cbp/sizeof *cbp; k++) put(tab_cbp, 9, cbp[k].s, cbp[k].v);
    static const char *mv[] = {"1","01","001","0001","000011","0000101","0000100","0000011","000001011","000001010","000001001","0000010001","0000010000","0000001111","0000001110","0000001101","0000001100"};
    put(tab_mv, 11, "1", 0); for (int k = 1; k < 17; k++) { char s[16]; snprintf(s, sizeof s, "%s0", mv[k]); put(tab_mv, 11, s, k); s[strlen(s) - 1] = '1'; put(tab_mv, 11, s, -k); }
    static const char *l[] = {"100","00","01","101","110","1110","11110","111110","1111110"}, *c[] = {"00","01","10","110","1110","11110","111110","1111110","11111110"}; for (int k = 0; k < 9; k++) { put(tab_dcl, 9, l[k], k); put(tab_dcc, 9, c[k], k); }
    /* coefficients: run, level, code without its sign */
    static const struct { u8 r, l; const char *s; } ac[] = {{0,1,"11"},{1,1,"011"},{0,2,"0100"},{2,1,"0101"},{0,3,"00101"},{3,1,"00111"},{4,1,"00110"},{1,2,"000110"},{5,1,"000111"},{6,1,"000101"},{7,1,"000100"},{0,4,"0000110"},{2,2,"0000100"},{8,1,"0000111"},{9,1,"0000101"},
        {0,5,"00100110"},{0,6,"00100001"},{1,3,"00100101"},{3,2,"00100100"},{10,1,"00100111"},{11,1,"00100011"},{12,1,"00100010"},{13,1,"00100000"},{0,7,"0000001010"},{1,4,"0000001100"},{2,3,"0000001011"},{4,2,"0000001111"},{5,2,"0000001001"},{14,1,"0000001110"},{15,1,"0000001101"},{16,1,"0000001000"},
        {0,8,"000000011101"},{0,9,"000000011000"},{0,10,"000000010011"},{0,11,"000000010000"},{1,5,"000000011011"},{2,4,"000000010100"},{3,3,"000000011100"},{4,3,"000000010010"},{6,2,"000000011110"},{7,2,"000000010101"},{8,2,"000000010001"},{17,1,"000000011111"},{18,1,"000000011010"},{19,1,"000000011001"},{20,1,"000000010111"},{21,1,"000000010110"},
        {0,12,"0000000011010"},{0,13,"0000000011001"},{0,14,"0000000011000"},{0,15,"0000000010111"},{1,6,"0000000010110"},{1,7,"0000000010101"},{2,5,"0000000010100"},{3,4,"0000000010011"},{5,3,"0000000010010"},{9,2,"0000000010001"},{10,2,"0000000010000"},{22,1,"0000000011111"},{23,1,"0000000011110"},{24,1,"0000000011101"},{25,1,"0000000011100"},{26,1,"0000000011011"},
        {0,16,"00000000011111"},{0,17,"00000000011110"},{0,18,"00000000011101"},{0,19,"00000000011100"},{0,20,"00000000011011"},{0,21,"00000000011010"},{0,22,"00000000011001"},{0,23,"00000000011000"},{0,24,"00000000010111"},{0,25,"00000000010110"},{0,26,"00000000010101"},{0,27,"00000000010100"},{0,28,"00000000010011"},{0,29,"00000000010010"},{0,30,"00000000010001"},{0,31,"00000000010000"},
        {0,32,"000000000011000"},{0,33,"000000000010111"},{0,34,"000000000010110"},{0,35,"000000000010101"},{0,36,"000000000010100"},{0,37,"000000000010011"},{0,38,"000000000010010"},{0,39,"000000000010001"},{0,40,"000000000010000"},{1,8,"000000000011111"},{1,9,"000000000011110"},{1,10,"000000000011101"},{1,11,"000000000011100"},{1,12,"000000000011011"},{1,13,"000000000011010"},{1,14,"000000000011001"},
        {1,15,"0000000000010011"},{1,16,"0000000000010010"},{1,17,"0000000000010001"},{1,18,"0000000000010000"},{6,3,"0000000000010100"},{11,2,"0000000000011010"},{12,2,"0000000000011001"},{13,2,"0000000000011000"},{14,2,"0000000000010111"},{15,2,"0000000000010110"},{16,2,"0000000000010101"},{27,1,"0000000000011111"},{28,1,"0000000000011110"},{29,1,"0000000000011101"},{30,1,"0000000000011100"},{31,1,"0000000000011011"}};
    for (unsigned k = 0; k < sizeof ac/sizeof *ac; k++) { int n = (int)strlen(ac[k].s), x = 0; for (const char *q = ac[k].s; *q; q++) x = x*2 + *q - '0'; for (int j = 0; j < 1 << (16 - n); j++) { int i = (x << (16 - n)) + j; tab_ac[i].run = ac[k].r; tab_ac[i].lev = ac[k].l; tab_ac[i].len = (u8)n; } }
}
static const u8 zig[64] = {0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
static const u8 intra0[64] = {8,16,19,22,26,27,29,34,16,16,22,24,27,29,34,37,19,22,26,27,29,34,34,38,22,22,26,27,29,34,37,40,22,26,27,29,32,35,40,48,26,27,29,32,35,40,48,58,26,27,29,34,38,46,56,69,27,29,35,38,46,56,69,83};
typedef struct { u8 *p[3]; } pic;
static int W, H, mbw, mbh; static u8 qi[64], qn[64]; static pic cur, ref0, ref1;     /* ref0: earlier, ref1: later */
static float cosv[8][8];
static void idct(const int *in, u8 *out, int stride, int add) {
    float t[64]; for (int y = 0; y < 8; y++) { const int *r = in + 8*y; if (!(r[0]|r[1]|r[2]|r[3]|r[4]|r[5]|r[6]|r[7])) { for (int x = 0; x < 8; x++) t[8*y + x] = 0; continue; } for (int x = 0; x < 8; x++) { float s = 0; for (int u = 0; u < 8; u++) s += cosv[x][u]*(float)r[u]; t[8*y + x] = s; } }
    for (int x = 0; x < 8; x++) for (int y = 0; y < 8; y++) { float s = 0; for (int v = 0; v < 8; v++) s += cosv[y][v]*t[8*v + x]; int k = (int)lrintf(s) + (add ? out[y*stride + x] : 0); out[y*stride + x] = (u8)(k < 0 ? 0 : k > 255 ? 255 : k); }
}
static int coef(bs *b, int *run, int *lev, int first) {       /* 0: end of block */
    u32 v = peek(b, 16); if (first && v >> 15) { b->n--; *run = 0; *lev = get(b, 1) ? -1 : 1; return 1; }
    if (!first && v >> 14 == 2) { b->n -= 2; return 0; }
    if (v >> 10 == 1) { b->n -= 6; *run = (int)get(b, 6); int l = (int)get(b, 8); if (l == 0) l = (int)get(b, 8); else if (l == 128) l = (int)get(b, 8) - 256; else if (l > 128) l -= 256; *lev = l; return 1; }
    if (!tab_ac[v].len) return -1; b->n -= tab_ac[v].len; *run = tab_ac[v].run; *lev = get(b, 1) ? -tab_ac[v].lev : tab_ac[v].lev; return 1; }
static int block(bs *b, int n, int intra, int q, int *dc, u8 *out, int stride) {
    int c[64] = {0}, i = 0, run, lev, r;
    if (intra) { int k = n < 4 ? 0 : n - 3, s = vlc(b, n < 4 ? tab_dcl : tab_dcc, 9); if (s < 0) return 0; if (s) { int d = (int)get(b, s); if (!(d >> (s - 1))) d -= (1 << s) - 1; dc[k] += d; } c[0] = dc[k]*8; }
    for (int first = !intra; (r = coef(b, &run, &lev, first)) > 0; first = 0) { i += run + (intra || !first); if (i > 63) return 0; int z = zig[i], v;
        if (intra) v = 2*lev*q*qi[z]/16; else v = (2*lev + (lev > 0 ? 1 : -1))*q*qn[z]/16; if (!(v & 1) && v) v += v > 0 ? -1 : 1; c[z] = v > 2047 ? 2047 : v < -2048 ? -2048 : v; }
    if (r < 0) return 0; idct(c, out, stride, !intra); return 1; }
static void predict(const pic *r, int mx, int my, int dx, int dy, int avg) {
    for (int c = 0; c < 3; c++) { int n = c ? 8 : 16, st = c ? mbw*8 : mbw*16, hh = c ? mbh*8 : mbh*16, vx = c ? dx/2 : dx, vy = c ? dy/2 : dy, X = mx*n + (vx >> 1), Y = my*n + (vy >> 1), hx = vx & 1, hy = vy & 1; u8 *o = cur.p[c] + my*n*st + mx*n;
        for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { 
            #define P(a, e) r->p[c][((e) < 0 ? 0 : (e) >= hh ? hh - 1 : (e))*st + ((a) < 0 ? 0 : (a) >= st ? st - 1 : (a))]
            int a = X + x, e = Y + y, v = hx && hy ? (P(a,e) + P(a+1,e) + P(a,e+1) + P(a+1,e+1) + 2) >> 2 : hx ? (P(a,e) + P(a+1,e) + 1) >> 1 : hy ? (P(a,e) + P(a,e+1) + 1) >> 1 : P(a,e); u8 *q = o + y*st + x; *q = (u8)(avg ? (*q + v + 1) >> 1 : v); } } }
static int motion(bs *b, int pred, int rsize) { int c = vlc(b, tab_mv, 11), f = 1 << rsize; if (c == -999) c = 0; int d = c; if (rsize && c) { int r = (int)get(b, rsize); d = ((c < 0 ? -c : c) - 1)*f + r + 1; if (c < 0) d = -d; } d += pred; int lim = 16*f; if (d >= lim) d -= 2*lim; else if (d < -lim) d += 2*lim; return d; }
static int ptype, fullf, fullb, rf, rb;
static void slice(bs *b, int row) {
    int q = (int)get(b, 5), addr = row*mbw - 1, dc[3] = {128,128,128}, f[2] = {0}, r[2] = {0}, kind = 0; while (get(b, 1)) get(b, 8);
    for (int first = 1;; first = 0) {
        int inc = 0, v; while ((v = vlc(b, tab_inc, 11)) == 100 || v == 0) if (v) inc += 33; if (v < 0) return; inc += v;
        for (int k = 1; k < inc; k++) { addr++; if (first || addr >= mbw*mbh) continue; dc[0] = dc[1] = dc[2] = 128; int mx = addr % mbw, my = addr/mbw;       /* skipped blocks */
            if (ptype == 2) { f[0] = f[1] = 0; predict(&ref1, mx, my, 0, 0, 0); } else { if (kind & 8) predict(&ref0, mx, my, f[0]*(fullf + 1), f[1]*(fullf + 1), 0); if (kind & 4) predict(&ref1, mx, my, r[0]*(fullb + 1), r[1]*(fullb + 1), kind & 8); } }
        if (++addr >= mbw*mbh) return; int mx = addr % mbw, my = addr/mbw; kind = vlc(b, ptype == 1 ? tab_i : ptype == 2 ? tab_p : tab_b, 6); if (kind < 0) return; if (kind & 16) q = (int)get(b, 5);
        if (kind & 1) f[0] = f[1] = r[0] = r[1] = 0; else dc[0] = dc[1] = dc[2] = 128;
        if (kind & 8) { f[0] = motion(b, f[0], rf); f[1] = motion(b, f[1], rf); } else if (ptype == 2) f[0] = f[1] = 0;
        if (kind & 4) { r[0] = motion(b, r[0], rb); r[1] = motion(b, r[1], rb); }
        int cbp = 0; if (kind & 2) { cbp = vlc(b, tab_cbp, 9); if (cbp < 0) return; } if (kind & 1) cbp = 63;
        if (!(kind & 1)) { if (ptype == 2) predict(&ref1, mx, my, f[0]*(fullf + 1), f[1]*(fullf + 1), 0); else { if (kind & 8) predict(&ref0, mx, my, f[0]*(fullf + 1), f[1]*(fullf + 1), 0); if (kind & 4) predict(&ref1, mx, my, r[0]*(fullb + 1), r[1]*(fullb + 1), kind & 8); } }
        for (int k = 0; k < 6; k++) if (cbp >> (5 - k) & 1) { int c = k < 4 ? 0 : k - 3, st = c ? mbw*8 : mbw*16; u8 *o = c ? cur.p[c] + my*8*st + mx*8 : cur.p[0] + (my*16 + (k >> 1)*8)*st + mx*16 + (k & 1)*8; if (!block(b, k, kind & 1, q, dc, o, st)) return; }
        if (!(peek(b, 23))) return; }
}
#define FILM_TEX 4095
static void show(const pic *p) {
    static u32 *t; t = realloc(t, (size_t)(W*H)*4); int st = mbw*16;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { int Y = (p->p[0][y*st + x] - 16)*298, u = p->p[1][y/2*(st/2) + x/2] - 128, v = p->p[2][y/2*(st/2) + x/2] - 128, r = (Y + 409*v + 128) >> 8, g = (Y - 100*u - 208*v + 128) >> 8, b = (Y + 516*u + 128) >> 8;
        #define K(a) (u32)((a) < 0 ? 0 : (a) > 255 ? 255 : (a))
        t[y*W + x] = 0xff000000u | K(r) << 16 | K(g) << 8 | K(b); }
    gl_tex(FILM_TEX, W, H, t); float sw, sh; gl_dims(&sw, &sh); float shape = (float)g_wide/1000, film = (float)W/(float)H, w = sw, h = sh; if (film > shape) h = sh*shape/film; else w = sw*film/shape;
    gl_clear(1, 0xff000000u, 0); gl_image(FILM_TEX, (sw - w)/2, (sh - h)/2, (sw + w)/2, (sh + h)/2, 0, 0, 1, 1, 0); video_swap(); }
static int stop_asked(const u8 *was) { pump(); const u8 *k = key_state(); static const u8 keys[] = {0x01, 0x1c, 0x39}; for (int j = 0; j < 3; j++) if (k[keys[j]] && !was[keys[j]]) return 1; const padstate *p = pad_get(); static u32 old = ~0u; u32 hit = p->buttons & ~old & 0x4f; old = p->buttons; return hit != 0; }
/* A film with sound (the ATI edition's) is a stream of packets: the pictures' are put together in place, the sound's are decoded. */
static long unpack(u8 *d, long n, s16 **pcm, u32 *frames) {
    if (L32(d, 0) != 0xba010000u) return n; u8 *a = malloc((size_t)n); long v = 0, an = 0, i = 0; if (!a) return n;
    while (i + 6 <= n) { if (d[i] || d[i+1] || d[i+2] != 1 || d[i+3] < 0xb9) { i++; continue; } int id = d[i+3]; if (id == 0xba) { i += 12; continue; } if (id == 0xb9) break;
        long p = i + 6, end = p + (d[i+4] << 8 | d[i+5]); i = end; if (end > n) break; if (id != 0xe0 && id != 0xc0) continue;
        while (p < end && d[p] == 0xff) p++; if (p < end && d[p] >> 6 == 1) p += 2; if (p >= end) continue; p += d[p] >> 4 == 2 ? 5 : d[p] >> 4 == 3 ? 10 : 1; if (p >= end) continue;
        if (id == 0xe0) { memmove(d + v, d + p, (size_t)(end - p)); v += end - p; } else { memcpy(a + an, d + p, (size_t)(end - p)); an += end - p; } }
    static mp3dec_t dec; mp3dec_init(&dec); mp3d_sample_t t[MINIMP3_MAX_SAMPLES_PER_FRAME]; u32 room = 0; long at = 0; memset(d + v, 0, 4);
    while (at < an) { mp3dec_frame_info_t f; int k = mp3dec_decode_frame(&dec, a + at, (int)(an - at), t, &f); if (!f.frame_bytes) break; at += f.frame_bytes; if (!k || f.hz != 44100) continue;
        if (*frames + (u32)k > room) { room = room*2 + 65536; s16 *q = realloc(*pcm, room*4u); if (!q) break; *pcm = q; } for (int j = 0; j < k; j++, ++*frames) for (int c = 0; c < 2; c++) (*pcm)[*frames*2 + (u32)c] = t[j*f.channels + (f.channels > 1 ? c : 0)]; }
    free(a); return v; }
void movie_play(const char *name) {
    if (!opt.intro && SDL_strcasestr(name, "intr")) return; if (g_verbose) fprintf(stderr, "film %s\n", name);
    FILE *f = open_guest(name, 0); if (!f) { fprintf(stderr, "film %s is not there\n", name); return; }
    fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); u8 *d = malloc((size_t)n + 4); n = (long)fread(d, 1, (size_t)n, f); memset(d + n, 0, 4); fclose(f); s16 *pcm = 0; u32 frames = 0; n = unpack(d, n, &pcm, &frames); int music = !pcm; g_film = 1; if (music) sound_film_music(1);
    if (!cosv[0][0]) { tables(); for (int x = 0; x < 8; x++) for (int u = 0; u < 8; u++) cosv[x][u] = (float)(cos((2*x + 1)*u*3.14159265358979/16)*(u ? .5 : .353553390593274)); }
    u8 was[256]; memcpy(was, key_state(), 256); int on = 0, have = 0, pending = 0; u64 due = now_us(); pic *disp = 0; (void)pending; double step = 40000; pic none = {{0}}; cur = ref0 = ref1 = none; W = 0;
    for (long i = 0; i + 4 <= n;) { if (d[i] || d[i+1] || d[i+2] != 1) { i++; continue; } int c = d[i+3]; i += 4; bs b = {d + i, d + n, 0, 0};
        if (on && (c == 0 || c == 0xb3 || c == 0xb7 || c == 0xb8)) { on = 0; if (ptype == 3) disp = &cur; else { pic o = ref0; ref0 = ref1; ref1 = cur; cur = o; disp = have > 1 ? &ref0 : 0; }
            if (disp) { if (pcm) { sound_film(pcm, frames); pcm = 0; } show(disp); due += (u64)step; if (stop_asked(was)) break; u64 t = now_us(); while (t < due) { sleep_us(due - t < 5000 ? due - t : 5000); pump(); t = now_us(); } if (t > due + 200000) due = t; } }
        if (c == 0xb3 && !W) { W = (int)get(&b, 12); H = (int)get(&b, 12); get(&b, 4); static const double rate[] = {25,23.976,24,25,29.97,30,50,59.94,60}; int r = (int)get(&b, 4); step = 1e6/rate[r < 9 ? r : 3]; get(&b, 18); get(&b, 1); get(&b, 10); get(&b, 1); mbw = (W + 15)/16; mbh = (H + 15)/16;
            memcpy(qi, intra0, 64); memset(qn, 16, 64); if (get(&b, 1)) for (int k = 0; k < 64; k++) qi[zig[k]] = (u8)get(&b, 8); if (get(&b, 1)) for (int k = 0; k < 64; k++) qn[zig[k]] = (u8)get(&b, 8);
            if (W < 16 || H < 16 || W > 2048 || H > 2048) break; pic *all[] = {&cur, &ref0, &ref1}; for (int k = 0; k < 3; k++) for (int j = 0; j < 3; j++) all[k]->p[j] = calloc(1, (size_t)(mbw*mbh*(j ? 64 : 256))); }
        else if (c == 0 && W) { get(&b, 10); ptype = (int)get(&b, 3); get(&b, 16); if (ptype == 2 || ptype == 3) { fullf = (int)get(&b, 1); rf = (int)get(&b, 3) - 1; } if (ptype == 3) { fullb = (int)get(&b, 1); rb = (int)get(&b, 3) - 1; } if (rf < 0) rf = 0; if (rb < 0) rb = 0;
            if (ptype >= 1 && ptype <= 3) { on = 1; if (ptype != 3) have++; } }
        else if (c >= 1 && c <= 0xaf && on && c <= mbh) slice(&b, c - 1); }
    free(pcm); sound_film(0, 0); if (music) sound_film_music(0); if (W && have) show(&ref1); pic *all[] = {&cur, &ref0, &ref1}; for (int k = 0; k < 3; k++) for (int j = 0; j < 3; j++) free(all[k]->p[j]); free(d); gl_tex_free(FILM_TEX); g_film = 0;
}
