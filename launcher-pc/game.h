// The launcher's settings, and starting the games: the same choices as launcher/Game.swift.
#pragma once
#include "buttons.h"
#include "gamedata.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

struct Size { int w, h; bool operator==(const Size &) const = default; std::string label() const { return std::to_string(w) + " × " + std::to_string(h); } std::string argument() const { return std::to_string(w) + "x" + std::to_string(h); } };
inline const char *const shapes[3] = {"4:3", "16:10", "16:9"};
inline const std::vector<Size> sizes[3] = {
    {{640, 480}, {960, 720}, {1280, 960}, {1600, 1200}, {1920, 1440}},
    {{768, 480}, {1152, 720}, {1440, 900}, {1680, 1050}, {1920, 1200}, {2304, 1440}},
    {{854, 480}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}}};
inline SDL_Rect screen;     // room for the game's window, title bar included; empty: not known

inline std::string readText(const std::string &p) { size_t n; char *d = (char *)SDL_LoadFile(p.c_str(), &n); std::string s = d ? std::string(d, n) : ""; SDL_free(d); return s; }

/// A model of controller, numbered as the engines do. 0: whichever is used; -1: none.
struct Controller { int id = 0; std::string name = "Any controller"; bool operator==(const Controller &) const = default; };
inline const std::pair<int, const char *> lights[3] = {{100, "Original"}, {140, "Brighter"}, {190, "Brightest"}};     // how bright the 3D of 2097 and XL is

struct Settings {
    bool fullscreen = false, doubled = true, smooth = true, enhanced = true, intro = true, sharp = true, soft = true; int shape = 0, light = 0; Size window = {960, 720};      // sharp, soft, light: 2097 and XL
    gamedata::Title title = gamedata::First, release = gamedata::W2097; Controller controller; ButtonMap buttons{false}, laterButtons{true};      // the first game's, and those of 2097 and XL
    /// The button map of the game shown.
    ButtonMap &map() { return title == gamedata::First ? buttons : laterButtons; }
    const ButtonMap &map() const { return title == gamedata::First ? buttons : laterButtons; }
    bool operator==(const Settings &) const = default;
    /// The sizes this screen has room for.
    static std::vector<Size> choices(int shape) { std::vector<Size> v; for (auto s : sizes[shape]) if (v.empty() || !screen.w || (s.w <= screen.w && s.h + 32 <= screen.h)) v.push_back(s); return v; }
    std::vector<Size> choices() const { return choices(shape); }
    /// Another shape keeps the closest window size.
    void reshape(int n) { auto a = choices(); size_t i = (size_t)(std::find(a.begin(), a.end(), window) - a.begin()); if (i >= a.size()) i = 1; shape = n; auto b = choices(); window = b[std::min(i, b.size() - 1)]; }
    void load(const std::string &saves) {
        // the first time, what was chosen in the game's own launch screen, which numbers the shapes 4:3, 16:9, 16:10
        if (std::string r = readText(saves + "/ratio"); !r.empty()) { int i = SDL_atoi(r.c_str()); shape = i == 1 ? 2 : i == 2 ? 1 : 0; }
        if (std::string r = readText(saves + "/metalfx"); !r.empty()) doubled = SDL_atoi(r.c_str()) != 0;
        std::map<std::string, std::string> v; std::string l; for (char c : readText(saves + "/launcher.ini") + "\n") if (c == '\n') { size_t e = l.find('='); if (e != std::string::npos) v[l.substr(0, e)] = l.substr(e + 1); l.clear(); } else if (c != '\r') l += c;
        auto flag = [&](const char *k, bool &b) { if (v.count(k)) b = SDL_atoi(v[k].c_str()) != 0; }; flag("fullscreen", fullscreen); flag("double", doubled); flag("smooth", smooth); flag("enhanced", enhanced); flag("intro", intro); flag("sharp", sharp); flag("softtextures", soft);
        for (int i = 0; i < gamedata::Titles; i++) if (v["title"] == gamedata::keys[i]) title = (gamedata::Title)i; if (v["release"] == gamedata::keys[gamedata::XL]) release = gamedata::XL; for (int i = 0; i < 3; i++) if (SDL_atoi(v["light"].c_str()) == lights[i].first) light = i;
        if (int id = SDL_atoi(v["controller"].c_str())) controller = {id, id == -1 ? "Keyboard only" : v["controllername"]};
        buttons.read(v["buttons"]); laterButtons.read(v["laterbuttons"]);
        for (int i = 0; i < 3; i++) if (v["shape"] == shapes[i]) shape = i;
        auto c = choices(); Size s = {0, 0}; SDL_sscanf(v["window"].c_str(), "%dx%d", &s.w, &s.h); window = std::find(c.begin(), c.end(), s) != c.end() ? s : c[std::min<size_t>(1, c.size() - 1)];
    }
    bool save(const std::string &saves) const {
        std::string t = std::string("shape=") + shapes[shape] + "\nwindow=" + window.argument() + "\ntitle=" + gamedata::keys[title] + "\nrelease=" + gamedata::keys[release] + "\nlight=" + std::to_string(lights[light].first) + "\ncontroller=" + std::to_string(controller.id) + "\ncontrollername=" + controller.name + "\nbuttons=" + buttons.text() + "\nlaterbuttons=" + laterButtons.text() + "\n"; for (auto &[k, b] : {std::pair{"fullscreen", fullscreen}, {"double", doubled}, {"smooth", smooth}, {"enhanced", enhanced}, {"intro", intro}, {"sharp", sharp}, {"softtextures", soft}}) t += std::string(k) + (b ? "=1\n" : "=0\n");
        SDL_CreateDirectory(saves.c_str()); return SDL_SaveFile((saves + "/launcher.ini").c_str(), t.data(), t.size());
    }
    std::vector<std::string> arguments() const {
        std::vector<std::string> a = {"--ratio", shapes[shape], "--controller", std::to_string(controller.id), "--buttons", map().text(), intro ? "--intro" : "--no-intro"};
        if (title == gamedata::First) { a.push_back("--metalfx"); a.push_back(doubled && enhanced ? "on" : "off"); } else { for (auto s : {"--scale", sharp ? "4" : "1", "--light"}) a.push_back(s); a.push_back(std::to_string(lights[light].first)); if (!soft) a.push_back("--sharp"); }
        if (fullscreen) a.push_back("--fullscreen"); else { a.push_back("--window"); a.push_back(window.argument()); } return a;
    }
    std::string note() const {
        if (title != gamedata::First) return std::string(sharp ? "The 3D is drawn at four times the original resolution. " : "The original 640 × 480. ") + (shape ? "The wide picture shows more of the track." : "Wider pictures show more of the track.");
        return std::string(enhanced ? "Tracks are visible much further ahead. " : "The original 3D of 1995, with its short view. ") + (smooth ? "Races run at 60 frames a second." : "Races run at the original 30."); }
};

