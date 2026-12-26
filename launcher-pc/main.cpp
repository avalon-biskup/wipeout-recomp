// The Windows and Linux launcher: the look, choices and texts of the Mac's (launcher/), drawn by itself in an SDL window.
#include "draw.h"
#include "game.h"
#include <SDL3/SDL_main.h>
#include <cstdio>
#include <cstring>
#ifndef _WIN32
#include "x11_errors.h"
#endif
using std::string, std::vector, std::min, std::max;

constexpr int W = 740, H = 752, HEAD = 416, ROWS = 14;
enum Id { None, Title0, Title1, Title2, Title3, Window, Full, Shape0, Shape1, Shape2, SizeMenu, ControlMenu, Intro, Enhanced, Double, Smooth, Sharp, Soft, LightMenu, Choose, Saves, Play, Count };
constexpr Color back{18, 8, 33}, accent{230, 36, 31}, soft{52, 38, 72}, line{88, 72, 112}, white{243, 240, 248}, grey{176, 167, 192}, warm{255, 153, 128}, faint{120, 108, 138};
static Launcher *L; static SDL_Window *win; static SDL_Renderer *ren; static SDL_Texture *tex; static SDL_Surface *header[gamedata::Titles]; static Canvas can; static string resources; static Uint32 CHOSEN;
static int focus = Play, pressed, hover; static bool keys, dirty = true; static vector<SDL_Gamepad *> pads;
static struct { int of = 0, on = -1; } menu;     // the open list: which button's
static struct { bool open = false; string here; vector<string> items; size_t folders = 0; int sel = 0, top = 0; } browser;      // for desktops without a file dialog

static bool isSwitch(int id) { return id == Intro || (id >= Enhanced && id <= Soft); }
static bool isMenu(int id) { return id == SizeMenu || id == ControlMenu || id == LightMenu; }
static bool visible(int id) { if (id == Title3) return L->rage; if (id >= Enhanced && id <= LightMenu && (id <= Smooth) != (L->settings.title == gamedata::First)) return false; return id == Saves || id == Play ? L->ready() : id != Choose || L->files != Launcher::Adding; }
static bool enabled(int id) { return id && visible(id) && !(id <= Title3 && L->files == Launcher::Adding) && !(id == SizeMenu && L->settings.fullscreen) && !(id >= Shape0 && id <= Shape2 && L->settings.title == gamedata::ATI) && !(id == Double && !L->settings.enhanced); }
static int first() { return L->ready() ? Play : Choose; }
static double rowY(int n) { return 504 + n * 34; }
static Rect place(int id) {
    switch (id) {
    case Title0: case Title1: case Title2: case Title3: return {(L->rage ? 143 : 200) + (id - Title0) * 114., 426, 112, 29};
    case Window: return {182, rowY(0), 84, 27}; case Full: return {268, rowY(0), 84, 27};
    case Shape0: case Shape1: case Shape2: return {182 + (id - Shape0) * 57.33, rowY(1), 55.33, 27};
    case SizeMenu: return {182, rowY(2), 170, 27}; case ControlMenu: return {182, rowY(3), 170, 27}; case Intro: return {307, rowY(4), 45, 27};
    case Enhanced: case Sharp: return {671, rowY(0), 45, 27}; case Double: case Soft: return {671, rowY(1), 45, 27}; case LightMenu: return {596, rowY(2), 120, 27}; case Smooth: return {671, rowY(2), 45, 27};
    case Saves: return {W - 24 - 212, 694, 100, 34}; case Play: return {W - 24 - 104, 694, 104, 34};
    default: return L->ready() ? Rect{W - 24 - 358, 694, 138, 34} : Rect{W - 24 - 180, 694, 180, 34}; }
}
/// The models of controller to choose from; the chosen one stays in the list while it is off.
static vector<Controller> controllers() {
    vector<Controller> v = {{}}; auto has = [&](int id) { return std::any_of(v.begin(), v.end(), [&](auto &c) { return c.id == id; }); };
    for (auto g : pads) if (int id = (int)((Uint32)SDL_GetGamepadVendor(g) << 16 | SDL_GetGamepadProduct(g)); id && !has(id)) { const char *n = SDL_GetGamepadName(g); v.push_back({id, n ? n : "Controller"}); }
    auto c = L->settings.controller; if (c.id > 0 && !has(c.id)) { c.name += " (off)"; v.push_back(c); } v.push_back({-1, "Keyboard only"}); return v; }
