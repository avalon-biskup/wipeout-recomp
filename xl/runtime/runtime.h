#pragma once
#include "image.h"
#include <stdio.h>
#include <stdlib.h>
#define THUNK_BASE 0xf0000000u
#define TEB        0x7ffde000u
#define STACK_TOP  0x00200000u
extern CPU g_cpu; extern u8 *g_mem; extern u32 thunk_count; extern int g_verbose;
u32 mem_map(u32 addr, u32 size);
void report(CPU *c);
u32 guest_call(u32 fn, int n, const u32 *args);             /* stdcall: the callee pops its arguments */
void thunk_run(CPU *c, u8 *m, u32 idx);
void win32_init(void);
u32 heap_alloc(u32 size, int zero); void heap_free(u32 p); u32 heap_size(u32 p);
/* API tables, one per file; nargs is the number of stdcall dwords popped (-1: cdecl) */
typedef u32 (*api_fn)(CPU *c, u8 *m, const u32 *a);
typedef struct { const char *name; int nargs; api_fn fn; } api;
extern const api user_apis[], ddraw_apis[], sound_apis[], game_apis[];   /* end with a null name */
#define API(n) static u32 api_##n(CPU *c, u8 *m, const u32 *a)
#define E(n,k) {#n, k, api_##n},
#define U (void)c;(void)m;(void)a;
u32 api_ok(CPU *c, u8 *m, const u32 *a), api_one(CPU *c, u8 *m, const u32 *a), api_same(CPU *c, u8 *m, const u32 *a);
#define STR(p) ((char *)(m + (p)))
static inline float f32(u32 v) { float f; memcpy(&f, &v, 4); return f; }
static inline u32 u32f(float f) { u32 v; memcpy(&v, &f, 4); return v; }
/* COM objects in guest memory: +0 methods, +4 data, +8 reference count */
u32 com_new(const char *cls, const api *methods, int n, u32 data);
u32 com_ref(CPU *c, u8 *m, const u32 *a);
#define DATA(o) L32(g_mem, (o) + 4)
/* time in the game: follows the clock, or the script's own (--fast) */
u64 now_us(void); static inline u32 now_ms(void) { return (u32)(now_us()/1000); }
void sleep_us(u64 us);
void timers_run(void);
void pump(void); void post_msg(u32 msg, u32 wp, u32 lp);
void app_error(const char *msg);
_Noreturn void quit(int code);
/* video.c */
extern int g_wide;                                          /* picture shape in thousandths: 1333 = 4:3 */
extern int g_film;                                          /* a film is shown, which keeps its own time */
u32 video_steps(void); void video_restart(void);            /* thirtieths of a second shown since the last call, 1 to 4; forget the time spent loading */
void video_init(void); void video_swap(void); void video_done(void); int video_shot(const char *path);
const u8 *key_state(void);
/* gl.c: the picture is drawn at a multiple of the game's resolution */
typedef struct { float x, y, z, w; u32 color, spec; float u, v; } vert;      /* D3DTLVERTEX; for gl_tris x, y, z, w are OpenGL's clip coordinates */
typedef struct { int tex, blend, src, dst, map, zon, zwrite, zfunc, linear, wrap, cull, key, atest, afunc, aref, flat; } rstate;
int gl_init(void *(*proc)(const char *)); vert gl_clip(vert v);                                        /* from a place on the game's screen and 1/w */
void gl_dims(float *w, float *h); void gl_size(int w, int h, int scale);
void gl_tex(int id, int w, int h, const u32 *argb); void gl_tex_free(int id);
void gl_tris(const vert *v, int n, const rstate *s); void gl_clear(int color, u32 argb, int depth);
void gl_rect(float x0, float y0, float x1, float y1, u32 argb);
void gl_image(int tex, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, int key);
void gl_read(u32 *argb, int w, int h);                       /* the picture, scaled to w x h, top line first */
void gl_present(int win_w, int win_h, int stretch);
/* movie.c: plays the film in the picture; returns when it ends or a key is pressed */
void movie_play(const char *guest_path);
u32 file_size(u32 handle); void ati_frame(void); void sound_film(s16 *pcm, u32 frames); void sound_film_music(int on);
FILE *open_guest(const char *w, int write);
/* sound.c */
void sound_poll(void); void sound_done(void);
/* pad.c */
typedef struct { int on; float x, y, l, r; u32 buttons; } padstate; /* sticks -1..1, triggers 0..1, buttons as in ../../runtime/padmap.h */
void pad_init(void); void pad_tick(void); const padstate *pad_get(void); void pad_script(const char *line); void pad_key(int dik, int on); void pad_rumble(float lo, float hi, u32 ms);
int pad_watch(void);
/* set by the command line and settings */
extern struct options { const char *root, *save, *script, *buttons; int wide, scale, full, win_w, win_h, intro, filter, vsync, controller, stretch, light; } opt;
