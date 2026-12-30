// What differs between macOS, Linux and Windows. Windows-only code is in win.c.
#pragma once
#include <strings.h>
#include "cpu.h"
#include <setjmp.h>
void nap_us(unsigned us);               // short sleep, precise on both systems
int wildmatch(const char *pat, const char *name);  // DOS-style * and ?, case-insensitive
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(p,m) _mkdir(p)
// longjmp in MinGW unwinds the stack through SEH, which the generated code has no tables for: use the plain one.
typedef void *jb_t[5];
#define SETJMP(b) __builtin_setjmp(b)
#define LONGJMP(b) __builtin_longjmp(b,1)
int win_reserve(void *at, u64 size, u64 commit);
extern char win_home[];                // the program's own folder, with gen/
void win_setup(void);                   // crash report, timer resolution, game folder, log file
#else
#define O_BINARY 0
typedef jmp_buf jb_t;
#define SETJMP(b) setjmp(b)
#define LONGJMP(b) longjmp(b,1)
#endif
