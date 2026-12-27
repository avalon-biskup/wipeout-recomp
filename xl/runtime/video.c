/* The window, the clock, the keyboard and the Windows message queue: USER32, GDI32, DirectInput and the timers. */
#include "game.h"
#include <SDL3/SDL.h>
#define HWND 0x1234u
#ifdef GAME_ATI
#define KEY_SCAN(k) ((u32)((k) & 127) << 16 | ((k) & 128 ? 1u << 24 : 0))      /* it reads the keyboard from here */
#else
#define KEY_SCAN(k) 0u
#endif
static SDL_Window *win; static SDL_GLContext ctx; int g_wide = 1333; static int hidden;
/* ---- the clock; a test script can run it faster */
static double speed = 1; static u64 base_real, base_game;
static u64 real_us(void) { return SDL_GetTicksNS()/1000; }
u64 now_us(void) { u64 r = real_us(); if (!base_real) base_real = base_game = r; return base_game + (u64)((double)(r - base_real)*speed); }
void sleep_us(u64 us) { if (us > 100000) us = 100000; SDL_DelayPrecise((u64)((double)us*1000/speed)); }
static struct { u32 fn, period, user, id; u64 next; int once; } timer[4]; static u32 timer_id = 1; static int in_timer;
void timers_run(void) {
    if (in_timer) return; in_timer = 1; u64 t = now_us();
    for (int k = 0; k < 4; k++) if (timer[k].fn && t >= timer[k].next) { u32 a[5] = {timer[k].id, 0, timer[k].user, 0, 0}, fn = timer[k].fn; if (timer[k].once) timer[k].fn = 0;
        timer[k].next += timer[k].period*1000ull; if (timer[k].next + 100000 < t) timer[k].next = t; CPU keep = g_cpu; guest_call(fn, 5, a); u32 ti = g_cpu.ti; g_cpu = keep; g_cpu.ti = ti; }
    in_timer = 0;
}
API(timeGetTime) { U timers_run(); return now_ms(); }
API(timeGetDevCaps) { U W32(m, a[0], 1); W32(m, a[0] + 4, 65535); return 0; }
API(timeSetEvent) { U for (int k = 0; k < 4; k++) if (!timer[k].fn) { timer[k].fn = a[2]; timer[k].period = a[0] ? a[0] : 1; timer[k].user = a[3]; timer[k].once = !(a[4] & 1); timer[k].next = now_us() + timer[k].period*1000ull; return timer[k].id = ++timer_id; } return 0; }
API(timeKillEvent) { U for (int k = 0; k < 4; k++) if (timer[k].fn && timer[k].id == a[0]) { timer[k].fn = 0; return 0; } return 97; }

