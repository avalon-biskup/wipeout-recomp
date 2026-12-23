// What the user edits (TrackDoc) and how it becomes a track the game can load (Built).
#include "editor.h"
#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstring>
#include <random>
#include <set>
#include <thread>
#include <unordered_map>

static int mod(int a, int n) { return (a % n + n) % n; }
static const V3 UP{0, -1, 0};

// --- the document

std::string newId() { // like the Mac's
    static std::mt19937_64 g{std::random_device{}() ^ (uint64_t(std::random_device{}()) << 32)}; uint64_t a = g(), b = g(); char s[40];
    snprintf(s, sizeof s, "%08X-%04X-4%03X-%04X-%04X%08X", unsigned(a >> 32), unsigned(a >> 16 & 0xffff), unsigned(a & 0xfff), unsigned(b >> 48 & 0x3fff) | 0x8000u, unsigned(b >> 32 & 0xffff), unsigned(b)); return s;
}
int TrackDoc::slot() const { auto &c = circuits[std::max(0, std::min(int(circuits.size()), circuit) - 1)]; return rapier ? c.rapier : c.venom; }
TrackDoc TrackDoc::reshape(int circuit) {
    TrackDoc d; d.circuit = circuit; d.name = std::string(circuits[circuit-1].name) + " remix"; auto &o = Original::get(d.slot()); int M = int(o.main.size()), n = std::max(12, M/12);
    for (int i = 0; i < n; i++) { int k = i*M/n; d.points.push_back({newId(), o.row[k], 1, 0, double(k)}); } d.pads = o.pads(); return d;
}
TrackDoc TrackDoc::blank(int circuit) {
    TrackDoc d; d.circuit = circuit; d.fresh = true; d.name = "New circuit";
    const double shape[][3] = {{0,-30,0}, {0,0,0}, {0,30,-1}, {12,62,-3}, {44,74,-4.5}, {70,52,-5}, {66,18,-3.5}, {88,-12,-3}, {84,-48,-5}, {52,-66,-4}, {20,-62,-1.5}};   // thousands; up is negative
    for (auto &s : shape) d.points.push_back({newId(), {(s[0] - 42)*1000, s[2]*1000 - 2000, s[1]*1000}});
    d.start = 0.1; d.pads = {{newId(), BOOST, LEFT, 0.2, 2}, {newId(), WEAPON, LEFT, 0.35, 1}, {newId(), WEAPON, RIGHT, 0.35, 1}, {newId(), BOOST, RIGHT, 0.6, 2}, {newId(), WEAPON, LEFT, 0.8, 1}, {newId(), WEAPON, RIGHT, 0.8, 1}}; return d;
}
namespace { // just enough JSON
struct Json {
    enum { Null, Bool, Num, Str, Arr, Obj } type = Null; double num = 0; std::string str; std::vector<Json> arr; std::map<std::string, Json> obj;
    const Json &operator[](const char *k) const { auto i = obj.find(k); if (type != Obj || i == obj.end()) bad(); return i->second; }
    [[noreturn]] static void bad() { throw Error("This track file is damaged."); }
    double n() const { if (type != Num) bad(); return num; }
    int i() const { double v = n(); if (v != std::floor(v) || std::abs(v) > 1e9) bad(); return int(v); }
    bool b() const { if (type != Bool) bad(); return num != 0; }
    const std::string &s() const { if (type != Str) bad(); return str; }
    const std::vector<Json> &a() const { if (type != Arr) bad(); return arr; }
};
struct Parser {
    const char *p, *e;
    void ws() { while (p < e && strchr(" \t\r\n", *p) && *p) p++; }
    bool take(char c) { ws(); if (p < e && *p == c) { p++; return true; } return false; }
    void want(char c) { if (!take(c)) Json::bad(); }
    bool word(const char *w) { size_t n = strlen(w); if (size_t(e-p) < n || memcmp(p, w, n)) return false; p += n; return true; }
    unsigned hex() { if (e-p < 4) Json::bad(); unsigned v = 0; auto r = std::from_chars(p, p+4, v, 16); if (r.ptr != p+4) Json::bad(); p += 4; return v; }
    std::string string() {
        want('"'); std::string s;
        for (;;) { if (p >= e) Json::bad(); char c = *p++; if (c == '"') return s; if (c != '\\') { s += c; continue; } if (p >= e) Json::bad(); c = *p++;
            if (c != 'u') { const char *f = strchr("bfnrt", c); s += f && c ? "\b\f\n\r\t"[f - strchr("bfnrt", 'b')] : c; continue; }
            unsigned u = hex(); if (u >= 0xd800 && u < 0xdc00 && word("\\u")) u = 0x10000 + ((u & 0x3ff) << 10) + (hex() & 0x3ff);
            if (u < 0x80) s += char(u); else if (u < 0x800) { s += char(0xc0 | u >> 6); s += char(0x80 | (u & 63)); } else { if (u < 0x10000) s += char(0xe0 | u >> 12); else { s += char(0xf0 | u >> 18); s += char(0x80 | (u >> 12 & 63)); } s += char(0x80 | (u >> 6 & 63)); s += char(0x80 | (u & 63)); } }
    }
    Json value(int depth = 0) {
        if (depth > 16) Json::bad(); ws(); Json j; if (p >= e) Json::bad();
        if (*p == '{') { p++; j.type = Json::Obj; if (take('}')) return j; do { ws(); auto k = string(); want(':'); j.obj[k] = value(depth+1); } while (take(',')); want('}'); }
        else if (*p == '[') { p++; j.type = Json::Arr; if (take(']')) return j; do j.arr.push_back(value(depth+1)); while (take(',')); want(']'); }
        else if (*p == '"') { j.type = Json::Str; j.str = string(); }
        else if (word("true")) { j.type = Json::Bool; j.num = 1; } else if (word("false")) j.type = Json::Bool; else if (word("null")) {}
        else { auto r = std::from_chars(p, e, j.num); if (r.ec != std::errc() || !std::isfinite(j.num)) Json::bad(); p = r.ptr; j.type = Json::Num; }
        return j;
    }
};
std::string num(double v) { char b[40]; auto r = v == std::floor(v) && std::abs(v) < 1e15 ? std::to_chars(b, b+40, (long long)v) : std::to_chars(b, b+40, v); return {b, r.ptr}; }
std::string quoted(const std::string &s) { std::string o = "\""; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if (u8(c) < 32) { char b[8]; snprintf(b, 8, "\\u%04x", c); o += b; } else o += c; } return o + "\""; }
}
TrackDoc TrackDoc::parse(const Bytes &file) {
    Parser ps{(const char *)file.data(), (const char *)file.data() + file.size()}; Json j = ps.value(); ps.ws(); if (ps.p != ps.e) Json::bad();
    TrackDoc d; d.version = j["version"].i(); if (d.version > 1) throw Error("This track was made with a newer version of the editor.");
    d.name = j["name"].s(); d.circuit = j["circuit"].i(); d.rapier = j["rapier"].b(); d.fresh = j["fresh"].b(); d.start = j["start"].n(); d.scenery = j["scenery"].b(); d.autoBank = j["autoBank"].b();
    for (auto &p : j["points"].a()) { auto &q = p["pos"].a(); if (q.size() != 3) Json::bad(); d.points.push_back({p["id"].s(), {q[0].n(), q[1].n(), q[2].n()}, p["width"].n(), p["bank"].n(), p["key"].n()}); }
    for (auto &p : j["pads"].a()) { auto &k = p["kind"].s(), &s = p["side"].s(); if ((k != "boost" && k != "weapon") || (s != "left" && s != "right")) Json::bad(); d.pads.push_back({p["id"].s(), k == "boost" ? BOOST : WEAPON, s == "left" ? LEFT : RIGHT, p["at"].n(), p["length"].i()}); }
    bool ok = d.circuit >= 1 && d.circuit <= int(circuits.size()) && d.points.size() < 2000;
    for (auto &p : d.points) { ok &= p.key >= 0; for (int k = 0; k < 3; k++) ok &= std::abs(p.pos[k]) < 1e8; }
    for (auto &p : d.pads) ok &= p.at >= 0 && p.at < 1 && p.length > 0 && p.length < 200;
    if (ok && !d.fresh) { std::set<double> keys; for (auto &p : d.points) ok &= keys.insert(p.key).second && p.key < double(Original::get(d.slot()).main.size()); }
    if (!ok) Json::bad(); return d;
}
std::string TrackDoc::json() const { // the layout the Mac editor writes
    auto flag = [](bool b) { return b ? "true" : "false"; }; std::string s = "{\n  \"autoBank\" : " + std::string(flag(autoBank)) + ",\n  \"circuit\" : " + num(circuit) + ",\n  \"fresh\" : " + flag(fresh) + ",\n  \"name\" : " + quoted(name) + ",\n  \"pads\" : [";
    for (size_t i = 0; i < pads.size(); i++) { auto &p = pads[i]; s += std::string(i ? "," : "") + "\n    {\n      \"at\" : " + num(p.at) + ",\n      \"id\" : " + quoted(p.id) + ",\n      \"kind\" : \"" + (p.kind == BOOST ? "boost" : "weapon") + "\",\n      \"length\" : " + num(p.length) + ",\n      \"side\" : \"" + (p.side == LEFT ? "left" : "right") + "\"\n    }"; }
    s += "\n  ],\n  \"points\" : [";
    for (size_t i = 0; i < points.size(); i++) { auto &p = points[i]; s += std::string(i ? "," : "") + "\n    {\n      \"bank\" : " + num(p.bank) + ",\n      \"id\" : " + quoted(p.id) + ",\n      \"key\" : " + num(p.key) + ",\n      \"pos\" : [\n        " + num(p.pos.x) + ",\n        " + num(p.pos.y) + ",\n        " + num(p.pos.z) + "\n      ],\n      \"width\" : " + num(p.width) + "\n    }"; }
    return s + "\n  ],\n  \"rapier\" : " + flag(rapier) + ",\n  \"scenery\" : " + flag(scenery) + ",\n  \"start\" : " + num(start) + ",\n  \"version\" : " + num(version) + "\n}";
}