struct Launcher {
    enum Files { Missing, Adding, Ready };
    Files files = Missing; std::string error, adding, own, support, saves, log; Settings settings; SDL_Process *game = nullptr;
    SDL_Thread *thread = nullptr; SDL_AtomicInt permille = {0}, stop = {0}, finished = {0}; std::string chosen, failure; gamedata::Title found = gamedata::First;

    /// `own`: the folder with the launcher, ending in a separator.
    explicit Launcher(const std::string &own_) : own(own_) {
        if (const char *d = SDL_getenv("RECOMPLAUNCHER_DATA"); d && *d) { support = d; SDL_CreateDirectory((support + "/logs").c_str()); log = support + "/logs/game.log"; }       // another launcher's place for all of it (--data sets it too)
        else {
#ifdef _WIN32       // as before the launcher: everything stays in the program's own folder
        support = own; while (support.size() > 3 && (support.back() == '\\' || support.back() == '/')) support.pop_back(); log = support + "/wipeout.log";
#else               // where the engine looks for it (app_root in runtime/main.c)
        const char *x = SDL_getenv("XDG_DATA_HOME"), *h = SDL_getenv("HOME"); support = (x && *x == '/' ? std::string(x) : std::string(h ? h : ".") + "/.local/share") + "/Wipeout"; SDL_CreateDirectory(support.c_str()); log = support + "/game.log";
#endif
        }
        saves = support + "/save"; settings.load(saves); gamedata::clean(support); look();
    }
    ~Launcher() { SDL_SetAtomicInt(&stop, 1); if (thread) SDL_WaitThread(thread, nullptr); }
    Launcher(const Launcher &) = delete; Launcher &operator=(const Launcher &) = delete;
    bool ready() const { return files == Ready; }
    void look() {
        using namespace gamedata; auto &t = settings.title;
        if (t != First) { if (Title o = t == XL ? W2097 : XL; files != Adding && !isReady(t, support) && isReady(o, support)) t = o; settings.release = t; }     // the release that was added, the last one when both were
        if (files != Adding) files = gamedata::isReady(settings.title, support) ? Ready : Missing; }
    bool hasMusic() const { return gamedata::hasMusic(settings.title, support); }
    /// `saves` has the launcher's settings and the first game's saves.
    std::string gameSaves() const { return gamedata::home(settings.title, support) + "/save"; }
    void save() { if (!settings.save(saves)) error = "The settings can’t be saved in “" + saves + "”."; }