/* ---- the window */
static void die(const char *what) { char t[400]; snprintf(t, sizeof t, "%s\n%s", what, SDL_GetError()); app_error(t); quit(1); }
void app_error(const char *msg) { fprintf(stderr, "%s\n", msg); if (!hidden) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, RC_TITLE, msg, win); }
void video_init(void) {
    hidden = opt.script != 0; if (hidden) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
#ifdef __APPLE__
    if (hidden) SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) die("No display.");
    const SDL_DisplayMode *dm = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay()); SDL_Rect u = {0, 0, 1280, 800}; SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &u);
    g_wide = opt.wide ? opt.wide : dm && dm->h ? dm->w*1000/dm->h : 1778;
    int h = opt.win_h, w = opt.win_w ? opt.win_w : (int)((long long)h*g_wide/1000), top = u.h - 40;
    if (!hidden) { if (h > top) { w = w*top/h; h = top; } if (w > u.w) { h = h*u.w/w; w = u.w; } }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2); SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE); SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    win = SDL_CreateWindow(RC_TITLE, w, h, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (hidden ? SDL_WINDOW_HIDDEN : 0) | (opt.full && !hidden ? SDL_WINDOW_FULLSCREEN : 0));
    if (!win || !(ctx = SDL_GL_CreateContext(win))) die("The game needs a graphics driver with OpenGL 3.2.");
    if (!gl_init((void *(*)(const char *))SDL_GL_GetProcAddress)) die("The game needs a graphics driver with OpenGL 3.2.");
    int pw, ph; SDL_GetWindowSizeInPixels(win, &pw, &ph); if (!opt.scale) { opt.scale = (ph + 479)/480; if (opt.scale > 6) opt.scale = 6; }
    int hz = dm ? (int)(dm->refresh_rate + .5f) : 60; SDL_GL_SetSwapInterval(opt.vsync && !hidden && hz == 60); gl_size(640, 480, opt.scale); if (opt.full) SDL_HideCursor(); pad_init();
}
void video_done(void) { if (ctx) SDL_GL_DestroyContext(ctx); if (win) SDL_DestroyWindow(win); ctx = 0; win = 0; }
int video_shot(const char *path) { int w = 480*g_wide/1000, h = 480; u32 *p = malloc((size_t)(w*h)*4); gl_read(p, w, h); SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ARGB8888, p, w*4); int ok = s && SDL_SaveBMP(s, path); SDL_DestroySurface(s); free(p); return ok; }
static void script(void), take_shot(void);
/* The game moves by at least one step per picture, see game.c: it must not show more than 30 a second (the ATI edition: 60). */
#ifdef GAME_ATI
#define STEP 16667
#else
#define STEP 33333
#endif
int g_film; static u64 next; static u32 steps;
u32 video_steps(void) { u32 n = steps; steps = 0; return n < 1 ? 1 : n > 4 ? 4 : n; }
void video_restart(void) { steps = 0; next = now_us() + STEP; }
void video_swap(void) {
#ifdef GAME_ATI
    ati_frame();
#endif
    int w, h; script(); take_shot(); SDL_GetWindowSizeInPixels(win, &w, &h); if (!hidden) { gl_present(w, h, opt.stretch); SDL_GL_SwapWindow(win); }
    if (!g_film) { u64 t = now_us(); if (!next || next > t + 2*STEP) next = t; while (t < next) { sleep_us(next - t); t = now_us(); } u64 n = (t - next)/STEP + 1; next += n*STEP; steps += (u32)n; }
    timers_run(); sound_poll();
}
/* ---- test script: lines "ms command": key NAME [ms], pad ..., shot FILE, speed N, peek/poke, quit */
static char shot[160];         /* taken at the end of a picture */
static u64 until[SDL_SCANCODE_COUNT]; static u8 keys[SDL_SCANCODE_COUNT];
static void script(void) {
    static struct { u32 at; char l[200]; } *s; static int n = -1, k; static u64 t0;
    if (n < 0) { n = 0; if (!opt.script) return; FILE *f = fopen(opt.script, "r"); if (!f) die(opt.script); s = calloc(2000, sizeof *s); char l[256]; while (n < 2000 && fgets(l, sizeof l, f)) if (sscanf(l, "%u %199[^\n]", &s[n].at, s[n].l) == 2) n++; fclose(f); t0 = now_us(); }
    while (k < n && now_us() - t0 >= s[k].at*1000ull) { char *l = s[k++].l, a[160] = ""; int ms = 120; double v; u32 x, y;
        if (sscanf(l, "key %159s %d", a, &ms) >= 1) { for (char *c = a; *c; c++) if (*c == '_') *c = ' '; SDL_Scancode sc = SDL_GetScancodeFromName(a); if (sc) until[sc] = now_us() + (u64)ms*1000; else fprintf(stderr, "script: no key %s\n", a); }
        else if (!strncmp(l, "pad ", 4)) pad_script(l + 4); else if (sscanf(l, "shot %159[^\n]", a) == 1) take_shot(), strcpy(shot, a);
        else if (sscanf(l, "speed %lf", &v) == 1) { u64 g = now_us(); base_real = real_us(); base_game = g; speed = v; } else if (sscanf(l, "poke %x %x", &x, &y) == 2) W32(g_mem, x, y);
        else if (sscanf(l, "peek %x", &x) == 1) fprintf(stderr, "[%u] %x = %x\n", now_ms(), x, L32(g_mem, x)); else if (!strcmp(l, "trace")) report(&g_cpu);
        else if (!strcmp(l, "quit") && (take_shot(), 1)) { fprintf(stderr, "script finished\n"); quit(0); } else fprintf(stderr, "script: %s?\n", l); }
}
static void take_shot(void) { if (*shot && !video_shot(shot)) fprintf(stderr, "script: cannot write %s\n", shot); *shot = 0; }
/* ---- keyboard: DirectInput numbers */
static const u16 dik[256] = { [0x01]=SDL_SCANCODE_ESCAPE,[0x02]=SDL_SCANCODE_1,SDL_SCANCODE_2,SDL_SCANCODE_3,SDL_SCANCODE_4,SDL_SCANCODE_5,SDL_SCANCODE_6,SDL_SCANCODE_7,SDL_SCANCODE_8,SDL_SCANCODE_9,SDL_SCANCODE_0,
    SDL_SCANCODE_MINUS,SDL_SCANCODE_EQUALS,SDL_SCANCODE_BACKSPACE,SDL_SCANCODE_TAB,SDL_SCANCODE_Q,SDL_SCANCODE_W,SDL_SCANCODE_E,SDL_SCANCODE_R,SDL_SCANCODE_T,SDL_SCANCODE_Y,SDL_SCANCODE_U,SDL_SCANCODE_I,SDL_SCANCODE_O,SDL_SCANCODE_P,
    SDL_SCANCODE_LEFTBRACKET,SDL_SCANCODE_RIGHTBRACKET,SDL_SCANCODE_RETURN,SDL_SCANCODE_LCTRL,SDL_SCANCODE_A,SDL_SCANCODE_S,SDL_SCANCODE_D,SDL_SCANCODE_F,SDL_SCANCODE_G,SDL_SCANCODE_H,SDL_SCANCODE_J,SDL_SCANCODE_K,SDL_SCANCODE_L,
    SDL_SCANCODE_SEMICOLON,SDL_SCANCODE_APOSTROPHE,SDL_SCANCODE_GRAVE,SDL_SCANCODE_LSHIFT,SDL_SCANCODE_BACKSLASH,SDL_SCANCODE_Z,SDL_SCANCODE_X,SDL_SCANCODE_C,SDL_SCANCODE_V,SDL_SCANCODE_B,SDL_SCANCODE_N,SDL_SCANCODE_M,
    SDL_SCANCODE_COMMA,SDL_SCANCODE_PERIOD,SDL_SCANCODE_SLASH,SDL_SCANCODE_RSHIFT,SDL_SCANCODE_KP_MULTIPLY,SDL_SCANCODE_LALT,SDL_SCANCODE_SPACE,SDL_SCANCODE_CAPSLOCK,SDL_SCANCODE_F1,SDL_SCANCODE_F2,SDL_SCANCODE_F3,SDL_SCANCODE_F4,
    SDL_SCANCODE_F5,SDL_SCANCODE_F6,SDL_SCANCODE_F7,SDL_SCANCODE_F8,SDL_SCANCODE_F9,SDL_SCANCODE_F10,[0x47]=SDL_SCANCODE_KP_7,SDL_SCANCODE_KP_8,SDL_SCANCODE_KP_9,SDL_SCANCODE_KP_MINUS,SDL_SCANCODE_KP_4,SDL_SCANCODE_KP_5,SDL_SCANCODE_KP_6,
    SDL_SCANCODE_KP_PLUS,SDL_SCANCODE_KP_1,SDL_SCANCODE_KP_2,SDL_SCANCODE_KP_3,SDL_SCANCODE_KP_0,SDL_SCANCODE_KP_PERIOD,[0x56]=SDL_SCANCODE_NONUSBACKSLASH,SDL_SCANCODE_F11,SDL_SCANCODE_F12,[0x9c]=SDL_SCANCODE_KP_ENTER,SDL_SCANCODE_RCTRL,[0xb5]=SDL_SCANCODE_KP_DIVIDE,[0xb8]=SDL_SCANCODE_RALT,
    [0xc7]=SDL_SCANCODE_HOME,SDL_SCANCODE_UP,SDL_SCANCODE_PAGEUP,[0xcb]=SDL_SCANCODE_LEFT,[0xcd]=SDL_SCANCODE_RIGHT,[0xcf]=SDL_SCANCODE_END,SDL_SCANCODE_DOWN,SDL_SCANCODE_PAGEDOWN,SDL_SCANCODE_INSERT,SDL_SCANCODE_DELETE };
