/* KERNEL32, ADVAPI32 and the import table: what the C runtime and the game need.  Anything not listed stops the program with its name. */
#include "game.h"
#include <time.h>
#include <dirent.h>
#include <errno.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#define mkdir(p, mode) mkdir(p)
#endif
static u32 g_err; int g_verbose;

/* ---- heap: power-of-two size classes, 16-byte header */
#define HEAP_LO 0x10000000u
#define HEAP_HI 0x50000000u
static u32 h_next = HEAP_LO, h_mapped = HEAP_LO, h_free[32];
u32 heap_alloc(u32 size, int zero) {
    if (size > 0x20000000u) return 0;
    u32 k = 5; while ((1u << k) < size + 16) k++;
    u32 p = h_free[k];
    if (p) h_free[k] = L32(g_mem, p + 8);
    else {
        if ((u64)h_next + (1u << k) > HEAP_HI) return 0;
        p = h_next; h_next += 1u << k;
        if (h_next > h_mapped) { u32 n = (h_next - h_mapped + 0xfffff) & ~0xfffffu; mem_map(h_mapped, n); h_mapped += n; }
    }
    W32(g_mem, p, size); W32(g_mem, p + 4, k);
    if (zero) memset(g_mem + p + 16, 0, size);
    return p + 16;
}
void heap_free(u32 p) {
    if (!p) return;
    u32 b = p - 16, k = L32(g_mem, b + 4);
    if (b < HEAP_LO || b >= h_next || k > 31 || k < 5) { fprintf(stderr, "bad free %x\n", p); return; }
    W32(g_mem, b + 8, h_free[k]); h_free[k] = b;
}
u32 heap_size(u32 p) { return L32(g_mem, p - 16); }
static u32 v_next = 0x50000000u;

/* ---- files: the game sees everything in C:\WIPEOUT. It is read from opt.root; what it writes goes to opt.save, which is looked at first. */
typedef struct { FILE *f; int op; } file;
static file files[256];
static const char *rel_path(const char *w) {
#ifdef GAME_ATI                /* it has a folder of that name inside, too */
    int whole = (w[0] && w[1] == ':') || *w == '\\';
#else
    int whole = 1;
#endif
    if (w[0] && w[1] == ':') w += 2;
    for (;;) { if (*w == '\\' || *w == '/') w++; else if (*w == '.' && (w[1] == '\\' || w[1] == '/')) w += 2; else break; }
    if (whole && !strncasecmp(w, "wipeout\\", 8)) w += 8;
    while (*w == '\\' || *w == '/') w++;
    return w;
}
static int find_path(const char *root, const char *w, char *out, int mk) {
    strcpy(out, root);
    while (*w) {
        char part[256]; int n = 0;
        while (*w && *w != '\\' && *w != '/') { if (n < 255) part[n++] = *w; w++; }
        part[n] = 0; while (*w == '\\' || *w == '/') w++;
        if (!n) continue;
        DIR *d = opendir(out); struct dirent *e; char hit[256] = "";
        if (!d) return 0;
        while ((e = readdir(d))) if (!strcasecmp(e->d_name, part)) { strcpy(hit, e->d_name); break; }
        closedir(d);
        if (!hit[0]) { if (!mk) return 0; strcpy(hit, part);
            if (*w) { char t[1200]; snprintf(t, sizeof t, "%s/%s", out, hit); mkdir(t, 0755); } }
        if (strlen(out) + strlen(hit) > 1000) return 0;
        strcat(out, "/"); strcat(out, hit);
    }
    return 1;
}
FILE *open_guest(const char *w, int write) {
    char p[1400]; const char *r = rel_path(w); struct stat st; if (!*r) return 0;
    if ((find_path(opt.save, r, p, 0) && !stat(p, &st) && !S_ISDIR(st.st_mode)) ||
        (!write && find_path(opt.root, r, p, 0) && !stat(p, &st) && !S_ISDIR(st.st_mode))) return fopen(p, write ? "r+b" : "rb");
    return 0;
}
API(CreateFileA) { U
    const char *w = STR(a[0]); int write = (a[1] & 0x40000000u) != 0; char p[1400];
    FILE *f = 0;
    if (write && (a[4] == 1 || a[4] == 2 || a[4] == 4 || a[4] == 5)) {
        if (a[4] == 4) f = open_guest(w, 1);
        if (!f && find_path(opt.save, rel_path(w), p, 1)) f = fopen(p, "w+b");
    } else f = open_guest(w, write);
    if (g_verbose) fprintf(stderr, "open %s -> %s\n", w, f ? "ok" : "not found");
    if (!f) { g_err = 2; return 0xffffffffu; }
    for (u32 k = 8; k < 256; k++) if (!files[k].f) { files[k].f = f; files[k].op = 0; g_err = 0; return k*4; }
    fclose(f); g_err = 4; return 0xffffffffu;
}
static FILE *fh(u32 h) { return h/4 < 256 && !(h & 3) ? files[h/4].f : 0; }
u32 file_size(u32 h) { FILE *f = fh(h); if (!f) return 0xffffffffu; long at = ftell(f); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, at, SEEK_SET); return (u32)n; }
/* C files need a seek between reading and writing (strict on Windows) */
static FILE *fop(u32 h, int op) { FILE *f = fh(h); if (f && files[h/4].op != op) { if (files[h/4].op) fseek(f, 0, SEEK_CUR); files[h/4].op = op; } return f; }
API(ReadFile) { U FILE *f = fop(a[0], 1); if (!f) { g_err = 6; return 0; }
    u32 n = (u32)fread(m + a[1], 1, a[2], f); if (a[3]) W32(m, a[3], n); return 1; }
