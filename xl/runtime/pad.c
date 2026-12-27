/* Game controllers. They hold down the game's own keys, whatever the player assigned to them; game.h says where the game keeps them. */
#include "runtime.h"
#include "game.h"
#include "../../runtime/padmap.h"
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#endif
static SDL_Gamepad *pads[8], *last; static padstate st; static SDL_JoystickID vpad; static SDL_Joystick *vj;
static int model(SDL_JoystickID id) { return (int)((u32)SDL_GetGamepadVendorForID(id) << 16 | SDL_GetGamepadProductForID(id)); }
/* Tests: RC_PAD=NAME,VENDOR,PRODUCT (hex) plugs in a made-up controller; "pad down|up BUTTON" (a trigger too) and "pad axis NAME VALUE" move it. */
static void plug_fake(void) {
    static char name[64]; unsigned v = 0, p = 0; const char *e = getenv("RC_PAD"); if (!e || sscanf(e, "%63[^,],%x,%x", name, &v, &p) < 1) return;
    SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = SDL_GAMEPAD_AXIS_COUNT; d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT; d.vendor_id = (Uint16)v; d.product_id = (Uint16)p; d.name = name;
    d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1; d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1; vpad = SDL_AttachVirtualJoystick(&d); vj = SDL_OpenJoystick(vpad); if (!vj) fprintf(stderr, "RC_PAD: %s\n", SDL_GetError());
    SDL_SetJoystickVirtualAxis(vj, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768); SDL_SetJoystickVirtualAxis(vj, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
}
void pad_script(const char *l) { char a[32], b[32]; int v = 0; if (!vj || sscanf(l, "%31s %31s %d", a, b, &v) < 2) return;
    int ax = SDL_GetGamepadAxisFromString(b), dn = !strcmp(a, "down"); if (strcmp(a, "axis") && ax >= 0) SDL_SetJoystickVirtualAxis(vj, ax, dn ? 32767 : -32768); else if (!strcmp(a, "axis")) SDL_SetJoystickVirtualAxis(vj, SDL_GetGamepadAxisFromString(b), (Sint16)v); else SDL_SetJoystickVirtualButton(vj, SDL_GetGamepadButtonFromString(b), dn); }
void pad_init(void) { if (opt.controller == -1) return; if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) { fprintf(stderr, "controllers: %s\n", SDL_GetError()); opt.controller = -1; return; } plug_fake(); }
const padstate *pad_get(void) { return &st; }
void pad_rumble(float lo, float hi, u32 ms) { if (last) SDL_RumbleGamepad(last, (Uint16)(lo*65535), (Uint16)(hi*65535), ms); }
void pad_tick(void) {
    static u64 scan; if (opt.controller == -1) return; u64 t = SDL_GetTicksNS();
    for (int k = 0; k < 8; k++) if (pads[k] && !SDL_GamepadConnected(pads[k])) { if (last == pads[k]) last = 0; SDL_CloseGamepad(pads[k]); pads[k] = 0; }
    if (t >= scan) { scan = t + 1000000000ull; int n = 0; SDL_JoystickID *id = SDL_GetGamepads(&n);
        for (int j = 0; id && j < n; j++) if (!SDL_GetGamepadFromID(id[j]) && (!opt.controller || model(id[j]) == opt.controller)) for (int k = 0; k < 8; k++) if (!pads[k]) { if ((pads[k] = SDL_OpenGamepad(id[j]))) fprintf(stderr, "controller: %s\n", SDL_GetGamepadName(pads[k])); break; }
        SDL_free(id); }
    memset(&st, 0, sizeof st);
    for (int k = 0; k < 8; k++) { SDL_Gamepad *g = pads[k]; if (!g) continue; if (!last) last = g; st.on = 1; u32 b = pad_held(g);
        #define A(n) ((float)SDL_GetGamepadAxis(g, SDL_GAMEPAD_AXIS_##n)/32767)
        float x = A(LEFTX), y = A(LEFTY), l = A(LEFT_TRIGGER), r = A(RIGHT_TRIGGER); if (b || fabsf(x) > .3f || fabsf(y) > .3f || l > .3f || r > .3f) last = g;
        st.buttons |= b; if (fabsf(x) > fabsf(st.x)) st.x = x; if (fabsf(y) > fabsf(st.y)) st.y = y; if (l > st.l) st.l = l; if (r > st.r) st.r = r; }
    game_pad(&st);
}
/* --controllers, for the Mac launcher: "model name" lines and an empty line at the start and after each change, until its input closes.
   Between the lines "listen" and "stop" on its input it also says "press MODEL BUTTON" and an empty line for each button pressed. */
static SDL_AtomicInt listening;
static int SDLCALL read_input(void *p) { (void)p; char l[80]; while (fgets(l, sizeof l, stdin)) { l[strcspn(l, "\r\n")] = 0; if (!strncmp(l, "pad ", 4)) pad_script(l + 4); else SDL_SetAtomicInt(&listening, !strcmp(l, "listen")); } _Exit(0); }
static int say_presses(void) { /* controllers are only open while it listens: the game may be using them */
    static u32 old[8]; int on = SDL_GetAtomicInt(&listening), n = 0; SDL_JoystickID *id = on ? SDL_GetGamepads(&n) : 0;
    for (int k = 0; k < 8; k++) if (pads[k] && (!on || !SDL_GamepadConnected(pads[k]))) { SDL_CloseGamepad(pads[k]); pads[k] = 0; }
    for (int j = 0; id && j < n; j++) if (!SDL_GetGamepadFromID(id[j])) for (int k = 0; k < 8; k++) if (!pads[k]) { pads[k] = SDL_OpenGamepad(id[j]); old[k] = pads[k] ? pad_held(pads[k]) : 0; break; }
    SDL_free(id);
    for (int k = 0; k < 8; k++) if (pads[k]) { u32 h = pad_held(pads[k]), hit = h & ~old[k]; old[k] = h; for (int b = 0; b < 32; b++) if (hit >> b & 1) printf("press %d %s\n\n", model(SDL_GetGamepadID(pads[k])), pad_name(b)); }
    return on; }
int pad_watch(void) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); if (!SDL_Init(SDL_INIT_GAMEPAD)) return 1; plug_fake(); SDL_DetachThread(SDL_CreateThread(read_input, "input", 0)); char old[2048] = "?", now[2048]; int on = 0;
    for (;;) {
#ifdef __APPLE__
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, on ? .015 : .3, 0);
#else
        SDL_Delay(on ? 15 : 300);
#endif
        SDL_UpdateGamepads(); SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST); size_t n = 0; now[0] = 0; int c = 0; SDL_JoystickID *id = SDL_GetGamepads(&c);
        for (int k = 0; k < c && n < sizeof now - 200; k++) { int v = model(id[k]); if (!v || v == -1) continue; const char *s = SDL_GetGamepadNameForID(id[k]); n += (size_t)snprintf(now + n, 150, "%d %.120s\n", v, s ? s : "Controller"); }
        SDL_free(id); if (strcmp(old, now)) { strcpy(old, now); printf("%s\n", now); } on = say_presses(); if (fflush(stdout)) return 0; }
}
