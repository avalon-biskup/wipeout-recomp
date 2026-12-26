// The window: 3D view, map, heights, and the panel on the right.
#include "document.h"
#include "drive.h"
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "imgui/imgui_impl_opengl3.h"
#include "imgui/imgui_impl_sdl3.h"
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#include <algorithm>
#include <cstring>
#include <mutex>
#include <set>
#include <sstream>
#include <utility>

static Editor ed; static TestDrive drive; static SDL_Window *window; static float S = 1;     // S: interface scale
static const char *const pilots[] = {"John Dekka - AG Systems", "Daniel Chang - AG Systems", "Arial Tetsuo - Auricom", "Anastasia Cherovoski - Auricom", "Kel Solaar - Qirex", "Arian Tetsuo - Qirex", "Sofia de la Rente - Feisar", "Paul Jackson - Feisar"};
static struct { int pilot = 0; bool rivals = true, wide = true; } options;
static const ImU32 gold = IM_COL32(255, 204, 26, 255), cyan = IM_COL32(64, 204, 255, 255), white = IM_COL32_WHITE, red = IM_COL32(255, 69, 58, 255), orange = IM_COL32(255, 159, 10, 255), green = IM_COL32(48, 209, 88, 255);
static ImVec4 v4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
static ImU32 fade(ImU32 c, float a) { return (c & ~IM_COL32_A_MASK) | ImU32(a*255) << IM_COL32_A_SHIFT; }

// --- questions and files

struct Ask { std::string title, text; std::vector<std::pair<std::string, std::function<void()>>> buttons; }; static std::vector<Ask> asks;
static void tell(const std::string &title, const std::string &text) { asks.push_back({title, text, {{"OK", nullptr}}}); }
static bool quitting; static std::function<void()> afterSave; static std::string typedPath; static int typing;    // typing: 1 open, 2 save, when the system has no file dialog
struct Picked { bool save, failed; std::string path; }; static std::mutex pickedLock; static std::vector<Picked> picked;
static const char *const SUFFIX = ".wipetrack";

static bool saveTo(const std::string &p) { try { auto s = ed.doc.json(); save(p, Bytes(s.begin(), s.end())); ed.saved(p); } catch (std::exception &e) { tell("The track was not saved", e.what()); return false; } if (auto f = std::exchange(afterSave, nullptr)) f(); return true; }
static void openFile(const std::string &p, bool example = false) { try { auto d = TrackDoc::parse(load(p)); if (d.points.empty()) throw Error("This track is empty."); ed.open(d, example ? "" : p, false); } catch (std::exception &e) { tell("The track cannot be opened", e.what()); } }
static void dialog(bool save) {
    static const SDL_DialogFileFilter filter[] = {{"Wipeout tracks", "wipetrack"}, {"All files", "*"}}; static std::string where; where = ed.path;
    if (where.empty()) { const char *d = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS); if (!d) d = SDL_GetUserFolder(SDL_FOLDER_HOME); where = d ? d : ""; if (save) where += "My Track.wipetrack"; }
    auto done = [](void *kind, const char *const *files, int) { std::lock_guard l(pickedLock); bool s = kind != nullptr; if (!files) picked.push_back({s, true, SDL_GetError()}); else picked.push_back({s, false, files[0] ? files[0] : ""}); };     // may be called from another thread
    if (save) SDL_ShowSaveFileDialog(done, (void *)1, window, filter, 2, where.c_str()); else SDL_ShowOpenFileDialog(done, nullptr, window, filter, 2, where.empty() ? nullptr : where.c_str(), false);
}
static void saveChosen(std::string p) {
    size_t n = strlen(SUFFIX); if (p.size() >= n && !SDL_strcasecmp(p.c_str() + p.size() - n, SUFFIX)) { saveTo(p); return; }
    p += SUFFIX; if (SDL_GetPathInfo(p.c_str(), nullptr) && p != ed.path) asks.push_back({"Replace the file?", p + " already exists.", {{"Replace", [p] { saveTo(p); }}, {"Cancel", [] { afterSave = nullptr; }}}}); else saveTo(p);
}
static void pollDialogs() {
    std::vector<Picked> got; { std::lock_guard l(pickedLock); got.swap(picked); }
    for (auto &p : got) if (p.failed) { typing = p.save ? 2 : 1; typedPath = ed.path; } else if (p.path.empty()) afterSave = nullptr; else if (p.save) saveChosen(p.path); else openFile(p.path);
}
static void saveNow() { ed.path.empty() ? dialog(true) : (void)saveTo(ed.path); }
static void orLose(std::function<void()> then) { // ask first when there are unsaved changes
    if (!ed.changed) { then(); return; }
    asks.push_back({"Save your changes?", "The track has changes that are not saved.", {{"Save", [then] { afterSave = then; saveNow(); }}, {"Don't save", then}, {"Cancel", nullptr}}});
}
static void newTrack() { orLose([] { ed.doc = {}; ed.built.reset(); ed.problem.clear(); ed.path.clear(); ed.changed = false; ed.riding = false; }); }
static std::vector<std::string> examples() { std::vector<std::string> v; int n = 0; if (char **f = SDL_GlobDirectory((resources + "examples").c_str(), "*.wipetrack", 0, &n)) { v.assign(f, f+n); SDL_free(f); } return v; }
static bool canDrive() { return ed.built && ed.problem.empty() && ed.built->canDrive() && !drive.running(); }
static void testDrive() { if (canDrive()) { ed.riding = false; ed.refreshMarks(); drive.start(*ed.built, options.pilot, options.rivals, options.wide); } }

// --- 3D view: fly freely or ride the lap; points can be picked and dragged here too