API(WriteFile) { U u32 n;
    if (a[0] == 0x104 || a[0] == 0x108) n = (u32)fwrite(m + a[1], 1, a[2], stderr);
    else { FILE *f = fop(a[0], 2); if (!f) { g_err = 6; return 0; } n = (u32)fwrite(m + a[1], 1, a[2], f); }
    if (a[3]) W32(m, a[3], n); return 1; }
API(SetFilePointer) { U FILE *f = fh(a[0]); if (!f) { g_err = 6; return 0xffffffffu; }
    if (fseek(f, (s32)a[1], (int)a[3])) { g_err = 131; return 0xffffffffu; } g_err = 0; return (u32)ftell(f); }
API(FlushFileBuffers) { U FILE *f = fh(a[0]); if (f) fflush(f); return 1; }
API(CloseHandle) { U FILE *f = fh(a[0]); if (f) { fclose(f); files[a[0]/4].f = 0; } return 1; }
API(DeleteFileA) { U char p[1400]; if (!find_path(opt.save, rel_path(STR(a[0])), p, 0)) { g_err = 2; return 0; } return !remove(p); }
API(GetCurrentDirectoryA) { U strcpy(STR(a[1]), "C:\\WIPEOUT"); return 10; }
/* The installer left two paths in the registry: the game's folder and the CD. Both are the same here. */
API(RegOpenKeyExA) { U W32(m, a[4], 0x3000); return 0; }
API(RegQueryValueExA) { U const char *v = STR(a[1]), *r = !strcasecmp(v, "DirectoryName") || !strcasecmp(v, "Source Directory") ? "C:\\WIPEOUT\\" : 0;
    if (g_verbose) fprintf(stderr, "registry %s\n", v);
    if (!r) return 2; if (a[4]) strcpy(STR(a[4]), r); if (a[5]) W32(m, a[5], (u32)strlen(r) + 1); return 0; }
/* ---- process */
API(GetVersion) { U return 0xc0000a04u; }                     /* Windows 98 */
API(GetCommandLineA) { U static u32 p; if (!p) { p = heap_alloc(64, 1); strcpy(STR(p), "C:\\WIPEOUT\\" RC_EXE); } return p; }
API(GetStartupInfoA) { U memset(m + a[0], 0, 68); W32(m, a[0], 68); return 0; }
API(GetModuleHandleA) { U return a[0] ? 0 : rc_image_base; }
API(GetModuleFileNameA) { U strcpy(STR(a[1]), "C:\\WIPEOUT\\" RC_EXE); return (u32)strlen(STR(a[1])); }
API(GetStdHandle) { U return a[0] == -10u ? 0x100 : a[0] == -11u ? 0x104 : 0x108; }
API(GetFileType) { U return (a[0] >> 4) == 0x10 ? 2 : 1; }
API(GetLastError) { U return g_err; }
API(ExitProcess) { U fprintf(stderr, "game exited with code %d\n", (s32)a[0]); if (g_verbose) report(c); quit(0); }
API(GetEnvironmentStrings) { U static u32 p; if (!p) p = heap_alloc(16, 1); return p; }
API(GetEnvironmentStringsW) { U return 0; }
u32 api_ok(CPU *c, u8 *m, const u32 *a) { U return 0; }
u32 api_one(CPU *c, u8 *m, const u32 *a) { U return 1; }
API(GetACP) { U return 1252; }
API(GetCPInfo) { U memset(m + a[1], 0, 20); W32(m, a[1], 1); m[a[1] + 4] = '?'; return 1; }
API(MultiByteToWideChar) { U u32 n = a[3] == 0xffffffffu ? (u32)strlen(STR(a[2])) + 1 : a[3];
    if (!a[5]) return n; if (n > a[5]) n = a[5]; for (u32 k = 0; k < n; k++) W16(m, a[4] + 2*k, m[a[2] + k]); return n; }