// --- the built track

FileSet Built::files() const { FileSet f; mesh.encode(f); f["SCENE.PRM"] = encodeScenery(objects); return f; }
Place Built::at(double s) const {
    int n = int(row.size()); double m = wrap(s, n); int i = std::min(int(m), n-1), j = (i+1) % n; double f = m - i;
    return {mix(row[i], row[j], f), normalize(mix(tangent[i], tangent[j], f)), mix(lateral[i], lateral[j], f), half[i]*(1-f) + half[j]*f};
}
namespace {
struct Knot { double v[5]; V3 xyz() const { return {v[0], v[1], v[2]}; } };   // x, y, z, width, bank
template<class F> Knot each(F f) { Knot k; for (int i = 0; i < 5; i++) k.v[i] = f(i); return k; }
/// Smooth closed curve through values at increasing keys.
struct Loop {
    std::vector<double> k; std::vector<Knot> v, m; double period;
    Loop(std::vector<double> keys, std::vector<Knot> vals, double P) : k(std::move(keys)), v(std::move(vals)), period(P) {
        int n = int(k.size());
        for (int i = 0; i < n; i++) { if (n < 3) { m.push_back({}); continue; }
            int a = (i-1+n) % n, b = (i+1) % n; double h0 = k[i] - k[a] + (i == 0 ? P : 0), h1 = k[b] - k[i] + (i == n-1 ? P : 0);
            m.push_back(each([&](int c) { double d0 = (v[i].v[c] - v[a].v[c])/h0, d1 = (v[b].v[c] - v[i].v[c])/h1; return (d0*h1 + d1*h0)/(h0+h1); })); }
    }
    Knot at(double x) const {
        int n = int(k.size()); if (n == 1) return v[0]; x = std::fmod(x - k[0], period); if (x < 0) x += period; x += k[0];
        int lo = 0, hi = n; while (hi - lo > 1) { int c = (lo+hi)/2; if (k[c] <= x) lo = c; else hi = c; }
        int j = (lo+1) % n; double h = (j == 0 ? k[0] + period : k[j]) - k[lo], t = (x - k[lo])/h, t2 = t*t, t3 = t2*t;
        return each([&](int c) { return v[lo].v[c]*(2*t3 - 3*t2 + 1) + m[lo].v[c]*((t3 - 2*t2 + t)*h) + v[j].v[c]*(3*t2 - 2*t3) + m[j].v[c]*((t3 - t2)*h); });
    }
};
Knot knot(V3 p, double w, double b) { return {{p.x, p.y, p.z, w, b}}; }

template<class F> void parallel(size_t n, F f) {
    size_t k = std::min<size_t>(n/4, std::max(1u, std::thread::hardware_concurrency())); if (k < 2) { for (size_t i = 0; i < n; i++) f(i); return; }
    std::atomic<size_t> next{0}; std::vector<std::thread> t; auto run = [&] { for (size_t i; (i = next++) < n;) f(i); }; for (size_t i = 1; i < k; i++) t.emplace_back(run); run(); for (auto &x : t) x.join();
}
int64_t cell(int x, int z) { return int64_t(x) << 32 | u32(z); }

/// Quick "which part of the road is this near"
struct RoadIndex {
    const std::vector<V3> &row, &tan; const std::vector<double> &half; std::unordered_map<int64_t, std::vector<int>> grid;
    static int key(double v) { return int(clamp(std::floor(v/8000.0), -1e9, 1e9)); }
    RoadIndex(const std::vector<V3> &r, const std::vector<V3> &t, const std::vector<double> &h) : row(r), tan(t), half(h) { for (int i = 0; i < int(r.size()); i++) for (int x = -1; x <= 1; x++) for (int z = -1; z <= 1; z++) grid[cell(key(r[i].x) + x, key(r[i].z) + z)].push_back(i); }
    int nearest(V3 p) const { int b = 0; double d = INFINITY; for (int i = 0; i < int(row.size()); i++) if (double e = length2(row[i]-p); e < d) { d = e; b = i; } return b; }
    bool blocks(V3 p) const { auto g = grid.find(cell(key(p.x), key(p.z))); if (g == grid.end()) return false; for (int i : g->second) { V3 d = p - row[i]; if (std::abs(dot(d, tan[i])) < 900 && std::abs(dot(d, right(tan[i]))) < half[i] + 300 && d.y < 400 && d.y > -1500) return true; } return false; }
};
const double wallOut = 580, wallUp = 490, spacing = 1530;

std::optional<I3> normal(const TrackMesh &m, const Face &f) { V3 a = d3(m.verts[f.v[0]]), b = d3(m.verts[f.v[1]]), c = d3(m.verts[f.v[2]]), n = cross(b-a, c-a); double l = length(n); if (l < 1) return {}; return i3(n/l*4096); }
void setPad(Face &f, Kind k, int side, const Look &look) {
    f.flags &= ~(F_PADS | F_FLIP); f.flags |= k == BOOST ? F_BOOST : side == 0 ? F_WEAPON_LEFT : F_WEAPON_RIGHT;
    if (auto &t = look.pad[k][side]) { f.tile = t->first; f.flags |= t->second; }
}
}