static std::set<int> keys; static std::vector<SDL_Gamepad *> gamepads; static bool focused = true;       // keys by position, so they work on any keyboard layout
struct Hold { std::string id, pad; bool moved = false, down = false; ImVec2 at{}; };
static struct { V3 velocity; double lookX = 0, lookY = 0, steer = 0; Hold hold; bool orbit = false; } fly;
static double on(std::initializer_list<int> k) { for (int i : k) if (keys.count(i)) return 1; return 0; }
static double axis(SDL_GamepadAxis a) { double x = 0; if (focused) for (auto g : gamepads) if (double v = SDL_GetGamepadAxis(g, a)/32767.0; std::abs(v) > std::abs(x)) x = v; return std::abs(x) < 0.12 ? 0 : x; }
static void stepCamera(double dt) {
    if (!ed.built) return; auto &b = *ed.built; auto &c = ed.renderer.camera; V3 old = c.pos; double lx = axis(SDL_GAMEPAD_AXIS_LEFTX), ly = -axis(SDL_GAMEPAD_AXIS_LEFTY), rx = axis(SDL_GAMEPAD_AXIS_RIGHTX), ry = -axis(SDL_GAMEPAD_AXIS_RIGHTY), rt = axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), lt = axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    double ahead = on({SDL_SCANCODE_W, SDL_SCANCODE_UP}) - on({SDL_SCANCODE_S, SDL_SCANCODE_DOWN});
    if (ed.riding) {
        int N = int(b.row.size()); ed.speed = clamp(ed.speed + (ahead + rt - lt)*9000*dt, 0.0, 20000.0); int i = int(ed.rideRow) % N; double len = std::max(200.0, distance(b.row[i], b.row[(i+1) % N])); ed.rideRow = std::fmod(ed.rideRow + ed.speed*dt/len, N);
        double want = on({SDL_SCANCODE_D, SDL_SCANCODE_RIGHT}) - on({SDL_SCANCODE_A, SDL_SCANCODE_LEFT}) + lx; fly.steer += (want - fly.steer)*std::min(1.0, dt*6); ed.rideSide = clamp(ed.rideSide + fly.steer*dt*1.1, -0.8, 0.8);
        c = seat(b, ed.rideRow, ed.rideSide); if (!fly.orbit) { fly.lookX *= std::max(0.0, 1 - dt*4); fly.lookY *= std::max(0.0, 1 - dt*4); } if (rx || ry) { fly.lookX = rx*1.4; fly.lookY = ry*0.6; }
        c.yaw += fly.lookX; c.pitch = clamp(c.pitch + fly.lookY, -1.5, 1.5); c.roll += fly.steer*0.10;
    } else {
        c.roll *= std::max(0.0, 1 - dt*8); c.yaw += (on({SDL_SCANCODE_RIGHT}) - on({SDL_SCANCODE_LEFT}) + rx)*1.5*dt; c.pitch = clamp(c.pitch + ry*1.1*dt, -1.55, 1.55); double fast = on({SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT}) ? 4 : 1;
        V3 want = (c.forward()*(ahead + ly) + c.flatRight()*(on({SDL_SCANCODE_D}) - on({SDL_SCANCODE_A}) + lx) + V3{0, -1, 0}*(on({SDL_SCANCODE_E, SDL_SCANCODE_SPACE}) - on({SDL_SCANCODE_Q}) + rt - lt))*14000*fast;
        fly.velocity = fly.velocity + (want - fly.velocity)*std::min(1.0, dt*8); if (length(fly.velocity) < 20) fly.velocity = {}; c.pos = c.pos + fly.velocity*dt; for (int k = 0; k < 3; k++) c.pos[k] = clamp(c.pos[k], -600000.0, 600000.0);
        if (!(c.pos == old)) ed.refreshMarks();
    }
}
/// A drawing area that takes the mouse. True when it can be used.
static bool canvas(const char *name, ImVec2 size, ImVec2 &o, ImGuiButtonFlags f = ImGuiButtonFlags_MouseButtonLeft) { o = ImGui::GetCursorScreenPos(); if (size.x < 8 || size.y < 8) return false; ImGui::InvisibleButton(name, size, f); return true; }
static bool dragging(Hold &h) { if (!ImGui::IsItemActive() || !ImGui::IsMouseDown(0) || !h.down) return false; ImVec2 m = ImGui::GetMousePos(); if (!h.moved && hypotf(m.x-h.at.x, m.y-h.at.y) < 4*S) return false; h.moved = true; return true; }

static void view3D(ImVec2 size) {
    ImVec2 o; if (!canvas("##3D view", size, o, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight)) return; auto &io = ImGui::GetIO(); auto &r = ed.renderer; auto *dl = ImGui::GetWindowDrawList(); P2 sz{size.x, size.y}; auto &h = fly.hold;
    auto at = [&](ImVec2 p) { return P2{p.x-o.x, p.y-o.y}; }; ImVec2 m = io.MousePos, d = io.MouseDelta; bool hover = ImGui::IsItemHovered(); double turn = 1/S;
    if (hover && ImGui::IsMouseClicked(0)) { h = {}; h.down = true; h.at = m; double best = INFINITY;
        if (ed.showPoints && !ed.riding) for (auto &q : ed.doc.points) { P2 s; if (r.project(q.pos - V3{0, q.id == ed.selected ? 2600.0 : 2200.0, 0}, sz, s)) { double e = std::hypot(s.x-at(m).x, s.y-at(m).y), k = e + distance(q.pos, r.camera.pos)/20000; if (e < 18*S && k < best) { best = k; h.id = q.id; } } }
        fly.orbit = h.id.empty(); if (!h.id.empty()) { ed.select(h.id); ed.grab(); } }
    auto look = [&] { r.camera.yaw += d.x*0.004*turn; r.camera.pitch = clamp(r.camera.pitch - d.y*0.004*turn, -1.55, 1.55); };
    if (dragging(h) && (d.x || d.y)) {
        ControlPoint q; bool have = false; for (auto &p : ed.doc.points) if (p.id == h.id) { q = p; have = true; }
        if (have && (io.KeyCtrl || io.KeyAlt)) ed.movePoint(h.id, q.pos + V3{0, d.y*2*std::tan(Renderer::fov/2)/size.y*std::max(1000.0, dot(q.pos - r.camera.pos, r.camera.forward())), 0});
        else if (have) { V3 a = r.ray(at({m.x-d.x, m.y-d.y}), sz), c = r.ray(at(m), sz); double y = q.pos.y - 2600 - r.camera.pos.y; if (a.y*y > 0 && c.y*y > 0) { V3 v = c*(y/c.y) - a*(y/a.y); double l = length(v); if (l > 12000) v = v*(12000/l); ed.movePoint(h.id, q.pos + V3{v.x, 0, v.z}); } }
        else if (ed.riding) { fly.lookX += d.x*0.005*turn; fly.lookY -= d.y*0.005*turn; } else look();
    } else if (ImGui::IsItemActive() && ImGui::IsMouseDown(1) && !ed.riding && (d.x || d.y)) look();
    if (h.down && !ImGui::IsMouseDown(0)) { if (!h.id.empty()) ed.release("Move Point"); else if (!h.moved) ed.select(""); h = {}; fly.orbit = false; }
    if (hover && io.MouseWheel && !ed.riding) { r.camera.pos = r.camera.pos + r.camera.forward()*(io.MouseWheel*1200); ed.refreshMarks(); }
    ImVec2 fb = io.DisplayFramebufferScale; dl->AddImage(ImTextureID(r.draw(int(size.x*fb.x), int(size.y*fb.y))), o, {o.x+size.x, o.y+size.y}, {0, 1}, {1, 0});
    char t[200]; if (ed.riding) snprintf(t, sizeof t, "Up, Down: speed   Left, Right: steer   drag to look around   Esc to fly      %d units/s", int(ed.speed)); else { auto k = [](SDL_Scancode c) { const char *n = SDL_GetKeyName(SDL_GetKeyFromScancode(c, 0, false)); return *n ? n : SDL_GetScancodeName(c); }; std::string s; for (auto c : {SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D}) s += std::string(k(c)) + " "; s += "move   " + std::string(k(SDL_SCANCODE_Q)); s += " " + std::string(k(SDL_SCANCODE_E)); snprintf(t, sizeof t, "%s down, up   drag to look   Shift fast   Enter to ride   |   drag a point to move it, Ctrl-drag for height", s.c_str()); }    // as this keyboard is labelled
    float w = size.x - 40*S; ImVec2 ts = ImGui::CalcTextSize(t, nullptr, false, w), p{o.x + 10*S, o.y + size.y - ts.y - 20*S}; dl->AddRectFilled(p, {p.x + ts.x + 18*S, p.y + ts.y + 10*S}, IM_COL32(0, 0, 0, 140), 6*S); dl->AddText(nullptr, 0, {p.x + 9*S, p.y + 5*S}, white, t, nullptr, w);
}

// --- the map from above, and the height profile under it