API(WideCharToMultiByte) { U u32 n = a[3]; if (n == 0xffffffffu) { n = 0; while (L16(m, a[2] + 2*n)) n++; n++; }
    if (!a[5]) return n; if (n > a[5]) n = a[5]; for (u32 k = 0; k < n; k++) m[a[4] + k] = (u8)L16(m, a[2] + 2*k); return n; }
static u16 ctype1(u32 ch) { u16 r = 0; if (ch > 127) return ch >= 0xc0 && ch < 256 ? (ch < 0xdf ? 0x101 : 0x102) : 0;
    if (ch >= 'A' && ch <= 'Z') r |= 0x101; if (ch >= 'a' && ch <= 'z') r |= 0x102; if (ch >= '0' && ch <= '9') r |= 4;
    if (ch == ' ' || (ch >= 9 && ch <= 13)) r |= 8; if (ch > 32 && ch < 127 && !r) r |= 0x10; if (ch < 32 || ch == 127) r |= 0x20;
    if (ch == ' ' || ch == 9) r |= 0x40; if ((ch >= '0' && ch <= '9') || ((ch|32) >= 'a' && (ch|32) <= 'f')) r |= 0x80; return r; }
API(GetStringTypeW) { U if (a[0] != 1) return 0; for (u32 k = 0; k < a[2]; k++) W16(m, a[3] + 2*k, ctype1(L16(m, a[1] + 2*k))); return 1; }
API(GetStringTypeA) { U if (a[1] != 1) return 0; for (u32 k = 0; k < a[3]; k++) W16(m, a[4] + 2*k, ctype1(m[a[2] + k])); return 1; }
static u32 remap(u32 ch, u32 fl) { if ((fl & 0x100) && ((ch >= 'A' && ch <= 'Z') || (ch >= 0xc0 && ch <= 0xde && ch != 0xd7))) return ch + 32;
    if ((fl & 0x200) && ((ch >= 'a' && ch <= 'z') || (ch >= 0xe0 && ch <= 0xfe && ch != 0xf7))) return ch - 32; return ch; }
API(LCMapStringW) { U if (!a[5]) return a[3]; for (u32 k = 0; k < a[3] && k < a[5]; k++) W16(m, a[4] + 2*k, (u16)remap(L16(m, a[2] + 2*k), a[1])); return a[3]; }
API(LCMapStringA) { U if (!a[5]) return a[3]; for (u32 k = 0; k < a[3] && k < a[5]; k++) m[a[4] + k] = (u8)remap(m[a[2] + k], a[1]); return a[3]; }
/* ---- memory */
API(HeapCreate) { U return 0x200; }
API(HeapAlloc) { U return heap_alloc(a[2], (a[1] & 8) != 0); }
API(HeapFree) { U heap_free(a[2]); return 1; }
API(HeapReAlloc) { U u32 old = heap_size(a[2]), k = L32(m, a[2] - 12);
    if (a[3] + 16 <= (1u << k)) { W32(m, a[2] - 16, a[3]); if ((a[1] & 8) && a[3] > old) memset(m + a[2] + old, 0, a[3] - old); return a[2]; }
    if (a[1] & 0x10) return 0;
    u32 p = heap_alloc(a[3], (a[1] & 8) != 0); if (p) { memcpy(m + p, m + a[2], old < a[3] ? old : a[3]); heap_free(a[2]); } return p; }
