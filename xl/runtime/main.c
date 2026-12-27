/* Guest memory, dispatch, crash reports and entry point. */
#include "game.h"
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#define STACKTRACE()
#else
#include <sys/mman.h>
#include <signal.h>
#include <execinfo.h>
#define STACKTRACE() do { void *bt[40]; backtrace_symbols_fd(bt, backtrace(bt, 40), 2); } while (0)
#endif

static rc_fn *g_dispatch;                       /* indexed by addr - image base */
CPU g_cpu; u8 *g_mem;

u32 mem_map(u32 addr, u32 size) {
    u32 a = addr & ~0x3fffu; u64 e = ((u64)addr + size + 0x3fff) & ~0x3fffull;
#ifdef _WIN32
    if (!VirtualAlloc(g_mem + a, (size_t)(e - a), MEM_COMMIT, PAGE_READWRITE)) { app_error("Out of memory."); exit(1); }
#else
    if (mprotect(g_mem + a, e - a, PROT_READ|PROT_WRITE)) { perror("mprotect"); exit(1); }
#endif
    return addr;
}
void report(CPU *c) {
    fprintf(stderr, "eax=%08x ecx=%08x edx=%08x ebx=%08x esp=%08x ebp=%08x esi=%08x edi=%08x\n",
            c->eax, c->ecx, c->edx, c->ebx, c->esp, c->ebp, c->esi, c->edi);
    fprintf(stderr, "last functions entered:");
    for (u32 k = 24; k; k--) fprintf(stderr, " %x", c->trace[(c->ti - k) & 255]);
    fprintf(stderr, "\nstack:"); for (u32 p = c->esp, n = 0; n < 24 && p < STACK_TOP - 4; p += 4) { u32 v = L32(g_mem, p); if (v > rc_image_base && v < rc_image_base + rc_image_size) { fprintf(stderr, " %x", v); n++; } }
    fprintf(stderr, "\n");
}
_Noreturn void rc_trap(CPU *c, u32 addr, const char *why) {
    fprintf(stderr, "\n*** TRAP at %08x: %s\n", addr, why); report(c);
    STACKTRACE();
    app_error("The game stopped with an error. Its log file says more.");
    _exit(3);
}
#ifdef _WIN32
static LONG WINAPI on_fault(EXCEPTION_POINTERS *x) {
    EXCEPTION_RECORD *r = x->ExceptionRecord; fprintf(stderr, "\n*** exception %08lx at program offset %llx", r->ExceptionCode, (u64)r->ExceptionAddress - (u64)GetModuleHandleW(0));
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        u64 off = r->ExceptionInformation[1] - (u64)g_mem;
        if (off < (1ull << 32)) fprintf(stderr, ", guest address %08llx", off);
        else fprintf(stderr, ", address %llx", (u64)r->ExceptionInformation[1]);
    }
    fprintf(stderr, "\n"); report(&g_cpu);
    app_error("The game stopped with an error. Its log file says more.");
    _exit(4);
}
#else
static void on_fault(int sig, siginfo_t *si, void *u) {
    (void)u; intptr_t off = (u8 *)si->si_addr - g_mem;
    fprintf(stderr, "\n*** signal %d, ", sig);
    if (off >= 0 && off < (1ll << 32)) fprintf(stderr, "guest address %08llx\n", (long long)off);
    else fprintf(stderr, "host address %p\n", si->si_addr);
    report(&g_cpu);
    STACKTRACE();
    _exit(4);
}
#endif
void rc_call(CPU *c, u8 *m, u32 addr) {
    if (addr - rc_image_base < rc_image_size) {
        rc_fn f = g_dispatch[addr - rc_image_base];
        if (f) { f(c, m); return; }
        fprintf(stderr, "\nmissed code target %x: add it to extra.txt and retranslate\n", addr);
        rc_trap(c, addr, "indirect call to untranslated code");
    }
    if (addr >= THUNK_BASE && addr < THUNK_BASE + thunk_count*16) { thunk_run(c, m, (addr - THUNK_BASE)/16); return; }
    rc_trap(c, addr, "indirect call outside the program");
}
/* Call guest code from the host (stdcall: the callee pops its arguments). */
u32 guest_call(u32 fn, int n, const u32 *args) {
    CPU *c = &g_cpu; u8 *m = g_mem;
    for (int k = n; k--;) PUSH(args[k]);
    PUSH(0xdeadbeefu);
    rc_call(c, m, fn);
    return c->eax;
}
double rc_ld80(const u8 *m, u32 a) {
    u64 f = L64(m, a); u16 e = L16(m, a + 8);
    double v = (e & 0x7fff) || f ? ldexp((double)f, (e & 0x7fff) - 16383 - 63) : 0.0;
    return e >> 15 ? -v : v;
}
void rc_st80(u8 *m, u32 a, double v) {
    int e = 0; double x = frexp(fabs(v), &e);
    u64 f = x ? (u64)ldexp(x, 64) : 0;
    W64(m, a, f); W16(m, a + 8, (u16)((x ? e + 16382 : 0) | (signbit(v) ? 0x8000 : 0)));
}
static void runtime_init(const char *exe) {
#ifdef _WIN32
    g_mem = VirtualAlloc(0, 1ull << 32, MEM_RESERVE, PAGE_NOACCESS); if (!g_mem) { app_error("Could not reserve memory. 64-bit Windows is needed."); exit(1); }
    SetUnhandledExceptionFilter(on_fault);
#else
    g_mem = mmap(0, 1ull << 32, PROT_NONE, MAP_PRIVATE|MAP_ANON|MAP_NORESERVE, -1, 0);
    if (g_mem == MAP_FAILED) { perror("mmap"); exit(1); }
    struct sigaction sa = {0}; sa.sa_sigaction = on_fault; sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, 0); sigaction(SIGBUS, &sa, 0);