static void dotAt(ImDrawList *dl, ImVec2 p, float r, ImU32 c, bool ring = false) { dl->AddCircleFilled(p, r*S, c); dl->AddCircle(p, r*S, ring ? white : IM_COL32(0, 0, 0, 153), 0, (ring ? 2 : 1)*S); }
static ImU32 padColour(Kind k) { return k == BOOST ? IM_COL32(89, 153, 255, 255) : IM_COL32(255, 102, 89, 255); }
static struct { V3 centre; double scale = 0; bool panned = false; int shape = -1; ImVec2 size{}; Hold hold; double menuRow = 0; } map;    // scale: pixels per unit
static void mapView(ImVec2 size) {
    ImVec2 o; if (!canvas("##Map", size, o) || !ed.built) return; auto &b = *ed.built; auto &io = ImGui::GetIO(); auto *dl = ImGui::GetWindowDrawList(); int n = int(b.row.size()); auto &h = map.hold; ImVec2 mid{o.x + size.x/2, o.y + size.y/2}, e{o.x+size.x, o.y+size.y};
    if (map.shape != ed.shape) { map.shape = ed.shape; map.panned = false; map.size = {}; }
    if (!map.panned && (map.size.x != size.x || map.size.y != size.y)) { V3 lo = b.row[0], hi = lo; for (V3 p : b.row) for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); } map.centre = (lo+hi)/2; map.scale = std::max(1e-5, std::min((size.x - 50*S)/std::max(1.0, hi.x-lo.x), (size.y - 50*S)/std::max(1.0, hi.z-lo.z))); map.size = size; }
    double &k = map.scale; auto view = [&](V3 p) { return ImVec2(float(mid.x + (p.x-map.centre.x)*k), float(mid.y - (p.z-map.centre.z)*k)); }; auto world = [&](ImVec2 p) { return V3{map.centre.x + (p.x-mid.x)/k, 0, map.centre.z - (p.y-mid.y)/k}; };
    auto closest = [&](auto &list, auto place, float r, ImVec2 m) { std::string best; for (auto &p : list) { ImVec2 v = view(place(p)); float d = hypotf(v.x-m.x, v.y-m.y) - (p.id == ed.selected ? 4*S : 0); if (d < r*S) { r = d/S; best = p.id; } } return best; };
    auto pick = [&](ImVec2 m) { return closest(ed.doc.points, [](auto &p) { return p.pos; }, 11, m); };
    ImVec2 m = io.MousePos, d = io.MouseDelta; bool hover = ImGui::IsItemHovered();
    if (hover && ImGui::IsMouseClicked(0)) { h = {}; h.down = true; h.at = m; h.id = pick(m); if (h.id.empty()) h.pad = closest(ed.doc.pads, [](auto &p) { return ed.padPlace(p); }, 7, m);
        if (!h.id.empty()) { ed.select(h.id); ed.grab(); } else if (!h.pad.empty()) { ed.selectPad(h.pad); ed.grab(); }
        else if (ImGui::IsMouseDoubleClicked(0)) { double r = ed.nearestRow(world(m), true); ImVec2 q = view(b.at(r).p); h.moved = true; if (hypotf(q.x-m.x, q.y-m.y) < 16*S) ed.addPoint(r); else ed.goTo(r); h.down = false; } }
    if (dragging(h) && (d.x || d.y)) {
        if (!h.id.empty()) { for (auto &p : ed.doc.points) if (p.id == h.id) { V3 q = p.pos + V3{d.x/k, 0, -d.y/k}; ed.movePoint(h.id, q); break; } }
        else if (!h.pad.empty()) { V3 w = world(m); double r = ed.nearestRow(w, true); auto q = ed.built->at(r); V3 v = w - q.p; v.y = 0; ed.editPad("Move Pad", [&](Pad &p) { p.at = std::min(0.999999, (std::floor(r) + 0.5)/n); p.side = dot(v, q.r) < 0 ? LEFT : RIGHT; }); }
        else { map.centre.x -= d.x/k; map.centre.z += d.y/k; map.panned = true; } }
    if (h.down && !ImGui::IsMouseDown(0)) { if (!h.id.empty()) ed.release("Move Point"); else if (!h.pad.empty()) ed.release("Move Pad"); else if (!h.moved) ed.select(""); h = {}; }
    if (hover && io.MouseWheel) { V3 w = world(m); k = clamp(k*std::exp(io.MouseWheel*0.12), 0.0002, 0.05*S); V3 v = world(m); map.centre.x += w.x - v.x; map.centre.z += w.z - v.z; map.panned = true; }
    if (hover && ImGui::IsMouseClicked(1)) { if (auto p = pick(m); !p.empty()) ed.select(p); map.menuRow = ed.nearestRow(world(m), true); ImGui::OpenPopup("map menu"); }
    if (ImGui::BeginPopup("map menu")) {
        double r = map.menuRow; if (ImGui::MenuItem("Add Point Here")) ed.addPoint(r); if (!ed.selected.empty() && ImGui::MenuItem("Delete Point", nullptr, false, ed.doc.points.size() > 4)) ed.deleteSelection();
        ImGui::Separator(); if (ImGui::MenuItem("Go Here in 3D")) ed.goTo(r); if (ImGui::MenuItem("Ride from Here")) ed.ride(r); ImGui::Separator(); if (ImGui::MenuItem("Show Whole Track")) { map.panned = false; map.size = {}; } ImGui::EndPopup();
    }
    // the picture
    auto &t = *ed.built; dl->AddRectFilled(o, e, IM_COL32(23, 23, 23, 255)); dl->PushClipRect(o, e, true); V3 a = world(o), z = world(e); const double step = 20000;
    if (k*step > 12) { for (double x = std::ceil(a.x/step)*step; x < z.x; x += step) { float v = view({x, 0, 0}).x; dl->AddLine({v, o.y}, {v, e.y}, IM_COL32(255, 255, 255, 13)); } for (double y = std::ceil(z.z/step)*step; y < a.z; y += step) { float v = view({0, 0, y}).y; dl->AddLine({o.x, v}, {e.x, v}, IM_COL32(255, 255, 255, 13)); } }
    auto flags = dl->Flags; dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;     // alternate routes, then the lap, lower parts first so bridges look right
    if (!ed.doc.fresh) for (size_t i = 0; i < t.mesh.sections.size(); i++) if (t.original->lapPos[i] < 0) { auto &s = t.mesh.sections[i]; for (int f = s.first; f < s.first+s.count; f++) if (t.mesh.faces[f].flags & F_ROAD) { ImVec2 q[4]; for (int c = 0; c < 4; c++) q[c] = view(d3(t.mesh.verts[t.mesh.faces[f].v[c]])); dl->AddQuadFilled(q[0], q[1], q[2], q[3], IM_COL32(115, 115, 115, 255)); } }
    int N = int(t.row.size()); double lo = INFINITY, hi = -INFINITY, wide = std::max(1.0, 3*S/k/2/2000); std::vector<int> order(N); for (int i = 0; i < N; i++) { order[i] = i; lo = std::min(lo, t.row[i].y); hi = std::max(hi, t.row[i].y); } std::stable_sort(order.begin(), order.end(), [&](int x, int y) { return t.row[x].y > t.row[y].y; });
    for (int i : order) if (!t.gap[i]) { int j = (i+1) % N; V3 r0 = right(t.tangent[i])*t.half[i]*wide, r1 = right(t.tangent[j])*t.half[j]*wide; float q = float(hi - lo < 100 ? 0.3 : (hi - t.row[i].y)/(hi - lo)); dl->AddQuadFilled(view(t.row[i]-r0), view(t.row[i]+r0), view(t.row[j]+r1), view(t.row[j]-r1), ImColor::HSV(0.62f - 0.12f*q, 0.35f - 0.2f*q, 0.36f + 0.5f*q)); }    // higher is lighter
    dl->Flags = flags;
    for (auto &i : t.issues) dl->AddCircleFilled(view(t.row[i.row % N]), 16*S, fade(i.blocking ? red : orange, 0.35f));
    for (auto &p : ed.doc.pads) { bool on = p.id == ed.selectedPad; dotAt(dl, view(ed.padPlace(p)), on ? 6 : 3, padColour(p.kind), on); }
    auto shape = [&](ImVec2 p, P2 d, std::initializer_list<P2> pts, ImU32 c) { std::vector<ImVec2> q; for (auto v : pts) q.push_back({float(p.x + (d.x*v.x - d.y*v.y)*S), float(p.y + (d.y*v.x + d.x*v.y)*S)}); dl->AddConcavePolyFilled(q.data(), int(q.size()), c); dl->AddPolyline(q.data(), int(q.size()), IM_COL32_BLACK, S, ImDrawFlags_Closed); };
    int s = t.start; V3 across = right(t.tangent[s])*std::max(t.half[s], 7*S/k); ImVec2 r = view(t.row[s] + across); dl->AddLine(view(t.row[s] - across), r, white, 4*S); shape(view(t.row[s]), {t.tangent[s].x, -t.tangent[s].z}, {{18, 0}, {7, 5}, {7, -5}}, white); dl->AddText({r.x + 6*S, r.y - 6*S}, white, "START");
    for (auto &p : ed.doc.points) if (p.id != ed.selected) dotAt(dl, view(p.pos), ed.doc.points.size() > 60 ? 3 : 4.5f, cyan); if (auto *p = ed.point()) dotAt(dl, view(p->pos), 7, gold, true);
    auto &c = ed.renderer.camera; shape(view(c.pos), {std::sin(c.yaw), -std::cos(c.yaw)}, {{11, 0}, {-6, 6}, {-3, 0}, {-6, -6}}, green); dl->PopClipRect();
}
/// The lap laid out from the start line: drag points up or down.
static void profileView(ImVec2 size) {
    static Hold h; static bool frozen; static double lo, hi; ImVec2 o; if (!canvas("##Heights", size, o) || !ed.built) return; auto *dl = ImGui::GetWindowDrawList(); ImVec2 e{o.x+size.x, o.y+size.y}, m = ImGui::GetIO().MousePos; float in = 12*S, w = size.x - 2*in;
    if (!frozen) { double a = INFINITY, b = -INFINITY; for (V3 p : ed.built->row) { a = std::min(a, p.y); b = std::max(b, p.y); } double c = (a+b)/2, d = std::max(3000.0, (b-a)*0.6); lo = c-d; hi = c+d; }
    auto x = [&](double row) { double n = double(ed.built->row.size()), r = row - ed.built->start; if (r < 0) r += n; return float(o.x + in + w*r/n); }; auto y = [&](double v) { return float(o.y + 8*S + (size.y - 16*S)*(v-lo)/(hi-lo)); };
    auto go = [&] { double n = double(ed.built->row.size()); ed.goTo(std::fmod(ed.built->start + clamp((m.x-o.x-in)/w, 0.f, 0.9999f)*n, n)); };
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(0)) { h = {}; h.down = true; h.at = m; float best = 12*S; for (auto &p : ed.doc.points) if (float d = hypotf(x(ed.rowOf(p))-m.x, y(p.pos.y)-m.y); d < best) { best = d; h.id = p.id; } if (!h.id.empty()) { ed.select(h.id); ed.grab(); frozen = true; } else go(); }
    if (float d = ImGui::GetIO().MouseDelta.y; h.down && ImGui::IsMouseDown(0) && (d || ImGui::GetIO().MouseDelta.x)) { if (h.id.empty()) go(); else for (auto &p : ed.doc.points) if (p.id == h.id) { V3 q = p.pos + V3{0, d*(hi-lo)/(size.y - 16*S), 0}; ed.movePoint(h.id, q); break; } }
    if (h.down && !ImGui::IsMouseDown(0)) { if (!h.id.empty()) ed.release("Change Height"); h = {}; frozen = false; }
    auto &b = *ed.built; int n = int(b.row.size()); dl->AddRectFilled(o, e, IM_COL32(31, 31, 31, 255)); dl->PushClipRect(o, e, true); auto at = [&](int k) { return ImVec2(o.x + in + w*k/n, y(b.row[(b.start+k) % n].y)); };
    for (int k = 0; k < n; k++) { ImVec2 p = at(k), q = at(k+1); dl->AddQuadFilled(p, q, {q.x, e.y}, {p.x, e.y}, IM_COL32(77, 104, 128, 89)); if (!b.gap[(b.start+k) % n]) dl->AddLine(p, q, IM_COL32(204, 204, 204, 255), 1.5f*S); }
    for (auto &p : ed.doc.points) { bool on = p.id == ed.selected; dotAt(dl, {x(ed.rowOf(p)), y(p.pos.y)}, on ? 6 : ed.doc.points.size() > 60 ? 3 : 4, on ? gold : cyan, on); }
    float c = x(ed.riding ? ed.rideRow : ed.nearestRow(ed.renderer.camera.pos)); dl->AddLine({c, o.y}, {c, e.y}, fade(green, 0.8f), S); dl->AddText({o.x + 14*S, o.y + 4*S}, IM_COL32(255, 255, 255, 128), "HEIGHT"); dl->PopClipRect();
}