static string controllerName() { for (auto &c : controllers()) if (c.id == L->settings.controller.id) return c.name; return L->settings.controller.name; }
static vector<string> menuItems() { vector<string> v; if (menu.of == Choose) return {"CD image or .zip…", "Installed folder…"}; if (menu.of == LightMenu) { for (auto &l : lights) v.push_back(l.second); return v; } if (menu.of == ControlMenu) { for (auto &c : controllers()) v.push_back(c.name); return v; } for (auto s : L->settings.choices()) v.push_back(s.label()); return v; }
static Rect menuRow(int i) { int n = (int)menuItems().size(); Rect p = place(menu.of); return {p.x + 4, p.y - 6 - (n - i) * 26., max(p.w - 8, menu.of == ControlMenu ? 290. : menu.of == LightMenu ? 112. : 150.), 26}; }
static Rect browseRow(int i) { return {60, 146. + i * 28, W - 120, 28}; }
static const Rect cancelBox{W - 60 - 236, 600, 100, 34}, chooseBox{W - 60 - 126, 600, 126, 34};

static void button(Rect r, const string &t, bool on, bool off, bool down, bool over, bool ring, double size, int font) {
    Color f = on ? accent : soft; if (off) f = {32, 21, 48}; else if (down) f = f.times(.8f); else if (over) f = f.times(1.15f);
    can.box(r, 6, f); if (!on && !off) can.box(r, 6, line, 1); can.text(t, {r.x + 4, r.y, r.w - 8, r.h}, size, off ? faint : white, font, true); if (ring) can.box(r.in(1.5), 5, white, 1.5);
}
static void footer() {
    double right = L->ready() ? 358 : L->files == Launcher::Adding ? 0 : 180, w = W - 48 - right - 16;
    if (L->files == Launcher::Adding) {
        int p = SDL_GetAtomicInt(&L->permille); can.text("Copying the game from “" + L->adding + "”… " + std::to_string(p / 10) + "%", {24, 690, w, 20}, 13.5, white);
        can.box({24, 718, W - 48, 6}, 3, soft); if (p) can.box({24, 718, max(6., (W - 48) * p / 1000.), 6}, 3, accent);
    } else if (!L->error.empty()) can.wrapped(L->error, {24, 680, w, 64}, 12, warm);
    else if (L->ready()) { if (L->hasMusic()) can.text("Ready to play", {24, 701, w, 20}, 13.5, white); else can.wrapped("Ready to play, without music: only a CD image with a .cue has it.", {24, 694, w, 34}, 12.5, white); }
    else { can.text(string(gamedata::titles[L->settings.title]) + " needs your copy of the game", {24, 680, w, 20}, 13.5, white, Bold); can.wrapped(string(L->settings.title == gamedata::First ? "The CD image (.cue and .bin), a .zip of it such as eXoDOS or Redump," : "The CD image (.cue and .bin, or .iso), a .zip of it such as Redump,") + " or the folder where it is installed. Choose it, or drop it here. This is only asked once.", {24, 700, w, 46}, 11.5, grey); }
}
static void paint() {
    const Settings &s = L->settings; static vector<Uint32> empty; static int ew, eh, et;     // the picture takes the longest: kept until the size changes
    if (ew != can.w || eh != can.h || et != s.title) { can.box({-can.ox / can.k, -can.oy / can.k, can.w / can.k, can.h / can.k}, 0, back); if (header[s.title]) can.picture(header[s.title], {0, 0, W, HEAD}, back, 70); empty = can.px; ew = can.w; eh = can.h; et = s.title; } else can.px = empty;
    can.text("Display", {24, 472, 300, 24}, 17, white, Bold); can.text("Graphics", {388, 472, 300, 24}, 17, white, Bold);
    const char *left[] = {"Mode", "Picture shape", "Window size", "Controller", "Play the intro film"}, *right[2][3] = {{"Enhanced 3D", "Double resolution", "60 frames a second"}, {"High resolution", "Smooth textures", "Brightness"}}; bool later = s.title != gamedata::First;
    for (int i = 0; i < 5; i++) can.text(left[i], {24, rowY(i), 156, 27}, 13.5, i == 2 && s.fullscreen ? faint : white); for (int i = 0; i < 3; i++) can.text(right[later][i], {388, rowY(i), 200, 27}, 13.5, i == 1 && !later && !s.enhanced ? faint : white);
    can.wrapped(s.note(), {388, rowY(3) + 2, 328, 34}, 12, grey); footer(); bool free = !menu.of && !browser.open;
    for (int id = 1; id < Count; id++) if (visible(id)) {
        Rect r = place(id); bool ring = keys && focus == id && free, off = !enabled(id), over = hover == id && free, down = pressed == id && over;
        if (isSwitch(id)) {
            bool on = id == Intro ? s.intro : id == Enhanced ? s.enhanced : id == Double ? s.doubled && s.enhanced : id == Smooth ? s.smooth : id == Sharp ? s.sharp : s.soft; Rect q{r.x + 3, r.y + 2.5, 42, 22}; Color f = off ? Color{32, 21, 48} : on ? accent : soft; if (over) f = f.times(1.15f);
            can.box(q, 11, f); if (!on) can.box(q, 11, line, 1); can.box({on ? q.x + 23 : q.x + 3, q.y + 3, 16, 16}, 8, off ? faint : white); if (ring) can.box(q.in(-3), 14, white, 1.5); continue; }
        if (isMenu(id)) { button(r, "", false, off, down, over || menu.of == id, ring, 12.5, Normal); Color ink = off ? faint : white; can.text(id == SizeMenu ? s.window.label() : id == LightMenu ? lights[s.light].second : controllerName(), {r.x + 12, r.y, r.w - 36, r.h}, 12.5, ink); double cx = r.x + r.w - 15, cy = r.y + r.h / 2; can.stroke(cx - 4, cy - 2, cx, cy + 2, 1.5, ink); can.stroke(cx, cy + 2, cx + 4, cy - 2, 1.5, ink); continue; }
        bool on = id <= Title3 ? s.title == id - Title0 : id == Window ? !s.fullscreen : id == Full ? s.fullscreen : id >= Shape0 && id <= Shape2 ? (s.title == gamedata::ATI ? 0 : s.shape) == id - Shape0 : id == Play || (id == Choose && !L->ready());
        string t = id <= Title3 ? gamedata::titles[id - Title0] : id == Window ? "Window" : id == Full ? "Full screen" : id >= Shape0 && id <= Shape2 ? shapes[id - Shape0] : id == Play ? "Play" : id == Saves ? "Show Saves" : L->ready() ? "Change Data…" : "Choose Game Data…";
        button(r, t, on, off, down, over, ring, id >= Choose ? 13.5 : 12.5, id == Play ? Bold : Normal);
    }
    if (menu.of) { auto v = menuItems(); Rect a = menuRow(0), m{a.x - 4, a.y - 4, a.w + 8, a.h * (double)v.size() + 8}; can.box(m, 7, soft); can.box(m, 7, line, 1); double pad = isMenu(menu.of) ? 24 : 12; string now = menu.of == SizeMenu ? s.window.label() : menu.of == LightMenu ? lights[s.light].second : menu.of == ControlMenu ? controllerName() : "";
        for (int i = 0; i < (int)v.size(); i++) { Rect r = menuRow(i); if (i == menu.on) can.box(r, 5, accent); can.text(v[(size_t)i], {r.x + pad, r.y, r.w - pad, r.h}, 12.5, white); if (v[(size_t)i] == now) can.box({r.x + 9, r.y + 10, 6, 6}, 3, white); } }
    if (browser.open) {
        can.box({-can.ox / can.k, -can.oy / can.k, can.w / can.k, can.h / can.k}, 0, {0, 0, 0, 150}); can.box({40, 60, W - 80, 594}, 10, back); can.box({40, 60, W - 80, 594}, 10, line, 1);
        can.text("Choose your copy of Wipeout: a .cue, a .zip, or the folder", {60, 74, W - 120, 26}, 15, white, Bold); can.text(browser.here, {60, 104, W - 120, 22}, 12.5, grey);
        for (int i = 0; i < ROWS && browser.top + i <= (int)browser.items.size(); i++) { int n = browser.top + i; Rect r = browseRow(i); if (n == browser.sel) can.box({r.x - 6, r.y, r.w + 12, r.h}, 5, accent); can.text(n ? browser.items[(size_t)n - 1] + ((size_t)n <= browser.folders ? "/" : "") : string("‹  Up one folder"), {r.x + 4, r.y, r.w - 8, r.h}, 13.5, white); }
        double all = (double)browser.items.size() + 1; if (all > ROWS) can.box({W - 50, 146 + ROWS * 28. * browser.top / all, 4, ROWS * 28. * ROWS / all}, 2, line);
        button(cancelBox, "Cancel", false, false, false, false, false, 13.5, Normal); button(chooseBox, "Choose", true, false, false, false, false, 13.5, Bold); }
}
static void show() {
    int w = 0, h = 0; SDL_GetWindowSizeInPixels(win, &w, &h); if (w < 16 || h < 16) return; double k = min(w / (double)W, h / (double)H); can.size(w, h, k, floor((w - W * k) / 2), floor((h - H * k) / 2)); paint();
    if (tex && (tex->w != w || tex->h != h)) { SDL_DestroyTexture(tex); tex = nullptr; } if (!tex) tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    SDL_UpdateTexture(tex, nullptr, can.px.data(), w * 4); SDL_RenderClear(ren); SDL_RenderTexture(ren, tex, nullptr, nullptr); SDL_RenderPresent(ren); dirty = false;
}
static void refresh() { dirty = true; if (!enabled(focus)) focus = first(); }