    void use(const std::string &path) {
        if (game || files == Adding) return; error.clear(); failure.clear(); chosen = path; adding = gamedata::leaf(path); files = Adding; for (auto a : {&permille, &stop, &finished}) SDL_SetAtomicInt(a, 0);
        thread = SDL_CreateThread([](void *u) { auto l = (Launcher *)u;
            try { l->found = gamedata::add(l->chosen, l->support, [l](double x) { SDL_SetAtomicInt(&l->permille, (int)(x * 1000)); return !SDL_GetAtomicInt(&l->stop); }); } catch (std::exception &e) { l->failure = e.what(); }
            SDL_SetAtomicInt(&l->finished, 1); return 0; }, "import", this);
        if (!thread) { files = Missing; look(); error = SDL_GetError(); }
    }
    /// True when an import has just ended.
    bool added() { if (files != Adding || !SDL_GetAtomicInt(&finished)) return false; SDL_WaitThread(thread, nullptr); thread = nullptr; files = Missing; if (failure.empty()) settings.title = found; look(); error = failure; return true; }        // it may be another game than the one shown

    /// The engine and its arguments for the game shown; sets the environment it reads.
    std::vector<std::string> command() {
        auto env = SDL_GetEnvironment(); bool later = settings.title != gamedata::First; std::string key = std::string("-") + gamedata::keys[settings.title];
        if (settings.smooth) SDL_UnsetEnvironmentVariable(env, "WIPEOUT_30"); else SDL_SetEnvironmentVariable(env, "WIPEOUT_30", "1", true);
        if (settings.enhanced) SDL_UnsetEnvironmentVariable(env, "WIPEOUT_CLASSIC"); else SDL_SetEnvironmentVariable(env, "WIPEOUT_CLASSIC", "1", true);
#ifdef _WIN32
        std::vector<std::string> a = {own + "engine" + (later ? key : "") + ".exe"};      // the first game's engine writes its log itself
#else
        std::vector<std::string> a = {own + "wipeout" + (later ? key : "")};
#endif
        if (later) { SDL_CreateDirectory(gameSaves().c_str()); for (auto &s : {std::string("--root"), gamedata::home(settings.title, support) + "/game", std::string("--save"), gameSaves()}) a.push_back(s); }
        for (auto &s : settings.arguments()) a.push_back(s);
        if (const char *x = SDL_getenv("WIPEOUT_ARGS")) { std::string s; for (const char *c = x;; c++) if (!*c || *c == '|') { a.push_back(s); s.clear(); if (!*c) break; } else s += *c; }    // (tests)
        return a;
    }
    bool play() {
        look(); if (game || !ready()) return false; error.clear(); save(); return start();
    }
    bool start() {
        auto a = command(); bool later = settings.title != gamedata::First;
        std::vector<const char *> v; for (auto &s : a) v.push_back(s.c_str()); v.push_back(nullptr);
        SDL_PropertiesID p = SDL_CreateProperties(); SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, v.data()); SDL_IOStream *out = nullptr; bool logs = later;
#ifndef _WIN32
        logs = true;
#endif
        if (logs && (out = SDL_IOFromFile(log.c_str(), "w"))) { SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_REDIRECT); SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_POINTER, out); }
        game = SDL_CreateProcessWithProperties(p); if (!game) error = std::string("The game can’t be started: ") + SDL_GetError() + "."; SDL_DestroyProperties(p); if (out) SDL_CloseIO(out); return game;
    }
    /// True when the game has just ended.
    bool ended() { int code = 0; if (!game || !SDL_WaitProcess(game, false, &code)) return false; SDL_DestroyProcess(game); game = nullptr; look(); if (code) error = "The game stopped unexpectedly. Its log is “" + log + "”."; return true; }
};