// --- what an original says about pads

std::vector<int> Original::road(int section) const { auto &s = mesh.sections[section]; std::vector<int> r; for (int f = s.first; f < s.first + s.count; f++) if (mesh.faces[f].flags & F_ROAD) r.push_back(f); return r; }   // the two road faces: left, right
std::vector<Pad> Original::pads() const {
    std::vector<Pad> out; int M = int(main.size());
    for (int side = 0; side < 2; side++) for (Kind kind : {BOOST, WEAPON}) {
        auto on = [&](int i) { auto r = road(main[i % M]); return side < int(r.size()) && (mesh.faces[r[side]].flags & (kind == BOOST ? F_BOOST : F_WEAPON_LEFT | F_WEAPON_RIGHT)); };
        for (int i = 0; i < M;) if (on(i)) { int n = 1; while (i+n < M && on(i+n)) n++; out.push_back({newId(), kind, Side(side), (i+0.5)/M, n}); i += n; } else i++;
    }
    std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return a.at < b.at; }); return out;
}
Look Original::look() const {
    Look l; std::map<int, int> plain, c[2][2];
    for (int i : main) { auto r = road(i); for (int k = 0; k < 2 && k < int(r.size()); k++) { auto &x = mesh.faces[r[k]]; if (int p = x.flags & F_PADS) c[p & F_BOOST ? BOOST : WEAPON][k][x.tile*256 + (x.flags & F_FLIP)]++; else plain[x.tile]++; } }
    auto top = [](const std::map<int, int> &d) { int b = 0, n = -1; for (auto &[k, v] : d) if (v > n) { b = k; n = v; } return b; };
    l.road = top(plain); for (int k = 0; k < 2; k++) for (int s = 0; s < 2; s++) if (!c[k][s].empty()) { int t = top(c[k][s]); l.pad[k][s] = {t >> 8, t & 255}; }
    for (auto &k : l.pad) for (int s = 0; s < 2; s++) if (!k[s] && k[1-s]) k[s] = {k[1-s]->first, k[1-s]->second ^ F_FLIP};
    return l;
}

