/* What differs from the original program: its film player, its CD check and its joystick. */
#include "game.h"
#ifndef GAME_ATI
#include "../../runtime/padmap.h"
void FN_MOVIE(CPU *restrict c, u8 *restrict m) { u32 name = L32(m, c->esp + 8); (void)POP(); movie_play(STR(name)); c->eax = 0; }
/* The check compares the lengths of the music tracks; a copy of the disc may differ. */
void FN_CDCHECK(CPU *restrict c, u8 *restrict m) { (void)POP(); W16(m, CD_WRONG, 0); c->eax = 0; }
static int racing; int game_racing(void) { return racing; }
void FN_RACE0(CPU *restrict c, u8 *restrict m);
void FN_RACE(CPU *restrict c, u8 *restrict m) { racing++; FN_RACE0(c, m); racing--; }
/* The game counts sixtieths of a second between two pictures, uses them in pairs, and moves a race by one step of 1/30 s for each pair, but never by less than one step.
   Quicker pictures therefore make it run too fast, and so do uneven ones. video_swap shows 30 a second and counts them; the game is told that this much time has passed, and 5 ms more so that rounding loses no step. */
void FN_STEP0(CPU *restrict c, u8 *restrict m); void FN_RSTEP0(CPU *restrict c, u8 *restrict m); void FN_CLOCK0(CPU *restrict c, u8 *restrict m);
static void count(u8 *m) { W32(m, CLOCK, now_ms() - video_steps()*100/3 - 5); }
void FN_STEP(CPU *restrict c, u8 *restrict m) { count(m); FN_STEP0(c, m); }
void FN_RSTEP(CPU *restrict c, u8 *restrict m) { count(m); FN_RSTEP0(c, m); }
void FN_CLOCK(CPU *restrict c, u8 *restrict m) { video_restart(); FN_CLOCK0(c, m); }
/* A controller is the game's joystick: an analogue stick, and one button for each thing the joystick can do in the race.
   The game's own numbers for these buttons are replaced by numbers that no menu uses. View and pause are keys, F1 and Escape: the joystick has no button that does them.
   opt.buttons says which button does what in a race; in the menus A or Start confirms and B or Back goes back. */
static padstate now;
#define ON(b) (now.buttons >> SDL_GAMEPAD_BUTTON_##b & 1)
#define ACT(k) (0x10000u << (k))
enum { THRUST, FIRE, DROP, LEFT, RIGHT, VIEW, PAUSE, ACTS };
static u32 set[ACTS] = {PAD_BIT(SOUTH), PAD_BIT(WEST), PAD_BIT(EAST), PAD_BIT(LEFT_SHOULDER) | PAD_LT, PAD_BIT(RIGHT_SHOULDER) | PAD_RT, PAD_BIT(NORTH), PAD_BIT(START)}, used;
static int does(int k) { static int wait, was, block; int a = ON(SOUTH), p = (now.buttons & set[PAUSE]) != 0;
    if (!racing) wait = 0; else if (p && !was) wait = !wait; was = p; if (!a) block = 0; else if (wait && racing) { wait = 0; block = !(set[THRUST] & PAD_BIT(SOUTH)); }      /* the A that leaves the pause menu does nothing else */
    return racing && (now.buttons & set[k] & ~(block ? PAD_BIT(SOUTH) : 0)) != 0; }
void game_pad(const padstate *p) { static const char *const names[ACTS] = {"thrust", "fire", "drop", "left", "right", "view", "pause"}; if (!used) { pad_map(opt.buttons, names, ACTS, set); for (int k = 0; k < ACTS; k++) used |= set[k]; used |= 1u << 29; }
    now = *p; if (g_mem && p->on) { W32(g_mem, JOY_ON, 1); for (u32 k = 0; k < 8; k++) W32(g_mem, JOY_MAP + 4*k, ACT(k)); }
    pad_key(1, does(PAUSE)); pad_key(0x3b, does(VIEW)); }
API(joyGetNumDevs) { U return opt.controller != -1; }
API(joyGetDevCapsA) { U memset(m + a[1], 0, a[2]); strcpy(STR(a[1] + 4), "Controller"); W32(m, a[1] + 40, 65535); W32(m, a[1] + 48, 65535); W32(m, a[1] + 60, 16); return 0; }
API(joyGetPosEx) { U u32 p = a[1]; pad_tick(); if (!now.on) return 167;
    float x = now.x, y = now.y, ax = fabsf(x) < .12f ? 0 : (x - (x < 0 ? -.12f : .12f))/.88f; if (ON(DPAD_LEFT)) ax = -1; if (ON(DPAD_RIGHT)) ax = 1;
    float ay = racing && fabsf(y) < .25f ? 0 : y; if (ON(DPAD_UP)) ay = -1; if (ON(DPAD_DOWN)) ay = 1; if (!racing && fabsf(ax) < .5f) ax = 0;
    u32 b = 0; for (int k = THRUST; k <= RIGHT; k++) if (does(k)) b |= ACT(k);
    if (ON(SOUTH) || (ON(START) && !(racing && used & PAD_BIT(START)))) b |= 2; if (!racing && (ON(EAST) || ON(BACK))) b |= 8;
    memset(m + p + 8, 0, 44); W32(m, p + 8, (u32)((ax + 1)*32767)); W32(m, p + 12, (u32)((ay + 1)*32767)); W32(m, p + 16, 32767); W32(m, p + 20, 32767); W32(m, p + 32, b); W32(m, p + 40, 65535); return 0; }
const api game_apis[] = { E(joyGetNumDevs,0) E(joyGetDevCapsA,3) E(joyGetPosEx,2) {0} };
#endif
