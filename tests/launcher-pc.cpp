// Included by launcher-pc/main.cpp (LAUNCHER_TEST): the checks of launcher.swift for Windows and Linux. usage: OUT COPIES FILES BIN
// Must run beside the engine in a copy of the program, with a home folder of its own on Linux.
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s | %s\n", __LINE__, #x, L ? L->error.c_str() : ""); fflush(stdout); _Exit(1); } } while (0)
static string out;
static void snap(const char *name) { refresh(); show(); SDL_Surface *s = SDL_CreateSurfaceFrom(can.w, can.h, SDL_PIXELFORMAT_XRGB8888, can.px.data(), can.w * 4); CHECK(s && SDL_SavePNG(s, (out + "/" + name + ".png").c_str())); SDL_DestroySurface(s); }
static void at(double x, double y, Uint32 type) { SDL_Event e = {}; e.type = type; e.common.timestamp = SDL_GetTicksNS() + SDL_MS_TO_NS(20); float d = SDL_GetWindowPixelDensity(win), a = (float)((x * can.k + can.ox) / d), b = (float)((y * can.k + can.oy) / d); if (type == SDL_EVENT_MOUSE_MOTION) { e.motion.x = a; e.motion.y = b; } else { e.button.x = a; e.button.y = b; e.button.button = 1; e.button.clicks = 1; } handle(e); }
static void click(Rect r) { double x = r.x + r.w / 2, y = r.y + r.h / 2; at(x, y, SDL_EVENT_MOUSE_MOTION); at(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN); at(x, y, SDL_EVENT_MOUSE_BUTTON_UP); }
static void drop(const string &p) { SDL_Event e = {}; e.type = SDL_EVENT_DROP_FILE; e.drop.data = p.c_str(); handle(e); }
static void add(const string &p) { Uint64 t = SDL_GetTicks(); drop(p); while (L->files == Launcher::Adding) { SDL_Delay(5); tick(); } printf("%s (%.1f s): %s\n", gamedata::leaf(p).c_str(), (double)(SDL_GetTicks() - t) / 1000, L->error.empty() ? "ok" : L->error.c_str()); fflush(stdout); }
static bool same(const string &a, const string &b) {
    SDL_IOStream *x = SDL_IOFromFile(a.c_str(), "rb"), *y = SDL_IOFromFile(b.c_str(), "rb"); bool ok = x && y && SDL_GetIOSize(x) == SDL_GetIOSize(y); vector<char> p(1 << 22), r(1 << 22);
    while (ok) { size_t n = SDL_ReadIO(x, p.data(), p.size()); if (n != SDL_ReadIO(y, r.data(), r.size()) || memcmp(p.data(), r.data(), n)) ok = false; if (!n) break; } if (x) SDL_CloseIO(x); if (y) SDL_CloseIO(y); return ok; }
static int tree(const string &a, const string &b) { int n = 0; vector<string> v; SDL_EnumerateDirectory(a.c_str(), [](void *u, const char *, const char *s) { if (*s != '.') ((vector<string> *)u)->push_back(s); return SDL_ENUM_CONTINUE; }, &v); for (auto &s : v) if (gamedata::isDirectory(a + "/" + s)) n += tree(a + "/" + s, b + "/" + s); else { CHECK(same(a + "/" + s, b + "/" + s)); n++; } return n; }
static vector<string> list(const string &d, const char *start) { vector<string> v; SDL_EnumerateDirectory(d.c_str(), [](void *u, const char *, const char *s) { ((vector<string> *)u)->push_back(s); return SDL_ENUM_CONTINUE; }, &v); std::erase_if(v, [&](auto &s) { return !s.starts_with(start); }); std::sort(v.begin(), v.end()); return v; }
static string joined() { string s; for (auto &a : L->settings.arguments()) s += a + " "; return s; }