static bool wanted(const string &n) { string e = gamedata::extension(n); return e == "cue" || e == "zip" || e == "bin" || e == "img" || e == "iso"; }
static void enter(const string &folder) {
    browser.here = folder; browser.items.clear(); browser.sel = browser.top = 0; vector<string> v; SDL_EnumerateDirectory(folder.c_str(), [](void *u, const char *, const char *n) { if (*n != '.') ((vector<string> *)u)->push_back(n); return SDL_ENUM_CONTINUE; }, &v);
    std::sort(v.begin(), v.end(), [](auto &a, auto &b) { return SDL_strcasecmp(a.c_str(), b.c_str()) < 0; }); vector<string> files; for (auto &n : v) if (gamedata::isDirectory(folder + "/" + n)) browser.items.push_back(n); else if (wanted(n)) files.push_back(n);
    browser.folders = browser.items.size(); browser.items.insert(browser.items.end(), files.begin(), files.end()); dirty = true;
}
static string selected() { string h = browser.here == "/" ? "" : browser.here; return browser.sel ? h + "/" + browser.items[(size_t)browser.sel - 1] : browser.here; }
static void acceptRow() { browser.open = false; L->use(selected()); refresh(); }
static void openRow() { if (!browser.sel) { size_t s = browser.here.rfind('/'); if (s != string::npos) enter(s ? browser.here.substr(0, s) : "/"); } else if ((size_t)browser.sel <= browser.folders) enter(selected()); else acceptRow(); }
static void SDLCALL chosen(void *, const char *const *list, int) { // may come on another thread
    SDL_Event e = {}; e.type = CHOSEN; e.user.code = !list ? 2 : *list ? 1 : 0; if (!list) SDL_Log("file dialog: %s", SDL_GetError()); if (list && *list) e.user.data1 = SDL_strdup(*list); SDL_PushEvent(&e); }
