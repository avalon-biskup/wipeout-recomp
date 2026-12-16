// Windows only: memory reservation, timing, crash report, and stand-ins for the Mac-only MetalFX code.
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
// The game's files sit beside Wipeout.exe, whatever folder it was started from. The log goes to wipeout.log there.
void win_setup(void){
    SetUnhandledExceptionFilter(onfault); timeBeginPeriod(1);
    char exe[MAX_PATH*2]; DWORD n=GetModuleFileNameA(0,exe,sizeof exe); if(n&&n<sizeof exe){ char*s=strrchr(exe,'\\'); if(s){ *s=0; SetCurrentDirectoryA(exe); } }
    if(!GetConsoleWindow()) { freopen("wipeout.log","w",stderr); setvbuf(stderr,0,_IONBF,0); }
}
// No MetalFX on Windows: the 2x picture is scaled to the window by SDL instead.
int mfx_supported(void){ return 1; }
int mfx_start(void*l){ (void)l; return 0; }
int mfx_present(const u32*px,int w,int h,float a){ (void)px;(void)w;(void)h;(void)a; return 0; }
void mfx_dump(const char*bmp){ (void)bmp; }
#endif