static u8 now[256], sent[256], padk[256];       /* by DirectInput number: held now, already told to the game, held by a controller */
void pad_key(int k, int on) { if (k > 0 && k < 256) padk[k] = on != 0; }
const u8 *key_state(void) {
    const bool *s = SDL_GetKeyboardState(0); u64 t = now_us(); pad_tick(); for (int k = 0; k < SDL_SCANCODE_COUNT; k++) keys[k] = s[k] || until[k] > t;
    for (int k = 0; k < 256; k++) now[k] = (dik[k] && keys[dik[k]]) || padk[k]; if (keys[SDL_SCANCODE_LALT] || keys[SDL_SCANCODE_RALT]) now[0x1c] = padk[0x1c]; return now; }
API(kb_GetDeviceState) { U pump(); const u8 *s = key_state(); memset(m + a[2], 0, a[1]); if (DATA(a[0]) == 1) for (u32 k = 0; k < 256 && k < a[1]; k++) m[a[2] + k] = s[k] ? 0x80 : 0; return 0; }
API(kb_GetDeviceData) { U static u32 seq; pump(); const u8 *s = key_state(); u32 room = L32(m, a[3]), n = 0, p = a[2]; if (DATA(a[0]) != 1) room = 0;
    for (u32 k = 1; k < 256 && n < room; k++) if (s[k] != sent[k]) { sent[k] = s[k]; if (p) { W32(m, p, k); W32(m, p+4, s[k] ? 0x80 : 0); W32(m, p+8, now_ms()); W32(m, p+12, ++seq); p += 16; } n++; }
    W32(m, a[3], n); return 0; }