API(VirtualAlloc) { U u32 p = a[0], n = (a[1] + 0xffff) & ~0xffffu; if (!p) { p = v_next; v_next += n; } mem_map(p, a[1]); return p; }
API(GlobalAlloc) { U return heap_alloc(a[1], (a[0] & 0x40) != 0); }
API(GlobalFree) { U heap_free(a[0]); return 0; }
u32 api_same(CPU *c, u8 *m, const u32 *a) { U return a[0]; }
/* ---- time and strings */
API(GetTickCount) { U timers_run(); return now_ms(); }
static u32 put_time(u8 *m, u32 p, struct tm *t) {
    u16 v[8] = {(u16)(t->tm_year+1900),(u16)(t->tm_mon+1),(u16)t->tm_wday,(u16)t->tm_mday,(u16)t->tm_hour,(u16)t->tm_min,(u16)t->tm_sec,0};
    memcpy(m + p, v, 16); return 0; }
API(GetLocalTime) { U time_t t = time(0); return put_time(m, a[0], localtime(&t)); }
API(GetSystemTime) { U time_t t = time(0); return put_time(m, a[0], gmtime(&t)); }
API(GetTimeZoneInformation) { U memset(m + a[0], 0, 172); return 0; }
API(OutputDebugStringA) { U if (g_verbose) fprintf(stderr, "[game] %s\n", STR(a[0])); return 0; }
API(SetEndOfFile) { U FILE *f = fh(a[0]); if (f) { fflush(f); ftruncate(fileno(f), ftell(f)); } return 1; }
static u32 format(u8 *m, u32 out, u32 fmt, u32 p) {
    char *o = STR(out); const char *f = STR(fmt);
    while (*f) {
        if (*f != '%') { *o++ = *f++; continue; }
        char spec[32]; int k = 0; spec[k++] = *f++;
        while (*f && strchr("-+ #0123456789.", *f) && k < 24) spec[k++] = *f++;
        while (*f == 'l' || *f == 'h') f++;
        char t = *f ? *f++ : 0; if (t == '%') { *o++ = '%'; continue; }
        if (!t) break;
        spec[k++] = t; spec[k] = 0; u32 v = L32(m, p); p += 4;
        o += t == 's' ? sprintf(o, spec, v ? STR(v) : "(null)") : sprintf(o, spec, v);
    }
    *o = 0; return (u32)(o - STR(out)); }
API(wsprintfA) { U return format(m, a[0], a[1], c->esp + 12); }
API(wvsprintfA) { U return format(m, a[0], a[1], a[2]); }
API(lstrcatA) { U strcat(STR(a[0]), STR(a[1])); return a[0]; }
API(lstrcmpA) { U return (u32)strcmp(STR(a[0]), STR(a[1])); }
API(MessageBoxA) { U fprintf(stderr, "[message box] %s: %s\n", a[2] ? STR(a[2]) : "", a[1] ? STR(a[1]) : ""); if (a[1]) app_error(STR(a[1])); return 1; }
API(GetSystemInfo) { U memset(m + a[0], 0, 36); W32(m, a[0] + 4, 4096); W32(m, a[0] + 20, 1); W32(m, a[0] + 24, 586); return 0; }
API(GlobalMemoryStatus) { U W32(m, a[0], 32); W32(m, a[0] + 4, 20); for (u32 k = 8; k < 32; k += 4) W32(m, a[0] + k, 0x4000000); return 0; }
API(GlobalSize) { U return heap_size(a[0]); }

