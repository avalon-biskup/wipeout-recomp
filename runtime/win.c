// Windows only: memory reservation, timing and crash report.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "rt.h"
#include "port.h"
void crash_at(u64 host);
u64 now_ns(void){ static LARGE_INTEGER f; LARGE_INTEGER t; if(!f.QuadPart)QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t);
    return (u64)(t.QuadPart/f.QuadPart)*1000000000ull+(u64)(t.QuadPart%f.QuadPart)*1000000000ull/(u64)f.QuadPart; }
// Sleep() is only good to about a millisecond: a high-resolution waitable timer does better (Windows 10 1803+).
void nap_us(unsigned us){
    static __thread HANDLE t; static __thread int tried;
    if(!tried){ tried=1; t=CreateWaitableTimerExW(0,0,0x2 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/,TIMER_ALL_ACCESS); }
    if(t){ LARGE_INTEGER d; d.QuadPart=-(LONGLONG)us*10; if(SetWaitableTimer(t,&d,0,0,0,0)){ WaitForSingleObject(t,INFINITE); return; } }
    if(us>=1000)Sleep(us/1000); else SwitchToThread();
}
int win_reserve(void*at,u64 size,u64 commit){
    if(VirtualAlloc(at,size,MEM_RESERVE,PAGE_NOACCESS)!=at) return 0;
    return VirtualAlloc(at,commit,MEM_COMMIT,PAGE_READWRITE)==at;
}
static LONG WINAPI onfault(EXCEPTION_POINTERS*e){
    WARN("exception %08lx at %p\n",e->ExceptionRecord->ExceptionCode,e->ExceptionRecord->ExceptionAddress);
    if(e->ExceptionRecord->NumberParameters>=2) crash_at((u64)e->ExceptionRecord->ExceptionInformation[1]);
    return EXCEPTION_EXECUTE_HANDLER;
}
// The game's files sit beside Wipeout.exe, whatever folder it was started from, or in the folder that RECOMPLAUNCHER_DATA names. The log goes to wipeout.log there.
char win_home[MAX_PATH*2]=".";
void win_setup(void){
    SetUnhandledExceptionFilter(onfault); timeBeginPeriod(1);
    char exe[MAX_PATH*2]; DWORD n=GetModuleFileNameA(0,exe,sizeof exe); if(n&&n<sizeof exe){ char*s=strrchr(exe,'\\'); if(s){ *s=0; SetCurrentDirectoryA(exe); strcpy(win_home,exe); } }
    const char*own=getenv("RECOMPLAUNCHER_DATA"); if(own&&*own)SetCurrentDirectoryA(own);
    if(!GetConsoleWindow()) { if(own&&*own)CreateDirectoryA("logs",0); freopen(own&&*own?"logs/game.log":"wipeout.log","w",stderr); setvbuf(stderr,0,_IONBF,0); }
}
#endif