API(release) { U u32 r = L32(m, a[0] + 8); if (r) W32(m, a[0] + 8, --r); return r; }
static const api kb_m[18] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"GetCapabilities"},{"EnumObjects"},{"GetProperty"},{"SetProperty",3,api_ok},{"Acquire",1,api_ok},{"Unacquire",1,api_ok},
    {"GetDeviceState",3,api_kb_GetDeviceState},{"GetDeviceData",5,api_kb_GetDeviceData},{"SetDataFormat",2,api_ok},{"SetEventNotification",2,api_ok},{"SetCooperativeLevel",3,api_ok} };
API(di_CreateDevice) { U W32(m, a[2], com_new("IDirectInputDevice", kb_m, 18, L32(m, a[1]) == 0x6f1d2b61)); return 0; }
static const api di_m[8] = { {"QueryInterface"},{"AddRef",1,com_ref},{"Release",1,api_release},{"CreateDevice",4,api_di_CreateDevice},{"EnumDevices",5,api_ok},{"GetDeviceStatus"},{"RunControlPanel"},{"Initialize",3,api_ok} };
API(DirectInputCreateA) { U W32(m, a[2], com_new("IDirectInput", di_m, 8, 0)); return 0; }

/* ---- messages */
typedef struct { u32 msg, wp, lp; } wmsg; static wmsg q[256]; static unsigned qh, qt; static u32 wndproc;
void post_msg(u32 msg, u32 wp, u32 lp) { if (qt - qh < 256) q[qt++ & 255] = (wmsg){msg, wp, lp}; }
static u32 send(u32 msg, u32 wp, u32 lp) { if (!wndproc) return 0; u32 a[4] = {HWND, msg, wp, lp}; return guest_call(wndproc, 4, a); }
static u32 vk(int sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return (u32)('A' + sc - SDL_SCANCODE_A); if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return (u32)('1' + sc - SDL_SCANCODE_1); if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return (u32)(0x70 + sc - SDL_SCANCODE_F1);
    switch (sc) { case SDL_SCANCODE_0: return '0'; case SDL_SCANCODE_BACKSPACE: return 8; case SDL_SCANCODE_TAB: return 9; case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 13; case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: return 16; case SDL_SCANCODE_LCTRL: case SDL_SCANCODE_RCTRL: return 17;
        case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: return 18; case SDL_SCANCODE_ESCAPE: return 27; case SDL_SCANCODE_SPACE: return 32; case SDL_SCANCODE_PAGEUP: return 33; case SDL_SCANCODE_PAGEDOWN: return 34; case SDL_SCANCODE_END: return 35; case SDL_SCANCODE_HOME: return 36;
        case SDL_SCANCODE_LEFT: return 37; case SDL_SCANCODE_UP: return 38; case SDL_SCANCODE_RIGHT: return 39; case SDL_SCANCODE_DOWN: return 40; case SDL_SCANCODE_INSERT: return 45; case SDL_SCANCODE_DELETE: return 46; } return 0; }