static void choose(bool folder) {
    static const SDL_DialogFileFilter filter[] = {{"CD image or .zip", "cue;zip;bin;img;iso"}, {"All files", "*"}};
    if (folder) SDL_ShowOpenFolderDialog(chosen, nullptr, win, nullptr, false); else SDL_ShowOpenFileDialog(chosen, nullptr, win, filter, 2, nullptr, false);
}
static string url(const string &p) { string o = p[0] == '/' ? "file://" : "file:///"; for (unsigned char c : p) if (c == '\\') o += '/'; else if (c < 128 && (SDL_isalnum(c) || strchr("/-_.~:", c))) o += (char)c; else { char t[4]; SDL_snprintf(t, 4, "%%%02X", c); o += t; } return o; }

static void openMenu(int of) { menu.of = of; menu.on = 0; if (of == SizeMenu) { auto c = L->settings.choices(); menu.on = (int)(std::find(c.begin(), c.end(), L->settings.window) - c.begin()); } if (of == LightMenu) menu.on = L->settings.light; if (of == ControlMenu) { auto c = controllers(); while (menu.on + 1 < (int)c.size() && c[(size_t)menu.on].id != L->settings.controller.id) menu.on++; } refresh(); }
static void pick(int i) { int of = menu.of; menu.of = 0; auto c = L->settings.choices(); if (of == Choose) choose(i == 1); else if (of == LightMenu) { L->settings.light = std::clamp(i, 0, 2); L->save(); } else if (of == ControlMenu) { auto v = controllers(); if (i >= 0 && i < (int)v.size() && v[(size_t)i].id != L->settings.controller.id) { L->settings.controller = v[(size_t)i]; L->save(); } } else if (i >= 0 && i < (int)c.size()) { L->settings.window = c[(size_t)i]; L->save(); } refresh(); }
static void command(int id) {
    Settings &s = L->settings; if (L->game || !enabled(id)) return;
    switch (id) {
    case Title0: case Title1: case Title2: case Title3: s.title = (gamedata::Title)(id - Title0); L->error.clear(); L->look(); break;
    case Window: case Full: s.fullscreen = id == Full; break;
    case Shape0: case Shape1: case Shape2: s.reshape(id - Shape0); break;
    case Intro: s.intro = !s.intro; break; case Enhanced: s.enhanced = !s.enhanced; break; case Double: s.doubled = !s.doubled; break; case Smooth: s.smooth = !s.smooth; break; case Sharp: s.sharp = !s.sharp; break; case Soft: s.soft = !s.soft; break;
    case SizeMenu: case ControlMenu: case LightMenu: case Choose: openMenu(id); return;
    case Saves: { string f = L->gameSaves(); SDL_CreateDirectory(f.c_str()); if (!SDL_OpenURL(url(f).c_str())) L->error = "The saves are in “" + f + "”."; } refresh(); return;
    case Play: if (L->play()) SDL_HideWindow(win); refresh(); return; }
    L->save(); refresh();
}
static int group(int id) { return id <= Title3 ? 4 : id <= Full ? 1 : id <= Shape2 ? 2 : id >= Choose ? 3 : 10 + id; }
static void key(SDL_Keycode k, bool shift) {
    dirty = true; bool go = k == SDLK_RETURN || k == SDLK_KP_ENTER, act = go || k == SDLK_SPACE; int step = k == SDLK_DOWN || k == SDLK_RIGHT ? 1 : k == SDLK_UP || k == SDLK_LEFT ? -1 : 0;
    if (browser.open) {
        int n = (int)browser.items.size(); if (k == SDLK_ESCAPE) browser.open = false; else if (k == SDLK_BACKSPACE || k == SDLK_LEFT) { browser.sel = 0; openRow(); } else if (k == SDLK_RIGHT) { if ((size_t)browser.sel <= browser.folders) openRow(); }
        else if (step) browser.sel = std::clamp(browser.sel + step, 0, n); else if (k == SDLK_PAGEDOWN || k == SDLK_PAGEUP) browser.sel = std::clamp(browser.sel + (k == SDLK_PAGEDOWN ? ROWS : -ROWS), 0, n); else if (go) { acceptRow(); return; }
        browser.top = std::clamp(browser.top, max(0, browser.sel - ROWS + 1), browser.sel); return; }
    if (menu.of) { int n = (int)menuItems().size(); if (k == SDLK_ESCAPE || k == SDLK_TAB) menu.of = 0; else if (step) menu.on = (menu.on + step + n) % n; else if (act) pick(menu.on); return; }
    keys = true; if (k == SDLK_TAB || k == SDLK_UP || k == SDLK_DOWN) { int d = shift || k == SDLK_UP ? -1 : 1; do focus = (focus - 1 + d + Count - 1) % (Count - 1) + 1; while (!enabled(focus)); }
    else if (step) { int n = focus + step; if (n > 0 && n < Count && group(n) == group(focus) && enabled(n)) { focus = n; if (n <= Shape2) command(n); } }
    else if (k == SDLK_SPACE) command(focus); else if (go) command(focus >= Choose || isMenu(focus) ? focus : first());
}
static void pad(Uint8 b) {
    switch (b) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: key(SDLK_UP, false); break; case SDL_GAMEPAD_BUTTON_DPAD_DOWN: key(SDLK_DOWN, false); break; case SDL_GAMEPAD_BUTTON_DPAD_LEFT: key(SDLK_LEFT, false); break; case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: key(SDLK_RIGHT, false); break;
    case SDL_GAMEPAD_BUTTON_SOUTH: key(browser.open ? SDLK_RETURN : SDLK_SPACE, false); break; case SDL_GAMEPAD_BUTTON_EAST: key(SDLK_ESCAPE, false); break;
    case SDL_GAMEPAD_BUTTON_START: if (!menu.of && !browser.open) command(first()); break; }
}
static void mouse(const SDL_Event &e) {
    double d = SDL_GetWindowPixelDensity(win), x, y; auto at = [&](float a, float b) { x = (a * d - can.ox) / can.k; y = (b * d - can.oy) / can.k; };
    if (e.type == SDL_EVENT_MOUSE_WHEEL) { if (browser.open) { browser.top = std::clamp(browser.top - (int)lroundf(e.wheel.y * 3), 0, max(0, (int)browser.items.size() + 1 - ROWS)); dirty = true; } return; }
    if (e.type == SDL_EVENT_MOUSE_MOTION) at(e.motion.x, e.motion.y); else at(e.button.x, e.button.y); bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == 1, up = e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == 1;
    if (browser.open) { if (down) { dirty = true; if (cancelBox.has(x, y)) browser.open = false; else if (chooseBox.has(x, y)) acceptRow(); else for (int i = 0; i < ROWS && browser.top + i <= (int)browser.items.size(); i++) if (browseRow(i).has(x, y)) { browser.sel = browser.top + i; if (!browser.sel || e.button.clicks > 1) openRow(); break; } } return; }
    if (menu.of) { int on = -1; for (int i = 0; i < (int)menuItems().size(); i++) if (menuRow(i).has(x, y)) on = i; if (on >= 0 && on != menu.on) { menu.on = on; dirty = true; } if (down) { if (on >= 0) pick(on); else { menu.of = 0; dirty = true; } } return; }
    int on = 0; for (int id = 1; id < Count; id++) if (enabled(id) && place(id).has(x, y)) on = id; if (on != hover) { hover = on; dirty = true; }
    if (down) { pressed = on; if (on) focus = on; keys = false; dirty = true; } if (up) { int p = pressed; pressed = 0; dirty = true; if (p && p == on) command(p); }
}
static bool handle(const SDL_Event &e) {
    if (e.type == CHOSEN) { if (e.user.code == 1) L->use((const char *)e.user.data1); else if (e.user.code == 2) { const char *h = SDL_GetUserFolder(SDL_FOLDER_HOME); string p = h ? h : "/"; while (p.size() > 1 && p.back() == '/') p.pop_back(); browser.open = true; enter(p); } SDL_free(e.user.data1); refresh(); return true; }
    if (e.type == SDL_EVENT_QUIT) return false;
    if (e.type == SDL_EVENT_GAMEPAD_ADDED) { if (auto g = SDL_OpenGamepad(e.gdevice.which)) pads.push_back(g); if (menu.of == ControlMenu) menu.of = 0; dirty = true; return true; }
    if (e.type == SDL_EVENT_GAMEPAD_REMOVED) { for (auto i = pads.begin(); i != pads.end(); i++) if (SDL_GetGamepadID(*i) == e.gdevice.which) { SDL_CloseGamepad(*i); pads.erase(i); break; } if (menu.of == ControlMenu) menu.of = 0; dirty = true; return true; }
    if (L->game) return true;      // the window is hidden
    switch (e.type) {
    case SDL_EVENT_KEY_DOWN: key(e.key.key, e.key.mod & SDL_KMOD_SHIFT); break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: pad(e.gbutton.button); break;
    case SDL_EVENT_MOUSE_MOTION: case SDL_EVENT_MOUSE_WHEEL: mouse(e); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: { // on X11 SDL can report a quick click twice (once for each of X's two pointer devices): the second comes as soon as the first is dealt with
        static Uint64 done; if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.timestamp < done + SDL_MS_TO_NS(10)) break; mouse(e); done = SDL_GetTicksNS(); break; }
    case SDL_EVENT_DROP_FILE: menu.of = 0; browser.open = false; L->use(e.drop.data); refresh(); break;
    case SDL_EVENT_WINDOW_EXPOSED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: case SDL_EVENT_WINDOW_SHOWN: case SDL_EVENT_RENDER_TARGETS_RESET: dirty = true; break; }
    return true;
}
/// What the import and the game have done meanwhile. The window comes back after the game.
static void tick() { if (L->files == Launcher::Adding) dirty = true; if (L->added()) refresh(); if (L->ended()) { SDL_ShowWindow(win); SDL_RaiseWindow(win); refresh(); } }