#endif
    FILE *f = fopen(exe, "rb"); if (!f) { perror(exe); exit(1); }
    static u8 hdr[4096]; fread(hdr, 1, sizeof hdr, f);
    u32 pe = L32(hdr, 0x3c), n = L16(hdr, pe + 6), sec = pe + 24 + L16(hdr, pe + 20);
    if (L32(hdr, pe + 24 + 16) + rc_image_base != rc_image_entry) { app_error("These are not the files of this version of the game."); exit(1); }
    mem_map(rc_image_base, rc_image_size);
    memcpy(g_mem + rc_image_base, hdr, sizeof hdr);
    for (u32 k = 0; k < n; k++, sec += 40) {
        u32 vs = L32(hdr, sec+8), va = L32(hdr, sec+12), rs = L32(hdr, sec+16), rp = L32(hdr, sec+20);
        (void)vs; if (va + rs > rc_image_size) rs = rc_image_size - va; if (!rp) continue;       /* nothing in the file: zeros */
        fseek(f, rp, SEEK_SET); fread(g_mem + rc_image_base + va, 1, rs, f);
    }
    fclose(f);
    g_dispatch = calloc(rc_image_size, sizeof *g_dispatch);
    for (u32 k = 0; k < rc_entry_count; k++) g_dispatch[rc_entries[k].addr - rc_image_base] = rc_entries[k].fn;
    /* 1 MB stack and a TEB with an empty exception chain */
    mem_map(STACK_TOP - 0x100000, 0x100000); mem_map(TEB, 0x1000);
    g_cpu.esp = STACK_TOP - 64; g_cpu.fs = TEB; g_cpu.fcw = 0x27f;
    W32(g_mem, TEB, 0xffffffffu); W32(g_mem, TEB + 4, STACK_TOP); W32(g_mem, TEB + 0x18, TEB);
    win32_init();
}
#ifdef __APPLE__
#include <SDL3/SDL_main.h>
#else
#define SDL_MAIN_HANDLED
#endif
#include <SDL3/SDL.h>
struct options opt = {.wide = 1333, .scale = 3, .win_h = 960, .intro = 1, .filter = 1, .vsync = 1, .light = 100};
_Noreturn void quit(int code) { sound_done(); video_done(); fflush(0); _exit(code); }
static int shape(const char *s) { int w = 0, h = 0; if (!strcmp(s, "screen")) return 0; return sscanf(s, "%d:%d", &w, &h) == 2 && w > 0 && h > 0 ? w*1000/h : 1333; }
int main(int argc, char **argv) {
    static char exe[1100];
    for (int k = 1; k < argc; k++) { const char *o = argv[k], *v = k + 1 < argc ? argv[k+1] : ""; int one = 0;
        if (!strcmp(o, "--controllers")) return pad_watch();
        else if (!strcmp(o, "--root")) opt.root = v; else if (!strcmp(o, "--save")) opt.save = v; else if (!strcmp(o, "--script")) opt.script = v;
        else if (!strcmp(o, "--ratio")) opt.wide = shape(v); else if (!strcmp(o, "--scale")) opt.scale = atoi(v); else if (!strcmp(o, "--controller")) opt.controller = atoi(v); else if (!strcmp(o, "--buttons")) opt.buttons = v; else if (!strcmp(o, "--light")) opt.light = atoi(v);
        else if (!strcmp(o, "--window")) sscanf(v, "%dx%d", &opt.win_w, &opt.win_h);
        else { one = 1; if (!strcmp(o, "--fullscreen")) opt.full = 1; else if (!strcmp(o, "--no-intro")) opt.intro = 0; else if (!strcmp(o, "--intro")) opt.intro = 1;
            else if (!strcmp(o, "--no-vsync")) opt.vsync = 0; else if (!strcmp(o, "--sharp")) opt.filter = 0; else if (!strcmp(o, "--stretch")) opt.stretch = 1; else if (!strcmp(o, "-v")) g_verbose++;
            else { fprintf(stderr, "unknown option %s\n", o); return 2; } }
        if (!one) k++; }
    if (!opt.root) { fprintf(stderr, "usage: engine --root DIR [--save DIR] [options]\n"); return 2; }
    if (!opt.save) opt.save = opt.root;
#ifdef GAME_ATI
    opt.wide = 1333;       /* this edition cuts its picture at the edges of 4:3 */
#endif
    snprintf(exe, sizeof exe, "%s/" RC_EXE, opt.root);
    runtime_init(exe); video_init();
    CPU *c = &g_cpu; u8 *m = g_mem; PUSH(0xdeadbeefu); rc_call(c, m, rc_image_entry); quit(0);
}