void pump(void) {
    static u8 told[256]; SDL_Event e; script(); sound_poll(); timers_run();
    while (SDL_PollEvent(&e)) switch (e.type) {
        case SDL_EVENT_QUIT: quit(0); break;
        case SDL_EVENT_KEY_DOWN: if (e.key.key == SDLK_RETURN && (e.key.mod & SDL_KMOD_ALT) && !e.key.repeat) { bool f = SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN; SDL_SetWindowFullscreen(win, !f); if (f) SDL_ShowCursor(); else SDL_HideCursor(); } break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: memset(until, 0, sizeof until); break; }
    const u8 *s = key_state(); for (int k = 1; k < 256; k++) if (s[k] != told[k]) { told[k] = s[k]; u32 v = vk(dik[k]); if (v) post_msg(s[k] ? 0x100 : 0x101, v, (s[k] ? 1 : 0xc0000001u) | KEY_SCAN(k)); }
}
static void put_msg(u8 *m, u32 p, wmsg *w) { W32(m, p, HWND); W32(m, p+4, w->msg); W32(m, p+8, w->wp); W32(m, p+12, w->lp); W32(m, p+16, now_ms()); W32(m, p+20, 0); W32(m, p+24, 0); }
API(PeekMessageA) { U pump(); if (qh == qt) return 0; put_msg(m, a[0], &q[qh & 255]); if (a[4] & 1) qh++; return 1; }
API(GetMessageA) { U while (pump(), qh == qt) sleep_us(3000); wmsg w = q[qh++ & 255]; put_msg(m, a[0], &w); return w.msg != 0x12; }
API(DispatchMessageA) { U return send(L32(m, a[0]+4), L32(m, a[0]+8), L32(m, a[0]+12)); }
API(SendMessageA) { U return a[0] == HWND ? send(a[1], a[2], a[3]) : 0; }
API(PostQuitMessage) { U post_msg(0x12, a[0], 0); return 0; }
API(RegisterClassA) { U wndproc = L32(m, a[0]+4); return 1; }
API(CreateWindowExA) { U if (g_verbose) fprintf(stderr, "window %s '%s'\n", a[1] > 65535 ? STR(a[1]) : "?", a[2] ? STR(a[2]) : ""); if (a[10] && !wndproc) return 0x1300; static int once; if (once++) return 0x1300u + (u32)once; send(1, 0, 0); post_msg(0x100, 13, 1); return HWND;     /* Enter starts the game from its settings window */ }
/* The ATI edition waits to be told that it is the program in front. */
API(ShowWindow) { U
#ifdef GAME_ATI
    static int once; if (!once++) send(0x1c, 1, 0);
#endif
    return 1; }
API(DestroyWindow) { U if (a[0] == HWND) send(2, 0, 0); return 1; }
API(handle) { U return 0x2000; }
API(SetRect) { U for (u32 k = 0; k < 4; k++) W32(m, a[0] + 4*k, a[1 + k]); return 1; }
API(WindowRect) { U W32(m, a[1], 0); W32(m, a[1]+4, 0); W32(m, a[1]+8, 640); W32(m, a[1]+12, 480); return 1; }
API(BeginPaint) { U memset(m + a[1], 0, 64); W32(m, a[1], 0x2000); return 0x2000; }
API(GetObjectA) { U memset(m + a[2], 0, a[1]); return a[1]; }
API(DialogBoxParamA) { U if (g_verbose) fprintf(stderr, "dialog asked for\n"); return 0; }
API(GetSystemPaletteEntries) { U if (a[3]) memset(m + a[3], 0, 4*a[2]); return a[2]; }
const api user_apis[] = { E(timeGetTime,0) E(timeGetDevCaps,2) E(timeSetEvent,5) E(timeKillEvent,1) E(DirectInputCreateA,4) E(PeekMessageA,5) E(GetMessageA,4) E(DispatchMessageA,1) E(SendMessageA,4) E(PostQuitMessage,1) E(RegisterClassA,1)
    E(CreateWindowExA,12) E(DestroyWindow,1) E(SetRect,5) E(BeginPaint,2) E(GetObjectA,3) E(DialogBoxParamA,5) E(GetSystemPaletteEntries,4)
    {"EndPaint",2,api_one},{"TranslateMessage",1,api_one},{"DefWindowProcA",4,api_ok},{"ShowWindow",2,api_ShowWindow},{"UpdateWindow",1,api_one},{"ShowCursor",1,api_ok},{"SetWindowPos",7,api_one},{"SetWindowLongA",3,api_ok},{"SetWindowTextA",2,api_one},
    {"GetClientRect",2,api_WindowRect},{"GetWindowRect",2,api_WindowRect},{"GetDesktopWindow",0,api_handle},{"FindWindowA",2,api_ok},{"GetLastActivePopup",1,api_same},{"BringWindowToTop",1,api_one},{"LoadIconA",2,api_handle},{"LoadCursorA",2,api_handle},{"LoadBitmapA",2,api_handle},
    {"GetSysColor",1,api_ok},{"FillRect",3,api_one},{"EndDialog",2,api_one},{"GetDlgItem",2,api_ok},{"SetWindowsHookExA",4,api_handle},{"UnhookWindowsHookEx",1,api_one},{"CallNextHookEx",4,api_ok},{"SetFocus",1,api_ok},{"GetDC",1,api_handle},{"ReleaseDC",2,api_one},
    {"DPtoLP",3,api_one},{"BitBlt",9,api_one},{"SetMapMode",2,api_one},{"GetMapMode",1,api_one},{"SelectObject",2,api_handle},{"CreateCompatibleDC",1,api_handle},{"CreateSolidBrush",1,api_handle},{"DeleteDC",1,api_one},{"DeleteObject",1,api_one},{"GetStockObject",1,api_handle},
    {"CompareStringA"},{0} };