#ifndef _WIN32
/// GNOME leaves title bars to the programs. Without the library that draws them (part of Ubuntu's desktop) the window goes through XWayland, where GNOME draws them.
static void titleBars() {
    auto env = [](const char *n) { const char *v = SDL_getenv(n); return string(v ? v : ""); }; if (!env("SDL_VIDEO_DRIVER").empty() || !env("SDL_VIDEODRIVER").empty() || env("WAYLAND_DISPLAY").empty() || env("DISPLAY").empty() || env("XDG_CURRENT_DESKTOP").find("GNOME") == string::npos) return;
    void *d = dlopen("libdecor-0.so.0", RTLD_LAZY); if (d) dlclose(d); bool plug = false; for (const char *p : {"/usr/lib/x86_64-linux-gnu/libdecor/plugins-1", "/usr/lib64/libdecor/plugins-1", "/usr/lib/libdecor/plugins-1"}) plug |= SDL_GetPathInfo(p, nullptr);
    if (!d || !plug) SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "SDL_VIDEO_DRIVER", "x11", true);
}
#endif
static bool fail(const string &why) { fprintf(stderr, "Wipeout: %s\n", why.c_str());
#ifndef LAUNCHER_TEST
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Wipeout", why.c_str(), nullptr);
#endif
    return false; }
