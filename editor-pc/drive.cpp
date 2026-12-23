#include "drive.h"
#ifndef _WIN32
#include <unistd.h>
#endif
std::string resources;

static std::string support() { char *p = SDL_GetPrefPath(nullptr, "Wipeout Track Editor"); if (!p) throw Error(SDL_GetError()); std::string s = p; SDL_free(p); return s; }
void TestDrive::start(const Built &b, int pilot, bool rivals, bool wide) try {
    if (process) return;
    std::string root = support() + "drive", track = root + "/track"; for (auto &d : {root, track, root + "/save"}) if (!SDL_CreateDirectory(d.c_str())) throw Error("Cannot make " + d + ": " + SDL_GetError());
    for (auto &[n, d] : b.files()) save(track + "/" + n, d);
    std::vector<std::string> a;
#ifdef _WIN32       // the engine finds its files beside itself, and logs there
    a = {resources + "Wipeout.exe"}; log = resources + "wipeout.log";
#else               // the AppImage is read-only and at a new place each time: link to its files
    const char *engine = SDL_getenv("TRACKEDITOR_ENGINE"); a = {engine ? engine : resources + "../../lib/wipeout/engine", "--root", root}; log = root + "/log.txt";
    for (std::string d : {"extracted", "gen", "CD"}) { std::string l = root + "/" + d; unlink(l.c_str()); if (symlink((resources + d).c_str(), l.c_str())) throw Error("Cannot link " + l); }
#endif
    for (std::string s : {std::string("--track"), track, std::string("--drive"), std::to_string(b.original->slot) + "," + std::to_string(pilot) + "," + (rivals ? "2" : "3"), std::string("--ratio"), std::string(wide ? "16:9" : "4:3")}) a.push_back(s);
    std::vector<const char *> argv; for (auto &s : a) argv.push_back(s.c_str()); argv.push_back(nullptr);
    SDL_PropertiesID p = SDL_CreateProperties(); SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data()); SDL_IOStream *out = nullptr;
#ifndef _WIN32
    out = SDL_IOFromFile(log.c_str(), "w"); if (out) { SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_REDIRECT); SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_POINTER, out); }
#endif
    process = SDL_CreateProcessWithProperties(p); std::string e = SDL_GetError(); SDL_DestroyProperties(p); if (out) SDL_CloseIO(out); stopped = false;
    if (!process) throw Error("The game could not be started: " + e);
} catch (std::exception &e) { error = e.what(); }
void TestDrive::stop() { if (process) { stopped = true; SDL_KillProcess(process, false); } }
void TestDrive::poll() {
    int code; if (!process || !SDL_WaitProcess(process, false, &code)) return; SDL_DestroyProcess(process); process = nullptr; if (!code || stopped) return;
    std::string t; try { auto b = load(log); t.assign(b.begin(), b.end()); } catch (Error &) {} size_t at = t.size(); for (int n = 0; at && n < 5; n++) { at = t.rfind('\n', at-1); if (at == std::string::npos) { at = 0; break; } }
    error = "The game stopped unexpectedly.\n" + t.substr(at);
}