static const api apis[] = {
    E(CreateFileA,7) E(ReadFile,5) E(WriteFile,5) E(SetFilePointer,4) E(FlushFileBuffers,1) E(CloseHandle,1) E(DeleteFileA,1) E(SetEndOfFile,1)
    E(GetCurrentDirectoryA,2) E(GetVersion,0) E(GetCommandLineA,0) E(GetStartupInfoA,1) E(GetModuleHandleA,1) E(RegOpenKeyExA,5) E(RegQueryValueExA,6)
    E(GetModuleFileNameA,3) E(GetStdHandle,1) E(GetFileType,1) E(GetLastError,0) E(ExitProcess,1) E(GetEnvironmentStrings,0)
    E(GetEnvironmentStringsW,0) E(GetACP,0) E(GetCPInfo,2) E(MultiByteToWideChar,6) E(WideCharToMultiByte,8) E(GetStringTypeW,4)
    E(GetStringTypeA,5) E(LCMapStringW,6) E(LCMapStringA,6) E(HeapCreate,3) E(HeapAlloc,3) E(HeapFree,3) E(HeapReAlloc,4)
    E(VirtualAlloc,4) E(GlobalAlloc,2) E(GlobalFree,1) E(GlobalSize,1) E(GetTickCount,0) E(GetLocalTime,1) E(GetSystemTime,1) E(GetTimeZoneInformation,1)
    E(lstrcatA,2) E(lstrcmpA,2) E(OutputDebugStringA,1) E(MessageBoxA,4) E(wsprintfA,-1) E(wvsprintfA,3) E(GetSystemInfo,1) E(GlobalMemoryStatus,1)
    {"VirtualFree",3,api_one},{"VirtualProtect",4,api_one},{"HeapDestroy",1,api_one},{"SetHandleCount",1,api_same},{"GetOEMCP",0,api_GetACP},{"GetCurrentThreadId",0,api_one},
    {"FreeEnvironmentStringsA",1,api_one},{"FreeEnvironmentStringsW",1,api_one},{"SetStdHandle",2,api_one},{"SetCurrentDirectoryA",1,api_one},
    {"LoadLibraryA",1,api_ok},{"GetProcAddress",2,api_ok},{"SetEnvironmentVariableA",2,api_one},{"GetCurrentProcess",0,api_one},{"TerminateProcess",2,api_ExitProcess},
    {0}
};
typedef struct { const char *dll, *name; const api *a; } thunk;
static thunk thunks[1024]; u32 thunk_count;
u32 com_new(const char *cls, const api *ms, int n, u32 data) {
    static struct { const api *ms; u32 vt; } seen[16]; int k = 0;
    while (seen[k].ms && seen[k].ms != ms) k++;
    if (!seen[k].ms) { seen[k].ms = ms; seen[k].vt = heap_alloc(4*(u32)n, 0);
        for (int j = 0; j < n; j++) { thunk *t = &thunks[thunk_count]; t->dll = cls; t->name = ms[j].name ? ms[j].name : "?"; t->a = ms[j].fn ? &ms[j] : 0;
            W32(g_mem, seen[k].vt + 4*(u32)j, THUNK_BASE + 16*thunk_count++); } }
    u32 o = heap_alloc(16, 1); W32(g_mem, o, seen[k].vt); W32(g_mem, o + 4, data); W32(g_mem, o + 8, 1); return o;
}
u32 com_ref(CPU *c, u8 *m, const u32 *a) { U u32 r = L32(m, a[0] + 8) + 1; W32(m, a[0] + 8, r); return r; }
void thunk_run(CPU *c, u8 *m, u32 idx) {
    thunk *t = &thunks[idx]; const u32 sp = c->esp; u32 a[12];
    for (int k = 0; k < 12; k++) a[k] = L32(m, sp + 4 + 4*(u32)k);
    if (!t->a) {
        fprintf(stderr, "\nstopped: %s!%s is not implemented yet (called from %08x, args %x %x %x %x)\n",
                t->dll, t->name, L32(m, sp), a[0], a[1], a[2], a[3]);
        report(c); exit(5);
    }
    if (g_verbose > 1) fprintf(stderr, "%s(%x, %x, %x, %x)\n", t->name, a[0], a[1], a[2], a[3]);
    u32 r = t->a->fn(c, m, a);
    c->eax = r;
    c->esp = sp + 4 + (t->a->nargs > 0 ? 4*(u32)t->a->nargs : 0);
}
void win32_init(void) {
    static const api *const all[] = {apis, user_apis, ddraw_apis, sound_apis, game_apis};
    for (u32 k = 0; k < rc_import_count; k++) { const rc_import *i = &rc_imports[k]; thunk *t = &thunks[k]; t->dll = i->dll; t->name = i->name;
        for (int q = 0; q < 5; q++) for (const api *j = all[q]; j->name; j++) if (!strcmp(j->name, i->name)) t->a = j;
        if (!t->a && g_verbose) fprintf(stderr, "not there: %s!%s\n", i->dll, i->name);
        W32(g_mem, i->iat, THUNK_BASE + 16*k); }
    thunk_count = rc_import_count;
}
