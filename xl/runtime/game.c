/* What differs from the original program: its film player, its CD check and its joystick. */
#include "game.h"
#ifndef GAME_ATI
#include <SDL3/SDL.h>
void FN_MOVIE(CPU *restrict c, u8 *restrict m) { u32 name = L32(m, c->esp + 8); (void)POP(); movie_play(STR(name)); c->eax = 0; }
/* The check compares the lengths of the music tracks; a copy of the disc may differ. */
void FN_CDCHECK(CPU *restrict c, u8 *restrict m) { (void)POP(); W16(m, CD_WRONG, 0); c->eax = 0; }
static int racing; int game_racing(void) { return racing; }
void FN_RACE0(CPU *restrict c, u8 *restrict m);
void FN_RACE(CPU *restrict c, u8 *restrict m) { racing++; FN_RACE0(c, m); racing--; }
/* A controller is the game's joystick: an analogue stick, and one button for each thing the joystick can do in the race.
   The game's own numbers for these buttons are replaced by numbers that no menu uses. */
static padstate now;
#define ON(b) (now.buttons >> SDL_GAMEPAD_BUTTON_##b & 1)
#define ACT(k) (0x10000u << (k))
enum { THRUST, FIRE, DROP, LEFT, RIGHT, START_, VIEW, OTHER };
void game_pad(const padstate *p) { now = *p; if (g_mem && p->on) { W32(g_mem, JOY_ON, 1); for (u32 k = 0; k < 8; k++) W32(g_mem, JOY_MAP + 4*k, ACT(k)); }
    pad_key(1, racing && ON(START)); }       /* Escape: the pause menu */
API(joyGetNumDevs) { U return opt.controller != -1; }
API(joyGetDevCapsA) { U memset(m + a[1], 0, a[2]); strcpy(STR(a[1] + 4), "Controller"); W32(m, a[1] + 40, 65535); W32(m, a[1] + 48, 65535); W32(m, a[1] + 60, 16); return 0; }
API(joyGetPosEx) { U u32 p = a[1]; pad_tick(); if (!now.on) return 167;
    float x = now.x, y = now.y, ax = fabsf(x) < .12f ? 0 : (x - (x < 0 ? -.12f : .12f))/.88f; if (ON(DPAD_LEFT)) ax = -1; if (ON(DPAD_RIGHT)) ax = 1;
    float ay = racing && fabsf(y) < .25f ? 0 : y; if (ON(DPAD_UP)) ay = -1; if (ON(DPAD_DOWN)) ay = 1; if (!racing && fabsf(ax) < .5f) ax = 0;
    u32 b = 0; if (ON(SOUTH)) b |= ACT(THRUST) | 2; if (ON(WEST)) b |= ACT(FIRE); if (ON(EAST)) b |= racing ? ACT(DROP) : 8; if (ON(NORTH)) b |= ACT(VIEW); if (ON(LEFT_SHOULDER) || now.l > .3f) b |= ACT(LEFT); if (ON(RIGHT_SHOULDER) || now.r > .3f) b |= ACT(RIGHT);
    if (ON(START)) b |= racing ? 0 : 2; if (ON(BACK)) b |= racing ? ACT(OTHER) : 8;
    memset(m + p + 8, 0, 44); W32(m, p + 8, (u32)((ax + 1)*32767)); W32(m, p + 12, (u32)((ay + 1)*32767)); W32(m, p + 16, 32767); W32(m, p + 20, 32767); W32(m, p + 32, b); W32(m, p + 40, 65535); return 0; }
const api game_apis[] = { E(joyGetNumDevs,0) E(joyGetDevCapsA,3) E(joyGetPosEx,2) {0} };
#endif