// --- the panel on the right

static void heading(const char *t) { ImGui::Dummy({0, 6*S}); ImGui::SeparatorText(t); }
static void note(const char *t) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)); ImGui::TextWrapped("%s", t); ImGui::PopStyleColor(); }
static void row(const char *t, const std::string &v) { ImGui::TextUnformatted(t); ImGui::SameLine(ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(v.c_str()).x + ImGui::GetCursorPosX()); ImGui::TextUnformatted(v.c_str()); }
static bool half(const char *t, bool first) { if (!first) ImGui::SameLine(); return ImGui::Button(t, {first ? (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x)/2 : -FLT_MIN, 0}); }
template<class F> static void slider(const char *t, const char *undo, double v, double lo, double hi, const std::string &shown, F set) {
    row(t, shown); ImGui::SetNextItemWidth(-FLT_MIN); std::string id = std::string("##") + t; bool moved = ImGui::SliderScalar(id.c_str(), ImGuiDataType_Double, &v, &lo, &hi, "", ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemActivated()) ed.grab(); if (moved) set(v); if (ImGui::IsItemDeactivated()) ed.release(undo);
}
static void inspector() {
    char t[60];
    if (auto *sel = ed.point()) {
        ControlPoint p = *sel; heading("Selected point"); snprintf(t, sizeof t, "%d", int(-p.pos.y)); slider("Height", "Change Height", -p.pos.y, -10000, 70000, t, [&](double v) { ed.movePoint(p.id, {p.pos.x, -v, p.pos.z}); });
        snprintf(t, sizeof t, "%d %%", int(std::round(p.width*100))); slider("Width", "Change Width", p.width, 0.6, 2, t, [](double v) { ed.editPoint("Change Width", [&](auto &p) { p.width = std::abs(v-1) < 0.03 ? 1 : v; }); });
        if (p.bank) snprintf(t, sizeof t, "%d\xc2\xb0 %s", int(std::round(std::abs(p.bank))), p.bank > 0 ? "right" : "left"); else strcpy(t, "none"); slider("Tilt", "Change Tilt", p.bank, -40, 40, t, [](double v) { ed.editPoint("Change Tilt", [&](auto &p) { p.bank = std::abs(v) < 1.5 ? 0 : v; }); });
        int soft = int(ed.softness); row("Neighbours that follow", std::to_string(soft)); ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::SliderInt("##soft", &soft, 0, 6, "", ImGuiSliderFlags_NoInput)) ed.softness = soft; ImGui::SetItemTooltip("How many points on each side move along when you drag this one");
        if (half("Add Next", true)) ed.addNext(); ImGui::BeginDisabled(ed.doc.points.size() <= 4); if (half("Delete", false)) ed.deleteSelection(); ImGui::EndDisabled();
    } else if (auto *sel = ed.pad()) {
        Pad p = *sel; heading("Selected pad"); int k = p.kind, s = p.side, l = p.length; bool c = ImGui::RadioButton("Boost", &k, BOOST); ImGui::SameLine(130*S); c |= ImGui::RadioButton("Weapon", &k, WEAPON); c |= ImGui::RadioButton("Left", &s, LEFT); ImGui::SameLine(130*S); c |= ImGui::RadioButton("Right", &s, RIGHT);
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Length"); ImGui::SameLine(130*S); ImGui::SetNextItemWidth(-FLT_MIN); c |= ImGui::InputInt("##length", &l); if (c) ed.editPad("Change Pad", [&](auto &p) { p.kind = Kind(k); p.side = Side(s); p.length = clamp(l, 1, 8); });
        if (half("Show", true)) ed.goTo(p.at*double(ed.built->row.size())); if (half("Delete", false)) ed.deleteSelection();
    } else { ImGui::Dummy({0, 6*S}); note("Click a point on the map or in 3D to shape the road there. Double-click the road on the map to add a point."); }
    heading("Place on the road"); if (half("Boost Left", true)) ed.addPad(BOOST, LEFT); if (half("Boost Right", false)) ed.addPad(BOOST, RIGHT); if (half("Weapon Left", true)) ed.addPad(WEAPON, LEFT); if (half("Weapon Right", false)) ed.addPad(WEAPON, RIGHT);
    if (ImGui::Button("Start Line Here", {-FLT_MIN, 0})) ed.startHere(); note("They go where the 3D view is looking. Drag pads on the map to move them.");
    heading("Checks"); auto line = [](ImU32 c, const std::string &s, int id) { ImVec2 p = ImGui::GetCursorScreenPos(); float in = 20*S, w = ImGui::GetContentRegionAvail().x; ImVec2 z = ImGui::CalcTextSize(s.c_str(), nullptr, false, w - in); ImGui::PushID(id); bool hit = id >= 0 ? ImGui::InvisibleButton("issue", {w, z.y + 4*S}) : (ImGui::Dummy({w, z.y + 4*S}), false); auto *dl = ImGui::GetWindowDrawList();
        if (id >= 0 && ImGui::IsItemHovered()) { dl->AddRectFilled(p, {p.x+w, p.y + z.y + 4*S}, ImGui::GetColorU32(ImGuiCol_HeaderHovered), 4*S); ImGui::SetTooltip("Show this place"); } dl->AddCircleFilled({p.x + 8*S, p.y + 2*S + ImGui::GetTextLineHeight()/2}, 5*S, c); dl->AddText(nullptr, 0, {p.x + in, p.y + 2*S}, ImGui::GetColorU32(ImGuiCol_Text), s.c_str(), nullptr, w - in); ImGui::PopID(); return hit; };
    if (!ed.problem.empty()) line(red, ed.problem, -1); else if (ed.built) { if (ed.built->issues.empty()) line(green, "Ready to race", -1); auto issues = ed.built->issues; for (size_t i = 0; i < issues.size(); i++) if (line(issues[i].blocking ? red : orange, issues[i].text, int(i))) ed.goTo(issues[i].row); }
    heading("Track"); auto label = [](const char *s) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(s); ImGui::SameLine(90*S); ImGui::SetNextItemWidth(-FLT_MIN); };
    if (ed.doc.fresh) { int c = ed.doc.circuit; label("Style"); if (ImGui::BeginCombo("##style", circuits[c-1].name)) { for (auto &x : circuits) if (ImGui::Selectable(x.name, x.id == c)) ed.change("Change Style", [&](auto &d) { d.circuit = x.id; }); ImGui::EndCombo(); }
        bool a = ed.doc.autoBank; if (ImGui::Checkbox("Tilt curves automatically", &a)) ed.change("Automatic Tilt", [&](auto &d) { d.autoBank = a; }); } else row("Based on", circuits[ed.doc.circuit-1].name);
    int rapier = ed.doc.rapier; label("Class"); if (ImGui::Combo("##class", &rapier, "Venom\0Rapier\0")) ed.change("Change Class", [&](auto &d) { d.rapier = rapier; }); ImGui::SetItemTooltip("Rapier ships are faster");
    bool sc = ed.doc.scenery; if (ImGui::Checkbox("Scenery", &sc)) ed.change("Scenery", [&](auto &d) { d.scenery = sc; });
    if (ed.built) { row("Sections", std::to_string(ed.built->row.size())); row("Points", std::to_string(ed.doc.points.size())); if (ed.built->dropped) { row("Scenery left out", std::to_string(ed.built->dropped) + " of " + std::to_string(ed.built->original->objects.size())); ImGui::SetItemTooltip("Pieces that would have stood on the road"); } }
}