// --- reshape an original: everything keeps its place relative to the road

namespace {
struct Frame { V3 c0, t0, c1, t1; double w, bank; bool still;
    V3 move(V3 p) const { if (still) return p; V3 o = p - c0; double along = dot(o, t0), lat = dot(o, right(t0))*w, cb = std::cos(bank), sb = std::sin(bank); return c1 + t1*along + right(t1)*(lat*cb - o.y*sb) + V3{0, lat*sb + o.y*cb, 0}; } };
std::vector<Frame> frames(const TrackDoc &doc, const Original &o) {
    int M = int(o.main.size()); auto pts = doc.points; std::stable_sort(pts.begin(), pts.end(), [](auto &a, auto &b) { return a.key < b.key; });
    const std::vector<V3> *ref = &o.row; int v = circuits[doc.circuit-1].venom; if (v != o.slot) { auto &r = Original::get(v).row; if (int(r.size()) == M) ref = &r; }   // the two classes of a circuit can differ a little
    std::vector<double> keys; std::vector<Knot> vals; for (auto &p : pts) { int i = int(p.key) % M; V3 c = mix((*ref)[i], (*ref)[(i+1) % M], p.key - std::floor(p.key)); keys.push_back(p.key); vals.push_back(knot(p.pos - c, p.width, p.bank * PI/180)); }
    Loop loop(keys, vals, M); std::vector<Knot> d; std::vector<V3> c1; for (int i = 0; i < M; i++) { d.push_back(loop.at(i)); c1.push_back(o.row[i] + d[i].xyz()); } auto t1 = tangents(c1);
    std::vector<Frame> f; for (int i = 0; i < M; i++) { double w = std::min(3.0, std::max(0.3, d[i].v[3])), b = d[i].v[4]; bool t = length(d[i].xyz()) < 0.01 && distance(t1[i], o.tangent[i]) < 1e-9; f.push_back({o.row[i], o.tangent[i], c1[i], t1[i], w, b, t && std::abs(w-1) < 1e-9 && std::abs(b) < 1e-9}); }
    return f;
}
/// Move the start line: the game has it at a fixed section number, so the numbers move instead.
void renumber(TrackMesh &m, const std::vector<int> &lap, int shift) {
    int M = int(lap.size()), n = int(m.sections.size()); std::vector<int> to(n); for (int i = 0; i < n; i++) to[i] = i; for (int p = 0; p < M; p++) to[lap[p]] = lap[(p - shift + M) % M];
    auto s = m.sections; auto v = m.view;
    for (int i = 0; i < n; i++) { auto x = m.sections[i]; x.prev = to[x.prev]; x.next = to[x.next]; if (x.junction >= 0) x.junction = to[x.junction]; for (int &k : x.near_) if (k > 0 && k < n) k = to[k]; s[to[i]] = x; auto l = m.view[i]; for (auto &a : l) for (int &k : a) k = to[k]; v[to[i]] = l; }
    m.sections = s; m.view = v;
}
Built reshape(const TrackDoc &doc, const Original &o) {
    int M = int(o.main.size()); auto f = frames(doc, o); bool any = std::any_of(f.begin(), f.end(), [](auto &x) { return !x.still; }); Built b; b.original = &o; b.mesh = o.mesh; auto &m = b.mesh; auto &pos = o.lapPos;
    auto move = [&](V3 p, double s) { s = std::fmod(s, M); int i = std::min(int(s), M-1); double t = s - i; auto &a = f[i]; if (t < 1e-9) return a.move(p); auto &c = f[(i+1) % M]; return a.still && c.still ? p : mix(a.move(p), c.move(p), t); };
    if (any) {
        std::vector<double> bind(m.verts.size(), -1);
        auto take = [&](int sec, double back, double front) { auto &s = m.sections[sec];
            for (int x = s.first; x < s.first + s.count; x++) for (int k = 0; k < 4; k++) { int v = m.faces[x].v[k]; if (bind[v] >= 0) continue; double e = k < 2 ? front : back;
                if (int p = pos[sec]; k < 2 && (s.flags & S_JUMP) && p >= 0) { V3 a = o.row[p], d = o.row[(p+1) % M] - a; e = p + std::min(1.0, std::max(0.0, dot(d3(m.verts[v]) - a, d)/length2(d))); }   // road ends before a gap
                bind[v] = e; }
            s.centre = i3(move(d3(s.centre), (back+front)/2)); };
        std::vector<bool> seen(m.sections.size()); for (int p = 0; p < M; p++) { take(o.main[p], p, p+1); seen[o.main[p]] = true; }
        for (int p = 0; p < M; p++) { // alternate routes slide between the two places they join the lap
            int at = m.sections[o.main[p]].junction; std::vector<int> chain; while (at >= 0 && !seen[at]) { seen[at] = true; chain.push_back(at); at = m.sections[at].next; }
            if (chain.empty() || at < 0 || pos[at] < 0) continue; int q = pos[at]; double a = p+1, e = q < p ? q + M : q, n = double(chain.size()); if (e < a) a = e;
            for (size_t k = 0; k < chain.size(); k++) take(chain[k], a + (e-a)*double(k)/n, a + (e-a)*double(k+1)/n);
        }
        for (int sec = 0; sec < int(m.sections.size()); sec++) if (!seen[sec]) { V3 c = d3(m.sections[sec].centre); int n = 0; for (int i = 1; i < M; i++) if (length2(o.row[i]-c) < length2(o.row[n]-c)) n = i; take(sec, n, n); }
        auto old = m.verts; for (size_t v = 0; v < old.size(); v++) if (bind[v] >= 0) m.verts[v] = i3(move(d3(old[v]), bind[v]));
        for (auto &x : m.faces) if (std::any_of(x.v.begin(), x.v.end(), [&](int v) { return old[v] != m.verts[v]; })) x.n = normal(m, x).value_or(x.n);
    }
    // pads: those still where the original has them keep their look
    auto look = o.look(); std::map<int, std::pair<Kind, int>> want;
    for (auto &p : doc.pads) { int a = int(p.at*M); for (int k = 0; k < std::max(1, p.length); k++) { auto r = o.road(o.main[(a+k) % M]); if (p.side < int(r.size())) want[r[p.side]] = {p.kind, p.side}; } }
    for (int sec : o.main) for (int i : o.road(sec)) { auto &x = m.faces[i]; int have = x.flags & F_PADS; auto w = want.find(i); bool on = w != want.end();
        if (on && have && bool(have & F_BOOST) == (w->second.first == BOOST)) continue;
        if (have) { x.flags &= ~F_PADS; x.tile = look.road; }
        if (on) setPad(x, w->second.first, w->second.second, look); }
    int shift = mod(int(std::round(doc.start*M)), M); if (shift) renumber(m, o.main, shift);
    for (int i = 0; i < M; i++) { auto &x = f[i]; b.row.push_back(x.c1); b.tangent.push_back(x.t1); b.lateral.push_back(right(x.t1)*std::cos(x.bank) + V3{0, std::sin(x.bank), 0}); b.half.push_back(o.halfWidth[i]*x.w); b.gap.push_back(o.mesh.sections[o.main[i]].flags & S_JUMP); }
    b.start = (std::max(0, pos[startSection[o.slot]]) + shift) % M; if (!doc.scenery) return b;
    b.objects = o.objects; if (!any) return b;
    // scenery follows the nearby road, smoothly, so neighbouring pieces stay joined
    auto skin = [&](V3 p) { V3 sum; double w = 0; for (int i = 0; i < M; i += 3) { auto &a = f[i]; double q = std::max(2.25e6, length2(p - a.c0)), k = 1/(q*q); sum = sum + (a.move(p) - p)*k; w += k; } return p + sum/w; };
    std::vector<std::optional<SceneObject>> out(o.objects.size());
    parallel(out.size(), [&](size_t i) { auto &x = o.objects[i]; std::vector<V3> vs; for (int k = 0; k < x.nverts; k++) vs.push_back(skin(x.world(k))); out[i] = x.moved(skin(d3(x.origin)), vs); });
    b.objects.clear(); for (auto &x : out) if (x) b.objects.push_back(std::move(*x)); b.dropped = int(out.size() - b.objects.size()); return b;
}

// --- a new road

/// The original lap from its start line, without the stretches that have nothing beside the road (bridges, big drops); a new road would look unfinished there.
struct Dressed { std::vector<int> rows, home; };    // rows in lap order; for each object its place in `rows`, or -1
const Dressed &dressed(const Original &o) {
    static std::map<int, Dressed> made; if (auto i = made.find(o.slot); i != made.end()) return i->second;
    int M = int(o.main.size()), s0 = std::max(0, o.lapPos[startSection[o.slot]]); RoadIndex idx(o.row, o.tangent, o.halfWidth); std::vector<bool> seen(M);
    const double spots[][2] = {{0.33,0.33}, {0.6,0.2}, {0.2,0.6}, {0.2,0.2}, {0.5,0.5}, {0.5,0}, {0,0.5}};
    std::vector<std::pair<int, std::vector<int>>> hit(o.objects.size());
    parallel(hit.size(), [&](size_t n) { auto &x = o.objects[n]; std::vector<V3> vs; V3 sum; for (int k = 0; k < x.nverts; k++) { vs.push_back(x.world(k)); sum = sum + vs.back(); }
        hit[n].first = idx.nearest(vs.empty() ? d3(x.origin) : sum/double(vs.size()));
        for (size_t i = 0; i + 2 < x.tris.size(); i += 3) { V3 a = vs[x.tris[i].index], b = vs[x.tris[i+1].index], c = vs[x.tris[i+2].index];
            for (auto &s : spots) { double u = s[0], v = s[1]; V3 p = a*(1-u-v) + b*u + c*v; int h = idx.nearest(p); V3 d = p - o.row[h]; double side = std::abs(dot(d, right(o.tangent[h]))); if (side > 1500 && side < 9000 && std::abs(dot(d, o.tangent[h])) < 2500 && d.y > -2500 && d.y < 4000) hit[n].second.push_back(h); } } });
    for (auto &h : hit) for (int r : h.second) for (int k = -2; k <= 2; k++) seen[(r+k+M) % M] = true;
    Dressed d; std::vector<int> place(M, -1); int r = 0;
    while (r < M) { int n = 0; while (r+n < M && !seen[(s0+r+n) % M]) n++;
        if (n >= 10 && r > 20 && r+n < M-20) r += n; else { for (int k = 0; k < std::max(1, n); k++) { place[(s0+r+k) % M] = int(d.rows.size()); d.rows.push_back((s0+r+k) % M); } r += std::max(1, n); } }
    for (auto &h : hit) d.home.push_back(place[h.first]);
    return made[o.slot] = std::move(d);
}
Built generate(const TrackDoc &doc, const Original &o) {
    auto &pts = doc.points; int n = int(pts.size()); std::vector<double> keys{0}; std::vector<Knot> vals;
    for (int i = 0; i < n; i++) { keys.push_back(keys[i] + std::max(1.0, std::sqrt(distance(pts[i].pos, pts[(i+1) % n].pos)))); vals.push_back(knot(pts[i].pos, pts[i].width, pts[i].bank * PI/180)); }
    Loop loop({keys.begin(), keys.end()-1}, vals, keys[n]);
    // walk the curve in equal steps
    int fine = n*64; std::vector<Knot> samp; for (int i = 0; i <= fine; i++) samp.push_back(loop.at(keys[n]*i/fine));
    std::vector<double> d{0}; for (int i = 0; i < fine; i++) d.push_back(d[i] + distance(samp[i].xyz(), samp[i+1].xyz()));
    double len = d[fine]; int N = std::min(4000, std::max(8, int(std::min(1e6, std::round(len/spacing))))), j = 0; Built b; b.original = &o; auto &row = b.row, &tan = b.tangent, &lat = b.lateral; auto &hw = b.half; std::vector<double> bank, width;
    for (int i = 0; i < N; i++) { double x = len*i/N; while (d[j+1] < x) j++; double t = (x - d[j])/std::max(1e-9, d[j+1]-d[j]); Knot k = each([&](int c) { return samp[j].v[c] + (samp[j+1].v[c] - samp[j].v[c])*t; }); row.push_back(k.xyz()); width.push_back(k.v[3]); bank.push_back(k.v[4]); }
    tan = tangents(row);
    if (doc.autoBank) { // lean into curves, as the originals do
        std::vector<double> turn; for (int i = 0; i < N; i++) { V3 a = tan[i], c = tan[(i+3) % N]; turn.push_back(std::max(-0.3, std::min(0.3, 4*(a.z*c.x - a.x*c.z)))); }
        for (int i = 0; i < N; i++) { double s = 0; for (int k = -4; k <= 4; k++) s += turn[(i+k+N) % N]; bank[i] += s/9; } }
    auto sorted = o.halfWidth; std::sort(sorted.begin(), sorted.end()); double half = sorted[o.main.size()/2];
    for (int i = 0; i < N; i++) { lat.push_back(right(tan[i])*std::cos(bank[i]) + V3{0, std::sin(bank[i]), 0}); hw.push_back(half*std::min(2.2, std::max(0.5, width[i]))); }
    int startRow = mod(int(std::round(doc.start*N)), N), S = startSection[o.slot] % N;

    // looks come from the original: the same around the start line, spread over the rest of the lap
    auto look = o.look(); auto &lap = dressed(o); int D = int(lap.rows.size()), keep = 14, rounds = std::max(1, int(double(N - 2*keep)/double(D - 2*keep) + 0.4));   // long circuits go through the original's lap more than once, all but its start
    auto source = [&](int r) { int d = (r - startRow + N) % N; if (d <= keep || d >= N - keep) { if (d > keep) d -= N; return lap.rows[mod(d, D)]; }
        double x = double(d - keep)/double(N - 2*keep)*rounds; int c = std::min(rounds-1, int(x)); return lap.rows[(keep + int((x - c)*double(D - 2*keep))) % D]; };
    auto plain = [&](int i) -> const Face * { auto &s = o.mesh.sections[o.main[i]]; auto *f = &o.mesh.faces[s.first]; return s.count == 4 && !(f[0].flags & 1) && (f[1].flags & 1) && (f[2].flags & 1) && !(f[3].flags & 1) ? f : nullptr; };
    const Face *last = nullptr; for (size_t i = 0; i < o.main.size() && !last; i++) last = plain(int(i)); if (!last) throw Error("This theme has no plain road.");
    std::vector<const Face *> looks; for (int r = 0; r < N; r++) { if (auto f = plain(source(r))) last = f; looks.push_back(last); }

    auto &m = b.mesh; std::map<int, Kind> want; for (auto &p : doc.pads) { int a = int(p.at*N); for (int k = 0; k < std::max(1, p.length); k++) want[((a+k) % N)*2 + p.side] = p.kind; }
    if (5*N >= 32768) throw Error("The circuit is too long for the game.");
    for (int r = 0; r < N; r++) { V3 l = lat[r]; double h = hw[r]; for (V3 p : {row[r] - l*(h+wallOut) + UP*wallUp, row[r] - l*h, row[r], row[r] + l*h, row[r] + l*(h+wallOut) + UP*wallUp}) m.verts.push_back(i3(p)); }
    m.sections.resize(N); m.view.resize(N);
    for (int i = 0; i < N; i++) { // section numbers count from behind the start line
        int r = mod(i - S + startRow, N), a = 5*r, c = 5*((r+1) % N), first = int(m.faces.size());
        for (int k = 0; k < 4; k++) { auto &L = looks[r][k]; Face f; f.v = {c+k+1, c+k, a+k, a+k+1}; f.tile = L.flags & F_PADS ? look.road : L.tile; f.flags = L.flags & ~F_PADS; f.rgb = L.rgb;
            if (k == 1 || k == 2) if (auto p = want.find(r*2 + k-1); p != want.end()) setPad(f, p->second, k-1, look);
            f.n = normal(m, f).value_or(I3{0, -4096, 0}); m.faces.push_back(f); }
        auto w = [&](int k) { return mod(i + k, N); }; auto &s = m.sections[i];
        s.raw.assign(156, 0); s.prev = w(-1); s.next = w(1); s.centre = i3((row[r] + row[(r+1) % N])/2 - V3{0, 122, 0}); s.near_ = {w(3), w(-3), 0, 0, w(7), w(-7), 0, 0}; s.first = first; s.count = 4;
        s.raw[0x19] = 8; s.raw[0x92] = s.raw[0x94] = 127; s.raw[0x93] = s.raw[0x95] = 255; s.flags = i == (S + N*3/4) % N ? S_JUMP : 0;    // the game looks for one
        auto run = [&](int from, int n) { std::vector<int> v; for (int k = 0; k < n; k++) v.push_back(w(from+k)); return v; }; auto both = [&](std::vector<int> x, const std::vector<int> &y) { x.insert(x.end(), y.begin(), y.end()); return x; };
        std::vector<int> all[3] = {run(-2, 4), both(run(-4, 2), run(2, 2)), both(run(-24, 20), run(4, 24))}, ahead[3] = {run(0, 4), run(4, 4), run(8, 24)}, behind[3] = {run(-3, 4), run(-7, 4), run(-24, 17)};
        for (int l = 0; l < 3; l++) { auto *v = &m.view[i][l*5]; v[0] = ahead[l]; v[1] = behind[l]; v[2] = v[3] = v[4] = all[l]; }
    }
    b.gap.assign(N, false); b.start = startRow;
    for (int i = 0; i < n; i++) { double x = keys[i]/keys[n]*fine; int k = std::min(fine-1, int(x)); b.pointShare.push_back((d[k] + (d[k+1]-d[k])*(x - k))/len); }
    if (!doc.scenery) return b;

    // each object goes to the same part of the new lap; whatever would stand on the road is left out
    auto place = [&](double rel, int round) { double k = keep, m = D; // where a dressed row of the original lap comes to lie in the new one
        if (round == 0 && rel <= k) return startRow + rel; if (round == rounds-1 && rel >= m - k) return double(startRow + N) + rel - m;
        return startRow + k + (round + (rel - k)/(m - 2*k))/rounds*double(N - 2*keep); };
    RoadIndex near(row, tan, hw), oldNear(o.row, o.tangent, o.halfWidth); std::vector<std::vector<std::optional<SceneObject>>> placed(o.objects.size());
    parallel(placed.size(), [&](size_t n) { auto &x = o.objects[n]; int rel = lap.home[n]; if (rel < 0) return;
        V3 c = d3(x.origin); std::vector<V3> vs; for (int k = 0; k < x.nverts; k++) vs.push_back(x.world(k)); int away = std::min(rel, D - rel), here = rel <= D/2 ? 0 : rounds-1; placed[n].resize(rounds);
        for (int round = 0; round < rounds; round++) { if (away <= keep && round != here) continue;     // one start line
            // carried by the road around it, each point mostly by the nearest part, so that neighbouring pieces stay joined
            struct Bone { V3 p, t, q, u; }; std::vector<Bone> bones;
            for (int k = -24; k <= 24; k += 2) { int a = lap.rows[mod(rel + k, D)]; double s = wrap(place(rel + k, round), N); int i = std::min(int(s), N-1), j = (i+1) % N; bones.push_back({o.row[a], o.tangent[a], mix(row[i], row[j], s - i), normalize(mix(tan[i], tan[j], s - i))}); }
            auto mv = [&](V3 p) { V3 sum; double w = 0; for (auto &b : bones) { V3 q = p - b.p; double g = std::max(1e6, length2(q)), e = 1/(g*g); sum = sum + (b.q + b.u*dot(q, b.t) + right(b.u)*dot(q, right(b.t)) + V3{0, q.y, 0})*e; w += e; } return sum/w; };
            std::vector<V3> now; for (V3 p : vs) now.push_back(mv(p));
            auto on = [&](const std::vector<V3> &v, const RoadIndex &road) { for (V3 p : v) if (road.blocks(p)) return true; for (size_t i = 0; i + 2 < x.tris.size(); i += 3) if (road.blocks((v[x.tris[i].index] + v[x.tris[i+1].index] + v[x.tris[i+2].index])/3)) return true; return false; };
            if (on(now, near) && !on(vs, oldNear)) continue;
            placed[n][round] = x.moved(mv(c), now); } });
    for (int r = 0; r < rounds; r++) for (auto &p : placed) if (r < int(p.size()) && p[r]) b.objects.push_back(*p[r]);
    for (auto &p : placed) b.dropped += std::none_of(p.begin(), p.end(), [](auto &x) { return bool(x); }); return b;
}

// --- checks

std::set<int> hits(const std::vector<V3> &r, const std::vector<double> &h) { // two parts of the road in the same place
    std::set<int> out; std::unordered_map<int64_t, std::vector<int>> g; int n = int(r.size()); auto key = [&](double v) { return int(std::floor(v/6000)); }; for (int i = 0; i < n; i++) g[cell(key(r[i].x), key(r[i].z))].push_back(i);
    for (int i = 0; i < n; i++) for (int x = -1; x <= 1; x++) for (int z = -1; z <= 1; z++) { auto c = g.find(cell(key(r[i].x) + x, key(r[i].z) + z)); if (c == g.end()) continue;
        for (int j : c->second) if (j > i && std::min(j-i, n-j+i) > 6) { V3 d = r[i]-r[j]; if (std::abs(d.y) < 1300 && std::sqrt(d.x*d.x + d.z*d.z) < h[i] + h[j] + wallOut) { out.insert(i); out.insert(j); } } }
    return out;
}
void check(Built &b, const TrackDoc &doc) {
    auto &r = b.row; auto &o = *b.original; int N = int(r.size()); struct Worst { double v; int at; } steep{0, 0}, tight{INFINITY, 0}, stretch{0, 0};
    auto flat = [](V3 d) { return std::sqrt(d.x*d.x + d.z*d.z); }; auto angle = [](V3 a, V3 c) { return std::abs(std::asin(std::max(-1.0, std::min(1.0, a.z*c.x - a.x*c.z)))); };
    for (int i = 0; i < N; i++) { int j = (i+1) % N; V3 d = r[j] - r[i]; double l = length(d); b.length += l; if (b.gap[i]) continue;
        double h = flat(d), s = std::abs(d.y)/std::max(1.0, h), s0 = 0, rad0 = INFINITY, rad = h/std::max(1e-6, angle(b.tangent[i], b.tangent[j]))/(b.half[i] + wallOut);
        if (!doc.fresh) { V3 e = o.row[j] - o.row[i]; s0 = std::abs(e.y)/std::max(1.0, flat(e)); double k = l/std::max(1.0, length(e)); if (k > stretch.v) stretch = {k, i}; rad0 = length(e)/std::max(1e-6, angle(o.tangent[i], o.tangent[j]))/(o.halfWidth[i] + wallOut); }
        if (s > steep.v && s > s0 + 0.05) steep = {s, i};
        if (rad < tight.v && rad < rad0 - 0.05) tight = {rad, i}; }
    auto add = [&](bool block, std::string t, int i) { b.issues.push_back({block, std::move(t), i}); };
    if (N < 80) add(true, "The circuit is too short: the grid alone needs a long straight. Make it at least " + std::to_string(int(80*spacing/1000)) + " units long.", 0);
    if (N > 775) add(true, "The circuit is too long: " + std::to_string(N) + " sections, and the game takes 775.", 0);   // 777 raced, 790 hung while loading
    if (tight.v < 1) add(true, "A curve is so tight that the road folds over itself.", tight.at); else if (tight.v < 1.8) add(false, "A curve is very tight; ships may hit the wall.", tight.at);
    if (steep.v > 1) add(true, "A slope is too steep.", steep.at); else if (steep.v > 0.55) add(false, "A slope is very steep; ships may lose touch with the road.", steep.at);
    if (stretch.v > 3) add(true, "The road is stretched too far. Move the neighbouring points too, or start a new circuit.", stretch.at); else if (stretch.v > 1.8) add(false, "The road is stretched; its surface will look coarse.", stretch.at);
    double far = 0, side = 0; for (V3 p : r) { side = std::max({side, std::abs(p.x), std::abs(p.z)}); far = std::max({far, side, std::abs(p.y)}); }
    if (far > 400000) add(true, "Part of the circuit is too far from the centre of the map.", 0);
    if (side < 1e8) { std::set<int> old; if (!doc.fresh) old = hits(o.row, o.halfWidth); for (int i : hits(r, b.half)) if (!old.count(i)) { add(true, "Two parts of the road run into each other. Move them apart, or raise one to make a bridge.", i); break; } }
    if (doc.fresh) for (int k = 1; k <= 14; k++) if (dot(b.tangent[b.start], b.tangent[mod(b.start - k, N)]) < 0.94) { add(false, "The grid (just before the start line) is on a curve.", b.start); break; }
}
}
Built build(const TrackDoc &doc) {
    auto &o = Original::get(doc.slot()); if (doc.points.size() < (doc.fresh ? 4 : 1)) throw Error("A circuit needs at least 4 points.");
    Built b = doc.fresh ? generate(doc, o) : reshape(doc, o); check(b, doc); return b;
}
V3 reshapedCentre(const TrackDoc &doc, double key) { auto f = frames(doc, Original::get(doc.slot())); int M = int(f.size()), i = int(key) % M; return mix(f[i].c1, f[(i+1) % M].c1, key - std::floor(key)); }   // middle of the road at a row of the original lap, after the edits
void keepPlaces(TrackDoc &now, const TrackDoc &old) {
    if (!now.fresh || !old.fresh || now.points == old.points || old.points.size() <= 3 || now.points.size() <= 3) return;
    std::map<std::string, double> a, b; auto shares = [](TrackDoc d, auto &out) { d.scenery = false; d.pads.clear(); Built t = build(d); for (size_t i = 0; i < d.points.size(); i++) out.emplace(d.points[i].id, t.pointShare[i]); };
    try { shares(old, a); shares(now, b); } catch (Error &) { return; }
    std::vector<std::string> ids; for (auto &p : old.points) if (b.count(p.id)) ids.push_back(p.id); if (ids.size() < 2) return;
    auto wr = [](double x) { double v = x - std::floor(x); return v < 1 ? v : 0; };
    auto move = [&](double s) { for (size_t i = 0; i < ids.size(); i++) { auto &j = ids[(i+1) % ids.size()]; double a0 = a[ids[i]], b0 = b[ids[i]], la = wr(a[j] - a0), x = wr(s - a0); if (la > 1e-9 && x < la) return wr(b0 + x/la*wr(b[j] - b0)); } return s; };
    if (now.start == old.start) now.start = move(old.start);
    for (auto &p : now.pads) for (auto &q : old.pads) if (q.id == p.id) { if (q.at == p.at) p.at = std::min(0.999999, move(p.at)); break; }
}