static bool openWindow() {
#ifndef _WIN32
    titleBars();
#endif
    SDL_SetAppMetadata("Wipeout", "1.0", "wipeout"); SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1"); SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1"); if (!SDL_Init(SDL_INIT_VIDEO)) return fail(string("no display (") + SDL_GetError() + ")"); SDL_InitSubSystem(SDL_INIT_GAMEPAD); CHOSEN = SDL_RegisterEvents(1);
#ifndef _WIN32
    x11_errors();
#endif
    if (!can.fonts[0].load(resources + "Roboto-Regular.ttf") || !can.fonts[1].load(resources + "Roboto-Bold.ttf")) return fail("Files of the launcher are missing. Unpack the whole folder, then start Wipeout from there.");
    const char *h[] = {"header.png", "header-2097.png", "header-xl.png", "header.png"}; for (int i = 0; i < gamedata::Titles; i++) if (SDL_Surface *p = SDL_LoadPNG((resources + h[i]).c_str())) { header[i] = SDL_ConvertSurface(p, SDL_PIXELFORMAT_RGB24); SDL_DestroySurface(p); }
    SDL_DisplayID d = SDL_GetPrimaryDisplay(); double k = max(1.f, SDL_GetDisplayContentScale(d)); SDL_Rect u; if (SDL_GetDisplayUsableBounds(d, &u) && u.h > 300) { screen = u; k = min(k, min((u.h - 48) / (double)H, u.w / (double)W)); }    // less on a display too low for the whole window
    win = SDL_CreateWindow("Wipeout", (int)lround(W * k), (int)lround(H * k), SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN); if (win) ren = SDL_CreateRenderer(win, nullptr); if (win && !ren) ren = SDL_CreateRenderer(win, "software"); if (!ren) return fail(string("no window (") + SDL_GetError() + ")");
    if (SDL_Surface *i = SDL_LoadPNG((resources + "icon.png").c_str())) { SDL_SetWindowIcon(win, i); SDL_DestroySurface(i); } return true;
}
static string ownFolder() { const char *b = SDL_GetBasePath(); return b ? b : "./"; }
static void findResources() { resources = ownFolder() + "launcher/"; if (!gamedata::isDirectory(resources)) resources = ownFolder() + "../share/wipeout/launcher/"; }

#ifdef LAUNCHER_TEST
#include "../tests/launcher-pc.cpp"
#else
int main(int ac, char **av) {
    findResources(); if (!openWindow()) return 1; Launcher launcher(ownFolder()); L = &launcher; if (ac > 1) L->use(av[1]);     // dropped on the program itself
    focus = first(); show(); SDL_ShowWindow(win); SDL_Event e;
    for (;;) { if (SDL_WaitEventTimeout(&e, L->game || L->files == Launcher::Adding ? 100 : 1000)) do if (!handle(e)) return 0; while (SDL_PollEvent(&e)); tick(); if (dirty && !L->game) show(); }
}
#endif