// --- first screen

static void welcome(ImVec2 size) {
    static bool fresh; struct Thumb { std::unique_ptr<Renderer> r; u32 tex = 0; std::vector<P2> line; bool made = false; }; static Thumb thumbs[14]; auto centred = [&](const char *t) { ImGui::SetCursorPosX((size.x - ImGui::CalcTextSize(t).x)/2); ImGui::TextUnformatted(t); };
    ImGui::Dummy({0, 18*S}); ImGui::PushFont(nullptr, 26); centred("Make a Wipeout track"); ImGui::PopFont(); ImGui::Dummy({0, 6*S}); float bw = 190*S; ImGui::SetCursorPosX(size.x/2 - bw);
    auto tab = [&](const char *t, bool v) { bool on = fresh == v; ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(on ? ImGuiCol_ButtonActive : ImGuiCol_Button)); if (ImGui::Button(t, {bw, 0})) fresh = v; ImGui::PopStyleColor(); }; tab("Reshape an original", false); ImGui::SameLine(0, 0); tab("Build a new circuit", true); ImGui::Dummy({0, 2*S});
    for (const char *t : fresh ? std::initializer_list<const char *>{"Start from a simple loop and shape it freely.", "Pick the circuit whose road, scenery and sky it should use."} : std::initializer_list<const char *>{"Bend, raise, widen or tilt one of the game's circuits.", "Its scenery, tunnels, jumps and forks come along."}) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)); centred(t); ImGui::PopStyleColor(); }
    ImGui::Dummy({0, 8*S}); float gap = 14*S, w = 205*S, h = 124*S; int cols = clamp(int((size.x - 30*S + gap)/(w + gap)), 1, 4); float left = (size.x - cols*w - (cols-1)*gap)/2; auto *dl = ImGui::GetWindowDrawList(); bool busy = false;
    for (int i = 0; i < 7; i++) {
        auto &t = thumbs[i*2 + fresh]; if (!t.made && !busy) { busy = t.made = true; // one a frame, so the window answers at once
            try { Built b = build(fresh ? TrackDoc::blank(i+1) : TrackDoc::reshape(i+1)); t.r = std::make_unique<Renderer>(); t.r->show(b); t.r->camera = seat(b, b.start - 9 + double(b.row.size()), 0); t.r->camera.pos.y -= 500; t.tex = t.r->draw(int(w*1.5f), int(h*1.5f)); V3 lo = b.row[0], hi = lo; for (V3 p : b.row) for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); } V3 c = (lo+hi)/2; double s = std::max(hi.x-lo.x, hi.z-lo.z); for (V3 p : b.row) t.line.push_back({(p.x-c.x)/s, -(p.z-c.z)/s}); } catch (std::exception &e) { tell("The game's files cannot be read", e.what()); } }
        if (i % cols) ImGui::SameLine(0, gap); else ImGui::SetCursorPosX(left); ImVec2 p = ImGui::GetCursorScreenPos(), e{p.x+w, p.y+h+32*S}; ImGui::PushID(i); bool hit = ImGui::InvisibleButton(circuits[i].name, {w, h + 32*S}), over = ImGui::IsItemHovered(); ImGui::PopID();
        dl->AddRectFilled(p, e, ImGui::GetColorU32(over ? ImGuiCol_ButtonHovered : ImGuiCol_FrameBg), 10*S); dl->AddRectFilled(p, {e.x, p.y+h}, IM_COL32_BLACK, 10*S, ImDrawFlags_RoundCornersTop); if (t.tex) dl->AddImageRounded(ImTextureID(t.tex), p, {e.x, p.y+h}, {0, 1}, {1, 0}, IM_COL32(191, 191, 191, 255), 10*S, ImDrawFlags_RoundCornersTop);
        std::vector<ImVec2> q; float z = h - 26*S; for (auto &v : t.line) q.push_back({float(p.x + w/2 + v.x*z), float(p.y + h/2 + v.y*z)}); if (!q.empty()) { dl->AddPolyline(q.data(), int(q.size()), IM_COL32(0, 0, 0, 153), 6*S, ImDrawFlags_Closed); dl->AddPolyline(q.data(), int(q.size()), white, 2.5f*S, ImDrawFlags_Closed); }
        ImVec2 ts = ImGui::CalcTextSize(circuits[i].name); dl->AddText({p.x + (w-ts.x)/2, p.y + h + (32*S-ts.y)/2}, white, circuits[i].name);
        if (hit) try { ed.open(fresh ? TrackDoc::blank(i+1) : TrackDoc::reshape(i+1), "", false); } catch (std::exception &x) { tell("The track cannot be made", x.what()); }
        if (i % cols == cols-1 || i == 6) ImGui::Dummy({0, 4*S});
    }
    const char *t = "Open a saved track..."; ImGui::SetCursorPosX((size.x - 200*S)/2); if (ImGui::Button(t, {200*S, 0})) dialog(false); ImGui::Dummy({0, 14*S});
}

