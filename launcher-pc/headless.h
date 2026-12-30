// Without a window, for launchers such as RecompLauncher (recomplauncher.json): launcher/Headless.swift is the Mac's.
//   --prepare [--wipeout=COPY] [--wipeout2097=COPY]   copies the user's games, unless that was done already
//   --play=wipeout | --play=wipeout2097               starts the game with the saved settings, and ends with it
//   --data=DIR                                        where everything goes; or RECOMPLAUNCHER_DATA in the environment
#pragma once
#include "game.h"
#include <cstdio>
#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace headless {
using std::string;
inline const char *const entries[2] = {"wipeout", "wipeout2097"};
enum { Failed = 1, NoCopy = 20 };       // NoCopy is explained in recomplauncher.json
inline int say(const string &s, int code) { printf("%s\n", s.c_str()); fflush(stdout); return code; }
inline void progress(double x, const string &s) { say("progress " + std::to_string(x).substr(0, 4) + " " + s, 0); }

/// setup.txt says which copy each game was set up from: "wipeout=size time path". A line goes before its copy is replaced, and comes back when that is done.
struct Done {
    string file, line[2];
    explicit Done(const string &support) : file(support + "/setup.txt") {
        string l; for (char c : readText(file) + "\n") if (c != '\n') l += c; else { for (int i = 0; i < 2; i++) if (string k = string(entries[i]) + "="; l.starts_with(k)) line[i] = l.substr(k.size()); l.clear(); } }
    bool write() const { string t; for (int i = 0; i < 2; i++) if (!line[i].empty()) t += string(entries[i]) + "=" + line[i] + "\n"; return SDL_SaveFile(file.c_str(), t.data(), t.size()); }
    static string of(const string &copy) { SDL_PathInfo i = {}; SDL_GetPathInfo(copy.c_str(), &i); return std::to_string(i.size) + " " + std::to_string(i.modify_time) + " " + copy; }
};
inline bool show(Launcher &l, int entry) { l.settings.title = entry ? l.settings.release : gamedata::First; l.look(); return l.ready(); }

inline int prepare(Launcher &l, const string copies[2]) {
    Done done(l.support); bool any = false, worked = false; progress(0, "Checking your copy");
    for (int e = 0; e < 2; e++) {
        bool there = show(l, e); any |= there; if (copies[e].empty() || (there && done.line[e] == Done::of(copies[e]))) continue;
        done.line[e].clear(); if (!done.write()) return say("The folder “" + l.support + "” can’t be written: " + SDL_GetError() + ".", Failed);
        int last = 0;
        try { l.settings.title = gamedata::add(copies[e], l.support, [&](double x) { if (int n = (int)(x * 98) + 1; n > last) progress((last = n) / 100., "Copying the game"); return true; }, e ? gamedata::XL : gamedata::First); }
        catch (DiskError &x) { return say(x.what(), Failed); }
        catch (std::exception &x) { return say(string("wrong-input ") + entries[e] + " " + x.what(), Failed); }
        if (e) l.settings.release = l.settings.title;
        l.save(); done.line[e] = Done::of(copies[e]); any = worked = true; }
    if (!any) return say("Choose your copy of the game: the CD image (.cue with its .bin), or the folder where it is installed.", Failed);
    if (!done.write() || !l.error.empty()) return say(l.error.empty() ? "The folder “" + l.support + "” can’t be written." : l.error, Failed);
    progress(1, worked ? "Ready" : "Already built"); return 0;
}

inline int play(Launcher &l, int entry) {
    if (!show(l, entry)) return say("There is no complete copy of " + string(entry ? gamedata::both : gamedata::titles[0]) + " in “" + l.support + "”.", NoCopy);
    if (const char *m = SDL_getenv("RECOMPLAUNCHER_MODE"); m && !SDL_strcmp(m, "bigpicture")) l.settings.fullscreen = true;       // this time only
#ifdef _WIN32
    if (!l.start()) return say(l.error, Failed);
    int code = 0; SDL_WaitProcess(l.game, true, &code); return code;
#else       // the engine takes this program's place, so that whoever started it sees the game's end and can close it
    auto a = l.command(); std::vector<char *> v; for (auto &s : a) v.push_back(s.data()); v.push_back(nullptr);
    if (int f = open(l.log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644); f >= 0) { dup2(f, 2); close(f); }
    char **env = SDL_GetEnvironmentVariables(SDL_GetEnvironment()); execve(v[0], v.data(), env); return say("The game can’t be started.", Failed);
#endif
}

/// False: nothing of this was asked, show the window.
inline bool run(int ac, char **av, const string &own, int &code) {
    string copies[2], data, game; bool prepares = false, plays = false;
    for (int i = 1; i < ac; i++) { string a = av[i]; auto is = [&](const string &k, string &v) { if (!a.starts_with(k + "=")) return false; v = a.substr(k.size() + 1); return true; };
        if (a == "--prepare") prepares = true; else if (is("--play", game)) plays = true; else if (!is("--data", data) && !is("--wipeout", copies[0]) && !is("--wipeout2097", copies[1]) && a.starts_with("--")) { code = say("What is " + a + "?", Failed); return true; } }
    if (!data.empty()) SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "RECOMPLAUNCHER_DATA", data.c_str(), true);      // (the engines read it too)
    if (!prepares && !plays) return false;
    int entry = game == entries[1]; if (plays && !entry && game != entries[0]) { code = say("--play=wipeout or --play=wipeout2097", Failed); return true; }
    Launcher l(own); code = prepares ? prepare(l, copies) : play(l, entry); return true;
}
}