int main(int ac, char **av) {
    for (auto n : {"SDL_VIDEO_DRIVER", "SDL_AUDIO_DRIVER"}) SDL_SetEnvironmentVariable(SDL_GetEnvironment(), n, "dummy", true);     // (Wine drops them on the way in)
    CHECK(ac == 5); out = av[1]; string copies = av[2], files = av[3], bin = av[4]; findResources(); CHECK(openWindow()); for (auto h : header) CHECK(h); screen = {0, 0, 2560, 1500};
    { Launcher l(ownFolder()); CHECK(!gamedata::isDirectory(l.saves)); SDL_CreateDirectory(l.saves.c_str()); SDL_SaveFile((l.saves + "/ratio").c_str(), "2\n", 2); }
    Launcher first_(ownFolder()); L = &first_; CHECK(L->settings.shape == 1); CHECK(!L->ready() && !L->play()); focus = first(); snap("1first");
    click(place(Choose)); CHECK(menu.of == Choose); snap("2choose"); key(SDLK_ESCAPE, false); CHECK(!menu.of);
    { SDL_Event e = {}; e.type = CHOSEN; e.user.code = 2; handle(e); CHECK(browser.open); enter(copies); snap("3browse"); size_t i = 0; while (i < browser.items.size() && browser.items[i] != "bad-notes.zip") i++; CHECK(i < browser.items.size()); browser.sel = (int)i + 1; key(SDLK_RETURN, false); while (L->files == Launcher::Adding) { SDL_Delay(5); tick(); } CHECK(!browser.open && !L->error.empty()); }
    auto bad = list(copies, "bad"), good = list(copies, "good"); CHECK(bad.size() >= 7 && good.size() >= 3);
    for (auto &b : bad) { add(copies + "/" + b); CHECK(!L->error.empty() && !L->ready()); } snap("4wrong");
    drop(copies + "/" + good[0]); SDL_Delay(60); snap("5adding"); SDL_SetAtomicInt(&L->stop, 1); while (L->files == Launcher::Adding) { SDL_Delay(5); tick(); } CHECK(!L->ready() && L->error.empty() && list(L->support, "import-").empty());     // stopped halfway
    for (auto &g : good) { for (auto f : {"/CD/WipeO.bin", "/CD/WipeO.cue"}) SDL_RemovePath((L->support + f).c_str()); L->look(); CHECK(!L->ready()); add(copies + "/" + g); CHECK(L->ready() && L->error.empty()); CHECK(tree(files, L->support + "/extracted") > 100 && (g.find("(E") != string::npos || g.find("(U") != string::npos || same(bin, L->support + "/CD/WipeO.bin"))); }     // (Redump's sound starts some samples earlier or later)
    add(copies + "/bad-notes.zip"); CHECK(L->ready() && !L->error.empty()); L->error.clear(); CHECK(list(L->support, "import-").empty());
    for (int t = 1; t < gamedata::Titles; t++) { // the later games: each copy is recognised while another game is shown
        auto v = list(copies, (string(gamedata::keys[t]) + "-").c_str()); click(place(Title1)); CHECK(L->settings.title == 1 && L->ready() == (t == 2));     // XL: the entry has 2097 already
        if (t == 1 && !v.empty()) snap("5missing2097");
        for (auto &g : v) { SDL_RemovePath((L->support + "/" + gamedata::keys[t] + "/game/D3D.EXE").c_str()); click(place(Title0)); CHECK(L->ready()); add(copies + "/" + g); CHECK(L->error.empty() && L->settings.title == t && L->ready());
            if (g.find('(') != string::npos) CHECK(L->hasMusic()); if (g == "2097-plain.iso" && !L->hasMusic()) snap("5nomusic"); } }
    click(place(Title0)); CHECK(L->ready());
    click(place(Shape0)); CHECK(L->settings.window == (Size{960, 720})); click(place(Enhanced)); CHECK(!enabled(Double)); snap("6classic"); puts(joined().c_str()); click(place(Enhanced));
    click(place(Shape2)); click(place(SizeMenu)); CHECK(menu.of == SizeMenu); snap("7sizes"); click(menuRow(2)); CHECK(L->settings.window == (Size{1600, 900})); click(place(Intro)); CHECK(!L->settings.intro);
    click(place(Full)); CHECK(!enabled(SizeMenu)); puts(joined().c_str()); click(place(Window)); snap("8ready"); { Launcher l(ownFolder()); CHECK(l.settings == L->settings && l.ready()); }
    focus = Window; key(SDLK_RIGHT, false); CHECK(L->settings.fullscreen); key(SDLK_LEFT, false); CHECK(!L->settings.fullscreen); key(SDLK_DOWN, false); CHECK(focus == Full); while (focus != Smooth) key(SDLK_TAB, false); key(SDLK_SPACE, false); CHECK(!L->settings.smooth); pad(SDL_GAMEPAD_BUTTON_SOUTH); CHECK(L->settings.smooth);
    { // the button map: its rules, then a made-up controller
        ButtonMap m(true); string standard = m.text(); puts(standard.c_str()); m.assign("b", Thrust); CHECK(m.buttons[Thrust][0] == "b" && m.buttons[Drop][0] == "a"); m.assign("lefttrigger", Fire); CHECK(m.buttons[LeftBrake] == vector<string>{"leftshoulder"} && m.buttons[Fire] == vector<string>{"lefttrigger"}); m.assign("leftshoulder", LeftBrake); CHECK(m.buttons[LeftBrake].size() == 1);
        ButtonMap n(true); n.read(m.text()); CHECK(n == m); string odd = m.text(); odd.replace(odd.find("thrust=b"), 8, "thrust=dpup"); for (auto &t : {string(), string("thrust=a"), odd, m.text() + ",fire=x"}) { n.read(t); CHECK(n == m); } m.reset(); CHECK(m.text() == standard && m.standard());
        CHECK(m.label(Thrust, 0x054c0ce6) == "Cross" && m.label(Thrust, 0x057e2009) == "B" && m.label(LeftBrake, 0) == "LB or LT");
        SDL_VirtualJoystickDesc d; SDL_INIT_INTERFACE(&d); d.type = SDL_JOYSTICK_TYPE_GAMEPAD; d.naxes = SDL_GAMEPAD_AXIS_COUNT; d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT; d.vendor_id = 0x054c; d.product_id = 0x0fff; d.name = "Test pad"; d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1; d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");      // the window is never shown
        SDL_JoystickID id = SDL_AttachVirtualJoystick(&d); CHECK(id);
        auto pump = [&] { SDL_Event e; for (int i = 0; i < 10; i++) { SDL_UpdateGamepads(); while (SDL_PollEvent(&e)) if (e.type == SDL_EVENT_GAMEPAD_ADDED || e.type == SDL_EVENT_GAMEPAD_REMOVED || ((e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION || e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) && e.gbutton.which == id)) handle(e); SDL_Delay(5); } };     // not what somebody does with a real controller meanwhile
        L->settings.controller = {0x054c0fff, "Test pad"}; SDL_Joystick *j = SDL_OpenJoystick(id); CHECK(j); for (int a : {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}) SDL_SetJoystickVirtualAxis(j, a, -32768); pump(); CHECK(!pads.empty());
        auto press = [&](SDL_GamepadButton b) { SDL_SetJoystickVirtualButton(j, b, true); pump(); SDL_SetJoystickVirtualButton(j, b, false); pump(); }; auto &b = L->settings.buttons;
        click(place(Remap)); CHECK(remap.open); snap("8buttons"); click(remapRow(0)); CHECK(remap.wait == Thrust); snap("8waiting"); press(SDL_GAMEPAD_BUTTON_DPAD_UP); CHECK(remap.wait == Thrust); SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767); pump(); SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768); pump();
        CHECK(remap.wait < 0 && b.buttons[Thrust] == vector<string>{"righttrigger"} && b.buttons[RightBrake] == vector<string>{"rightshoulder"} && L->settings.laterButtons.standard());
        remap.sel = 1; press(SDL_GAMEPAD_BUTTON_SOUTH); CHECK(remap.wait == Fire); press(SDL_GAMEPAD_BUTTON_SOUTH); CHECK(remap.wait < 0 && b.buttons[Fire] == vector<string>{"a"}); click(remapRow(1)); key(SDLK_ESCAPE, false); CHECK(remap.wait < 0 && remap.open); snap("8remapped");     // the controller works the list too
        { Launcher l(ownFolder()); CHECK(l.settings == L->settings); } string t = b.text(); click(remapRow(6)); CHECK(b.standard()); b.read(t); L->save(); click(remapRow(7)); CHECK(!remap.open);
        click(place(Title1)); click(place(Remap)); CHECK(remapRows() == 9); snap("8buttons2097"); click(remapRow(6)); press(SDL_GAMEPAD_BUTTON_BACK); CHECK(L->settings.laterButtons.buttons[Pause] == vector<string>{"back"}); click(remapRow(8)); CHECK(!remap.open); click(place(Title0));
        L->settings.controller = {-1, "Keyboard only"}; CHECK(!enabled(Remap)); L->settings.controller = {}; SDL_CloseJoystick(j); SDL_DetachVirtualJoystick(id); pump(); }
    puts(joined().c_str()); fflush(stdout); pad(SDL_GAMEPAD_BUTTON_START); CHECK(L->game); while (L->game) { SDL_Delay(50); tick(); } printf("%s\n", readText(L->log).c_str()); CHECK(L->error.empty());
    const char *later = SDL_getenv("WIPEOUT_TEST_VIDEO"), *script = SDL_getenv("WIPEOUT_TEST_SCRIPT"); auto env = SDL_GetEnvironment();
    for (int t = 1; t < gamedata::Titles; t++) if (later && gamedata::isReady((gamedata::Title)t, L->support)) {
        L->settings.release = (gamedata::Title)t; click(place(Title0)); click(place(Title1)); CHECK(L->settings.title == t); click(place(LightMenu)); CHECK(menu.of == LightMenu); click(menuRow(1)); CHECK(L->settings.light == 1); click(place(ControlMenu)); snap(t == 1 ? "9controllers" : "9xl"); key(SDLK_ESCAPE, false); puts(joined().c_str()); fflush(stdout);
        SDL_SetEnvironmentVariable(env, "SDL_VIDEO_DRIVER", later, true); SDL_SetEnvironmentVariable(env, "SDL_VIDEODRIVER", later, true); SDL_SetEnvironmentVariable(env, "WIPEOUT_ARGS", (string("--script|") + script + "xl").c_str(), true);
        CHECK(L->play()); while (L->game) { SDL_Delay(50); tick(); } printf("%s\n", readText(L->log).substr(0, 1500).c_str()); fflush(stdout); CHECK(L->error.empty());
        for (const char *n : {"a", "b"}) CHECK(SDL_RenamePath((out + "/xl-" + n + ".bmp").c_str(), (out + "/" + gamedata::keys[t] + "-" + n + ".bmp").c_str())); }
    puts("launcher ok"); fflush(stdout); _Exit(0);
}