// --- menus, toolbar, shortcuts

static void menus() {
    bool open = !ed.empty(); if (!ImGui::BeginMainMenuBar()) return;
    if (ImGui::BeginMenu("File")) { if (ImGui::MenuItem("New", "Ctrl+N")) newTrack(); if (ImGui::MenuItem("Open...", "Ctrl+O")) orLose([] { dialog(false); });
        static std::vector<std::string> ex; if (ImGui::IsWindowAppearing()) ex = examples(); if (!ex.empty() && ImGui::BeginMenu("Open Example")) { for (auto &f : ex) if (ImGui::MenuItem(f.substr(0, f.size() - strlen(SUFFIX)).c_str())) orLose([f] { openFile(resources + "examples/" + f, true); }); ImGui::EndMenu(); }
        ImGui::Separator(); if (ImGui::MenuItem("Save", "Ctrl+S", false, open)) saveNow(); if (ImGui::MenuItem("Save As...", "Ctrl+Shift+S", false, open)) dialog(true); ImGui::Separator(); if (ImGui::MenuItem("Quit", "Ctrl+Q")) orLose([] { quitting = true; }); ImGui::EndMenu(); }
    if (ImGui::BeginMenu("Edit")) { auto u = ed.undoName(), r = ed.redoName(); if (ImGui::MenuItem(u ? (std::string("Undo ") + u).c_str() : "Undo", "Ctrl+Z", false, u)) ed.undo(); if (ImGui::MenuItem(r ? (std::string("Redo ") + r).c_str() : "Redo", "Ctrl+Y", false, r)) ed.redo(); ImGui::Separator(); if (ImGui::MenuItem("Delete Point or Pad", "Del", false, !ed.selected.empty() || !ed.selectedPad.empty())) ed.deleteSelection(); ImGui::EndMenu(); }
    if (ImGui::BeginMenu("Track", open)) { if (ImGui::MenuItem("Test Drive", "Ctrl+R", false, canDrive())) testDrive(); ImGui::Separator(); if (ImGui::MenuItem("Ride the Lap", "Ctrl+L")) ed.ride(); if (ImGui::MenuItem("See the Whole Track", "Ctrl+0")) ed.lookDown(); if (ImGui::MenuItem("Show Points", "Ctrl+Shift+P", &ed.showPoints)) ed.refreshMarks(); ImGui::Separator(); if (ImGui::MenuItem("Put Start Line Here")) ed.startHere(); ImGui::EndMenu(); }
    ImGui::EndMainMenuBar();
}
static void toolbar() {
    auto tab = [](const char *t, bool on) { if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive)); bool hit = ImGui::Button(t, {64*S, 0}); if (on) ImGui::PopStyleColor(); return hit; };
    if (tab("Fly", !ed.riding) && ed.riding) { ed.riding = false; ed.refreshMarks(); } ImGui::SetItemTooltip("Fly around freely"); ImGui::SameLine(0, 1); if (tab("Ride", ed.riding) && !ed.riding) ed.ride(ed.viewRow()); ImGui::SetItemTooltip("Ride the lap from a ship's seat (Enter)");
    ImGui::SameLine(0, 16*S); if (ImGui::Button("Whole Track")) ed.lookDown(); ImGui::SameLine(0, 16*S); if (ImGui::Checkbox("Points", &ed.showPoints)) ed.refreshMarks(); ImGui::SetItemTooltip("Show the points in 3D");
    float w = 110*S, x = ImGui::GetWindowWidth() - w - ImGui::GetStyle().WindowPadding.x; ImGui::SameLine(x - w - 24*S); if (ImGui::Button("Race Options")) ImGui::OpenPopup("race"); ImGui::SetItemTooltip("Pilot, rivals and screen shape");
    if (ImGui::BeginPopup("race")) { ImGui::TextUnformatted("Pilot"); for (int i = 0; i < 8; i++) ImGui::RadioButton(pilots[i], &options.pilot, i); ImGui::Separator(); ImGui::Checkbox("Race against rivals", &options.rivals); ImGui::Checkbox("Widescreen", &options.wide); ImGui::EndPopup(); }
    ImGui::SameLine(x); bool can = canDrive(); ImGui::BeginDisabled(!can && !drive.running()); ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(20, 110, 190, 255)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(30, 130, 220, 255)); if (ImGui::Button(drive.running() ? "Stop" : "Test Drive", {w, 0})) { if (drive.running()) drive.stop(); else testDrive(); } ImGui::PopStyleColor(2); ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", drive.running() ? "End the race" : can ? "Race this track in the real game (Ctrl+R)" : "Fix the problems listed on the right first");
}
static bool blocked() { return !asks.empty() || typing || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel); }
static bool closeMenus;
static void keyDown(const SDL_KeyboardEvent &e) {
    if (e.key == SDLK_ESCAPE && asks.empty() && !typing && blocked()) { closeMenus = true; return; }
    if (blocked() || ImGui::GetIO().WantTextInput) return; bool open = !ed.empty(), shift = e.mod & SDL_KMOD_SHIFT;
    if (e.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) { if (!e.repeat || e.key == SDLK_Z || e.key == SDLK_Y) switch (e.key) {
        case SDLK_N: newTrack(); break; case SDLK_O: orLose([] { dialog(false); }); break; case SDLK_Q: orLose([] { quitting = true; }); break; case SDLK_S: if (open) { if (shift) dialog(true); else saveNow(); } break;
        case SDLK_Z: if (shift) ed.redo(); else ed.undo(); break; case SDLK_Y: ed.redo(); break; case SDLK_R: testDrive(); break; case SDLK_L: ed.ride(); break; case SDLK_P: if (shift) { ed.showPoints = !ed.showPoints; ed.refreshMarks(); } break; default: if (e.key == SDLK_0 || e.scancode == SDL_SCANCODE_0) ed.lookDown(); } return; }
    if (!open) return;
    switch (e.scancode) { case SDL_SCANCODE_DELETE: case SDL_SCANCODE_BACKSPACE: if (!e.repeat) ed.deleteSelection(); break; case SDL_SCANCODE_ESCAPE: if (ed.riding) { ed.riding = false; ed.refreshMarks(); } else ed.select(""); break;
        case SDL_SCANCODE_RETURN: if (e.repeat) break; if (ed.riding) { ed.riding = false; ed.refreshMarks(); } else ed.ride(ed.viewRow()); break; default: keys.insert(e.scancode); }
}
static void questions() {
    if (!drive.error.empty()) tell("Test drive", std::exchange(drive.error, ""));
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {0.5f, 0.5f}); ImGui::SetNextWindowSizeConstraints({360*S, 0}, {560*S, FLT_MAX});
    if (!asks.empty()) { std::string id = asks[0].title + "###ask"; if (!ImGui::IsPopupOpen("###ask")) ImGui::OpenPopup("###ask");
        if (ImGui::BeginPopupModal(id.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) { ImGui::PushTextWrapPos(520*S); ImGui::TextUnformatted(asks[0].text.c_str()); ImGui::PopTextWrapPos(); ImGui::Dummy({0, 8*S}); int hit = -1, n = int(asks[0].buttons.size());
            for (int i = 0; i < n; i++) { if (i) ImGui::SameLine(); if (ImGui::Button(asks[0].buttons[i].first.c_str(), {105*S, 0})) hit = i; } if (ImGui::IsKeyPressed(ImGuiKey_Enter, false)) hit = 0; if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) hit = n-1;
            if (hit >= 0) { auto f = asks[0].buttons[hit].second; asks.erase(asks.begin()); ImGui::CloseCurrentPopup(); if (f) f(); } ImGui::EndPopup(); } }
    else if (typing) { if (!ImGui::IsPopupOpen("###path")) ImGui::OpenPopup("###path");
        if (ImGui::BeginPopupModal(typing == 1 ? "Open a track###path" : "Save the track###path", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { static char b[2000]; if (ImGui::IsWindowAppearing()) { SDL_strlcpy(b, typedPath.c_str(), sizeof b); ImGui::SetKeyboardFocusHere(); } ImGui::TextUnformatted("This system has no file window. Type the full path of the file:"); ImGui::SetNextItemWidth(480*S); bool go = ImGui::InputText("##path", b, sizeof b, ImGuiInputTextFlags_EnterReturnsTrue);
            go |= ImGui::Button(typing == 1 ? "Open" : "Save", {105*S, 0}); ImGui::SameLine(); bool no = ImGui::Button("Cancel", {105*S, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape, false); if ((go && b[0]) || no) { int k = std::exchange(typing, 0); ImGui::CloseCurrentPopup(); if (no) afterSave = nullptr; else if (k == 1) openFile(b); else saveChosen(b); } ImGui::EndPopup(); } }
}
static void frame(double dt) {
    if (std::exchange(closeMenus, false) && GImGui->OpenPopupStack.Size) ImGui::ClosePopupToLevel(0, true);
    menus(); auto *vp = ImGui::GetMainViewport(); ImGui::SetNextWindowPos(vp->WorkPos); ImGui::SetNextWindowSize(vp->WorkSize); ImGui::Begin("main", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | (ed.empty() ? 0 : ImGuiWindowFlags_NoScrollWithMouse));
    if (blocked() || ImGui::GetIO().WantTextInput || !focused) keys.clear();
    if (ed.empty()) { ImGui::BeginChild("welcome"); welcome(ImGui::GetWindowSize()); ImGui::EndChild(); }
    else {
        stepCamera(dt); toolbar(); static float share = 0.6f; ImVec2 a = ImGui::GetContentRegionAvail(); float side = 280*S, bar = 6*S, strip = 84*S, h = a.y - bar*2 - strip, w = a.x - side - 8*S, top = clamp(h*share, 120*S, std::max(120*S, h - 100*S));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0}); ImGui::BeginChild("views", {w, a.y}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse); view3D({w, top});
        ImGui::InvisibleButton("##split", {w, bar}); if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS); if (ImGui::IsItemActive()) share = clamp((top + ImGui::GetIO().MouseDelta.y)/h, 0.2f, 0.85f);
        mapView({w, h - top}); ImGui::Dummy({0, bar}); profileView({w, strip}); ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::SameLine(0, 8*S); ImGui::BeginChild("panel", {0, a.y}); inspector(); ImGui::EndChild();
    }
    ImGui::End(); questions();
}

