#pragma once
#include "runtime.h"
#ifdef GAME_ATI
#include "../games/ati.h"
#elif defined GAME_XL
#include "../games/xl.h"
#else
#include "../games/2097.h"
#endif
#ifndef RC_EXE
#define RC_EXE "D3D.EXE"
#endif
int game_racing(void);
void game_pad(const padstate *p);