// --- tests: a script of timed input, one "<ms> command" a line: move x y, down|up BUTTON, wheel N, key|release NAME, shot FILE.bmp, state, quit

struct Cue { Uint64 ms; std::string cmd, arg; }; static std::vector<Cue> script; static std::string shot;
static void play(Uint64 now) {
    static size_t at; static float mx, my; for (; at < script.size() && script[at].ms <= now && shot.empty(); at++) { auto &c = script[at]; SDL_Event e{}; Uint32 id = SDL_GetWindowID(window); bool down = c.cmd == "down" || c.cmd == "key";
        if (c.cmd == "move") { sscanf(c.arg.c_str(), "%f %f", &mx, &my); e.type = SDL_EVENT_MOUSE_MOTION; e.motion.windowID = id; e.motion.x = mx; e.motion.y = my; SDL_PushEvent(&e); } else if (c.cmd == "down" || c.cmd == "up") { e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP; e.button.windowID = id; e.button.button = Uint8(atoi(c.arg.c_str())); e.button.down = down; e.button.x = mx; e.button.y = my; SDL_PushEvent(&e); }
        else if (c.cmd == "wheel") { e.type = SDL_EVENT_MOUSE_WHEEL; e.wheel.windowID = id; e.wheel.y = float(atof(c.arg.c_str())); SDL_PushEvent(&e); } else if (c.cmd == "key" || c.cmd == "release") { static SDL_Keymod mod; std::string k = c.arg; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP; e.key.windowID = id; e.key.scancode = SDL_GetScancodeFromName(k.c_str()); e.key.key = SDL_GetKeyFromName(k.c_str()); SDL_Keymod m = k == "Left Ctrl" ? SDL_KMOD_LCTRL : k == "Left Shift" ? SDL_KMOD_LSHIFT : 0; mod = down ? mod | m : mod & ~m; e.key.mod = mod; e.key.down = down; SDL_PushEvent(&e); }
        else if (c.cmd == "shot") shot = c.arg; else if (c.cmd == "state") printf("points %zu pads %zu sections %zu start %d selected %d pad %d riding %d changed %d undo %s redo %s path '%s' problem '%s' issues %zu running %d asks %zu cam %.0f %.0f %.0f\n", ed.doc.points.size(), ed.doc.pads.size(), ed.built ? ed.built->row.size() : 0, ed.built ? ed.built->start : -1, ed.point() != nullptr, ed.pad() != nullptr, ed.riding, ed.changed, ed.undoName() ? ed.undoName() : "-", ed.redoName() ? ed.redoName() : "-", ed.path.c_str(), ed.problem.c_str(), ed.built ? ed.built->issues.size() : 0, drive.running(), asks.size(), ed.renderer.camera.pos.x, ed.renderer.camera.pos.y, ed.renderer.camera.pos.z), fflush(stdout);
        else if (c.cmd == "quit") quitting = true; }
}
static void style(float s) {
    S = s; ImGuiStyle st; ImGui::StyleColorsDark(&st); st.WindowRounding = 0; st.ChildRounding = st.FrameRounding = st.GrabRounding = 5; st.PopupRounding = 8; st.WindowBorderSize = 0; st.FramePadding = {9, 5}; st.ItemSpacing = {8, 7}; st.WindowPadding = {10, 8}; st.GrabMinSize = 14; st.DisabledAlpha = 0.45f;
    auto c = [&](ImGuiCol i, int r, int g, int b) { st.Colors[i] = v4(IM_COL32(r, g, b, 255)); }; c(ImGuiCol_WindowBg, 24, 25, 28); c(ImGuiCol_MenuBarBg, 32, 33, 37); c(ImGuiCol_PopupBg, 38, 39, 44); c(ImGuiCol_FrameBg, 46, 48, 54); c(ImGuiCol_FrameBgHovered, 56, 58, 66); c(ImGuiCol_FrameBgActive, 62, 65, 74); c(ImGuiCol_Button, 54, 57, 64); c(ImGuiCol_ButtonHovered, 70, 74, 84); c(ImGuiCol_ButtonActive, 38, 112, 170); c(ImGuiCol_SliderGrab, 120, 180, 220); c(ImGuiCol_SliderGrabActive, 160, 210, 240); c(ImGuiCol_CheckMark, 110, 195, 245); c(ImGuiCol_HeaderHovered, 52, 88, 120); c(ImGuiCol_Header, 46, 74, 100); c(ImGuiCol_HeaderActive, 60, 100, 136); c(ImGuiCol_TitleBgActive, 46, 48, 54); c(ImGuiCol_TextDisabled, 160, 163, 172); st.Colors[ImGuiCol_ModalWindowDimBg] = {0, 0, 0, 0.55f};
    st.ScaleAllSizes(s); st.FontSizeBase = 15; st.FontScaleDpi = s; ImGui::GetStyle() = st;
}
static float wantedScale() { if (auto s = SDL_getenv("TRACKEDITOR_SCALE")) return std::max(0.5f, float(atof(s))); float d = SDL_GetWindowDisplayScale(window), p = SDL_GetWindowPixelDensity(window); return d > 0 && p > 0 ? clamp(d/p, 0.75f, 4.f) : 1; }
int main(int ac, char **av) try {
    std::vector<std::string> args(av+1, av+ac); const char *base = SDL_GetBasePath(); resources = base ? base : "./"; if (auto r = SDL_getenv("TRACKEDITOR_RES")) resources = r; else if (!SDL_GetPathInfo((resources + "extracted").c_str(), nullptr)) resources += "../share/wipeout/"; auto w = SDL_getenv("WIPEOUT_FILES"); gameFiles = w ? w : resources + "extracted";
    if (!args.empty() && args[0] == "--selftest") return selfTest({args.begin()+1, args.end()});
    std::string file; for (size_t i = 0; i < args.size(); i++) if (args[i] == "--script" && i+1 < args.size()) { auto b = load(args[++i]); std::istringstream in(std::string(b.begin(), b.end())); std::string l; while (std::getline(in, l)) { std::istringstream s(l); Cue c; if (s >> c.ms >> c.cmd) { std::getline(s >> std::ws, c.arg); if (!c.arg.empty() && c.arg.back() == '\r') c.arg.pop_back(); script.push_back(c); } } } else file = args[i];
    SDL_SetAppMetadata("Wipeout Track Editor", "1.0", "local.wipeout.trackeditor"); if (!SDL_Init(SDL_INIT_VIDEO)) throw Error(SDL_GetError()); SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2); SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE); SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG); SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    float ds = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()); SDL_Rect use{0, 0, 1280, 800}; SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &use); if (ds <= 0) ds = 1; int W = std::min(int(1380*ds), std::max(800, use.w - 40)), H = std::min(int(860*ds), std::max(560, use.h - 60)); if (!script.empty()) { W = 1280; H = 800; }
    window = SDL_CreateWindow("Wipeout Track Editor", W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (script.empty() ? 0 : SDL_WINDOW_NOT_FOCUSABLE)); if (!window) throw Error(std::string("The editor needs OpenGL 3.2. ") + SDL_GetError()); SDL_SetWindowMinimumSize(window, 800, 560);
    SDL_GLContext ctx = SDL_GL_CreateContext(window); if (!ctx) throw Error(std::string("The editor needs a graphics driver with OpenGL 3.2. ") + SDL_GetError()); bool vsync = SDL_GL_SetSwapInterval(1); Renderer::setup();
    IMGUI_CHECKVERSION(); ImGui::CreateContext(); auto &io = ImGui::GetIO(); io.IniFilename = nullptr; io.ConfigMacOSXBehaviors = false; if (SDL_GetPathInfo((resources + "ui.ttf").c_str(), nullptr)) io.Fonts->AddFontFromFileTTF((resources + "ui.ttf").c_str()); ImGui_ImplSDL3_InitForOpenGL(window, ctx); ImGui_ImplOpenGL3_Init("#version 150"); style(wantedScale());
    if (!file.empty()) openFile(file); Uint64 last = SDL_GetTicksNS(), began = SDL_GetTicks(); std::string title;
    while (!quitting) {
        SDL_Event e; bool hidden = SDL_GetWindowFlags(window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED); if (script.empty() && (hidden || !focused)) SDL_WaitEventTimeout(nullptr, hidden ? 200 : 40);     // rest while another program is in front
        play(SDL_GetTicks() - began);
        while (SDL_PollEvent(&e)) { ImGui_ImplSDL3_ProcessEvent(&e); switch (e.type) {
            case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: if (asks.empty()) orLose([] { quitting = true; }); break; case SDL_EVENT_KEY_DOWN: keyDown(e.key); break; case SDL_EVENT_KEY_UP: keys.erase(e.key.scancode); break; case SDL_EVENT_WINDOW_FOCUS_LOST: if (script.empty()) { focused = false; keys.clear(); } break; case SDL_EVENT_WINDOW_FOCUS_GAINED: focused = true; break;
            case SDL_EVENT_DROP_FILE: { std::string f = e.drop.data; orLose([f] { openFile(f); }); break; } case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: style(wantedScale()); break; case SDL_EVENT_GAMEPAD_ADDED: if (auto g = SDL_OpenGamepad(e.gdevice.which)) gamepads.push_back(g); break; case SDL_EVENT_GAMEPAD_REMOVED: std::erase_if(gamepads, [&](SDL_Gamepad *g) { if (SDL_GetGamepadID(g) != e.gdevice.which) return false; SDL_CloseGamepad(g); return true; }); break; } }
        pollDialogs(); drive.poll(); if (hidden && script.empty()) continue;
        Uint64 now = SDL_GetTicksNS(); double dt = std::min(0.05, double(now - last)/1e9); last = now; ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame(); frame(dt); ImGui::Render();
        int w, h; SDL_GetWindowSizeInPixels(window, &w, &h); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); if (!shot.empty()) { screenshot(shot, w, h); shot.clear(); } SDL_GL_SwapWindow(window); if (!vsync) SDL_DelayPrecise(8000000);
        std::string name = ed.path.empty() ? ed.empty() ? "" : ed.doc.name : ed.path.substr(ed.path.find_last_of("/\\") + 1), t = (ed.changed ? "* " : "") + (name.empty() ? "" : name + " - ") + "Wipeout Track Editor"; if (t != title) SDL_SetWindowTitle(window, (title = t).c_str());
    }
    drive.stop(); return 0;
} catch (std::exception &e) { fprintf(stderr, "%s\n", e.what()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Wipeout Track Editor", e.what(), window); return 1; }
