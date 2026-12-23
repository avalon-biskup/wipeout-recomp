// The game's own files: track geometry, scenery objects, texture archives.
#include "editor.h"
#include <SDL3/SDL.h>
#include <cstring>

I3 i3(V3 p) { auto f = [](double v) { return int(std::round(clamp(v, -1e9, 1e9))); }; return {f(p.x), f(p.y), f(p.z)}; }
Bytes load(const std::string &path) {
    size_t n = 0; void *p = SDL_LoadFile(path.c_str(), &n); if (!p) throw Error("Cannot read " + path + ": " + SDL_GetError());
    Bytes b((u8 *)p, (u8 *)p + n); SDL_free(p); return b;
}
void save(const std::string &path, const Bytes &b) {
    std::string t = path + ".new"; static const u8 none = 0;
    if (!SDL_SaveFile(t.c_str(), b.empty() ? &none : b.data(), b.size()) || !SDL_RenamePath(t.c_str(), path.c_str())) { std::string e = SDL_GetError(); SDL_RemovePath(t.c_str()); throw Error("Cannot write " + path + ": " + e); }
}
static void put16(Bytes &b, int v) { b.push_back(u8(v >> 8)); b.push_back(u8(v)); }
static void put32(Bytes &b, int v) { put16(b, v >> 16); put16(b, v); }
static void set16(Bytes &b, size_t o, int v) { b[o] = u8(v >> 8); b[o+1] = u8(v); }
static void set32(Bytes &b, size_t o, int v) { set16(b, o, v >> 16); set16(b, o+2, v); }

// --- track

TrackMesh TrackMesh::read(const std::function<Bytes(const char *)> &file) {
    TrackMesh m; Reader v(file("TRACK.TRV")), f(file("TRACK.TRF")), s(file("TRACK.TRS")), w(file("TRACK.VEW"));
    for (size_t o = 0; o + 15 < v.d.size(); o += 16) m.verts.push_back({v.s32(o), v.s32(o+4), v.s32(o+8)});
    for (size_t o = 0; o + 19 < f.d.size(); o += 20) {
        Face x; for (int k = 0; k < 4; k++) { x.v[k] = f.s16(o + 2*k); if (x.v[k] < 0 || x.v[k] >= int(m.verts.size())) throw Error("a track surface points at a missing corner"); }
        x.n = {f.s16(o+8), f.s16(o+10), f.s16(o+12)}; x.tile = f.d[o+14]; x.flags = f.d[o+15]; x.rgb = {f.d[o+16], f.d[o+17], f.d[o+18]}; x.pad = f.d[o+19]; m.faces.push_back(x);
    }
    for (size_t o = 0; o + 155 < s.d.size(); o += 156) {
        TrackSection x; x.raw.assign(s.d.begin() + o, s.d.begin() + o + 156); x.junction = s.s32(o); x.prev = s.s32(o+4); x.next = s.s32(o+8); x.centre = {s.s32(o+12), s.s32(o+16), s.s32(o+20)};
        for (int k = 0; k < 15; k++) x.counts[k] = s.s16(o + 0x60 + 2*k);
        for (int k = 0; k < 8; k++) x.near_[k] = s.s16(o + 0x7e + 2*k);
        x.first = s.s16(o+0x8e); x.count = s.s16(o+0x90); x.flags = s.s16(o+0x96); m.sections.push_back(x);
    }
    int n = int(m.sections.size());
    for (auto &x : m.sections) if (x.next < 0 || x.next >= n || x.prev < 0 || x.prev >= n || x.junction >= n || x.first < 0 || x.count < 0 || x.first + x.count > int(m.faces.size())) throw Error("a track section points outside the file");
    // counts are stored by direction then level; the file lists them by level then direction
    size_t p = 0;
    for (auto &x : m.sections) {
        m.view.emplace_back();
        for (int l = 0; l < 3; l++) for (int d = 0; d < 5; d++) {
            int c = x.counts[d*3 + l]; if (c < 0) throw Error("bad visibility list");
            for (int k = 0; k < c; k += 2) { int at = w.s16((p+k)*2), run = w.s16((p+k+1)*2); for (int i = 0; i < run; i++) { if (at < 0 || at >= n) throw Error("bad visibility list"); m.view.back()[l*5+d].push_back(at); at = m.sections[at].next; } }
            p += c;
        }
    }
    return m;
}
/// Number the sections, pack the visibility lists and make the four files.
void TrackMesh::encode(FileSet &out) const {
    Bytes tv, tf, ts, vw;
    for (auto &p : verts) { put32(tv, p.x); put32(tv, p.y); put32(tv, p.z); put32(tv, 0); }
    for (auto &f : faces) { for (int k : f.v) put16(tf, k); for (int k = 0; k < 3; k++) put16(tf, f.n[k]); for (int k : {f.tile, f.flags, int(f.rgb[0]), int(f.rgb[1]), int(f.rgb[2]), int(f.pad)}) tf.push_back(u8(k)); }
    for (size_t i = 0; i < sections.size(); i++) {
        auto &s = sections[i]; int counts[15] = {};
        for (int l = 0; l < 3; l++) for (int d = 0; d < 5; d++) {
            auto &list = view[i][l*5+d]; size_t k = 0;
            while (k < list.size()) { size_t run = 1; while (k + run < list.size() && sections[list[k+run-1]].next == list[k+run]) run++; put16(vw, list[k]); put16(vw, int(run)); counts[d*3+l] += 2; k += run; }
        }
        Bytes r = s.raw; set32(r, 0, s.junction); set32(r, 4, s.prev); set32(r, 8, s.next); for (int k = 0; k < 3; k++) set32(r, 12 + 4*k, s.centre[k]);
        for (int k = 0; k < 15; k++) set16(r, 0x60 + 2*k, counts[k]);
        for (int k = 0; k < 8; k++) set16(r, 0x7e + 2*k, s.near_[k]);
        set16(r, 0x8e, s.first); set16(r, 0x90, s.count); set16(r, 0x96, s.flags); set16(r, 0x98, int(i)); ts.insert(ts.end(), r.begin(), r.end());
    }
    out["TRACK.TRV"] = tv; out["TRACK.TRF"] = tf; out["TRACK.TRS"] = ts; out["TRACK.VEW"] = vw;
}

// --- scenery

I3 SceneObject::vertex(int i) const { size_t o = 0x90 + 8*size_t(i); auto s = [&](int k) { return int(int16_t(raw[o+k] << 8 | raw[o+k+1])); }; return {s(0), s(2), s(4)}; }
V3 SceneObject::world(int i) const { I3 v = vertex(i); return d3({v.x + origin.x, v.y + origin.y, v.z + origin.z}); }
std::optional<SceneObject> SceneObject::moved(V3 o, const std::vector<V3> &vs) const {   // corners are 16-bit offsets from the origin
    SceneObject x = *this; for (int k = 0; k < 3; k++) if (!(std::abs(o[k]) < 2e9)) return {};
    x.origin = {int(std::round(o.x)), int(std::round(o.y)), int(std::round(o.z))}; double ext = 0; V3 c = d3(x.origin);
    for (size_t i = 0; i < vs.size(); i++) { V3 q = vs[i] - c; ext = std::max(ext, ::length(q)); for (int k = 0; k < 3; k++) { double v = std::round(q[k]); if (!(std::abs(v) < 32767)) return {}; set16(x.raw, 0x90 + 8*i + 2*k, int(v)); } }
    for (int k = 0; k < 3; k++) set32(x.raw, 0x54 + 4*k, x.origin[k]);
    int was = int(u32(raw[0x34]) << 24 | raw[0x35] << 16 | raw[0x36] << 8 | raw[0x37]); set32(x.raw, 0x34, std::max(int(std::ceil(ext)), was)); return x;
}
std::vector<SceneObject> parseScenery(const Bytes &data) {
    static const int size[] = {0, 16, 28, 16, 32, 24, 36, 28, 44, 0, 16, 16, 16, 28, 20, 32, 28, 40, 36, 52, 56, 16, 28, 40};
    struct Shape { int corners, tex, uv, colour; bool gouraud; };   // offsets; tex -1: plain
    static const std::map<int, Shape> shapes = {{1, {3,-1,0,8,false}}, {2, {3,6,12,20,false}}, {3, {4,-1,0,8,false}}, {4, {4,8,14,24,false}}, {5, {3,-1,0,8,true}}, {6, {3,6,12,20,true}}, {7, {4,-1,0,8,true}}, {8, {4,8,14,24,true}},
        {12, {3,-1,0,8,false}}, {13, {3,8,14,20,false}}, {14, {4,-1,0,12,false}}, {15, {4,10,16,24,false}}, {16, {3,-1,0,12,true}}, {17, {3,12,18,24,true}}, {18, {4,-1,0,16,true}}, {19, {4,16,22,32,true}}};
    Reader r(data); size_t p = 0; std::vector<SceneObject> out;
    while (p < r.d.size()) {
        int nv = r.s16(p+16), nn = r.s16(p+24), np = r.s16(p+32); if (nv < 0 || nn < 0 || np < 0) throw Error("bad scenery object");
        SceneObject ob; for (size_t k = p; k < p+16 && r.d[k]; k++) ob.name += char(r.d[k]);
        ob.origin = {r.s32(p+0x54), r.s32(p+0x58), r.s32(p+0x5c)}; ob.nverts = nv; size_t q = p + 0x90 + 8*size_t(nv+nn);
        auto corner = [&](size_t o) { int i = r.s16(o); if (i < 0 || i >= nv) throw Error("bad corner in " + ob.name); return i; };
        auto rgb = [&](size_t o) { r.need(o, 4); return std::array<u8, 3>{r.d[o], r.d[o+1], r.d[o+2]}; };
        for (int i = 0; i < np; i++) {
            int t = r.s16(q); if (t <= 0 || t >= int(std::size(size)) || !size[t]) throw Error("unknown scenery shape " + std::to_string(t) + " in " + ob.name);
            size_t b = q + 4;
            if (auto it = shapes.find(t); it != shapes.end()) {
                auto &L = it->second; PolyVertex c[4];
                for (int k = 0; k < L.corners; k++) { c[k].index = corner(b + 2*k); if (L.tex >= 0) { c[k].u = float(r.u8_(b+L.uv+2*k)); c[k].v = float(r.u8_(b+L.uv+2*k+1)); } c[k].rgb = rgb(b + L.colour + (L.gouraud ? 4*k : 0)); }
                int tx = L.tex < 0 ? -1 : r.s16(b+L.tex);
                for (int k : {0, 1, 2}) ob.tris.push_back(c[k]);
                ob.triTex.push_back(tx);
                if (L.corners == 4) { for (int k : {2, 1, 3}) ob.tris.push_back(c[k]); ob.triTex.push_back(tx); }
            } else if (t == 10 || t == 11) ob.sprites.push_back({corner(b), float(r.s16(b+2)), float(r.s16(b+4)), t == 10, r.s16(b+6), rgb(b+8)});
            q += size[t];
        }
        if (q > r.d.size()) throw Error("scenery file ends too early");
        ob.raw.assign(r.d.begin() + p, r.d.begin() + q); out.push_back(std::move(ob)); p = q;
    }
    return out;
}
Bytes encodeScenery(const std::vector<SceneObject> &o) { Bytes b; for (auto &x : o) b.insert(b.end(), x.raw.begin(), x.raw.end()); return b; }

// --- textures

static Picture tim(const Reader &r) {
    int type = int(r.le32(4)), mode = type & 7; size_t o = 8; std::vector<u32> pal;
    auto colour = [](int c) -> u32 { if (!c) return 0; auto e = [](int v) { return u32((v & 31) * 255 / 31); }; return e(c) | e(c >> 5) << 8 | e(c >> 10) << 16 | 0xff000000; };
    if (type & 8) { size_t len = size_t(r.le32(o)), n = size_t(r.le16(o+8)) * r.le16(o+10); for (size_t i = 0; i < n; i++) pal.push_back(colour(r.le16(o+12+2*i))); o += len; }
    int w16 = r.le16(o+8), h = r.le16(o+10), w = w16 * (mode == 0 ? 4 : mode == 1 ? 2 : 1); size_t b = o + 12; r.need(b, size_t(w16)*h*2); Picture p{w, h, std::vector<u32>(size_t(w)*h)};
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        size_t row = b + size_t(y)*w16*2; u32 &out = p.px[size_t(y)*w+x];
        if (mode == 2) out = colour(r.le16(row + 2*x)); else { size_t v = mode == 0 ? r.u8_(row + x/2) >> (x & 1 ? 4 : 0) & 15 : r.u8_(row + x); if (v >= pal.size()) throw Error("bad palette"); out = pal[v]; }
    }
    return p;
}
/// .CMP: sizes, then LZSS (8K window)
static std::vector<Picture> unpack(const Bytes &data) {
    Reader r(data); int64_t n = r.le32(0); if (n <= 0 || n >= 4096) throw Error("bad texture archive");
    std::vector<size_t> sizes; size_t total = 0; for (int i = 0; i < n; i++) { sizes.push_back(size_t(r.le32(4 + 4*i))); total += sizes.back(); if (total >= 1 << 26) throw Error("bad texture archive"); }
    Bytes out, win(8192); out.reserve(total); size_t w = 1, bit = size_t(4 + 4*n)*8, end = r.d.size()*8;
    auto get = [&](int k) { if (bit + k > end) throw Error("texture archive ends too early"); int v = 0; for (; k; k--, bit++) v = v << 1 | (r.d[bit >> 3] >> (7 - (bit & 7)) & 1); return v; };
    auto put = [&](u8 c) { out.push_back(c); win[w] = c; w = (w+1) & 8191; };
    while (out.size() < total) { if (get(1)) put(u8(get(8))); else { int p = get(13); if (!p) break; int l = get(4) + 3; for (int i = 0; i < l; i++) put(win[(p+i) & 8191]); } }
    if (out.size() < total) throw Error("texture archive is incomplete");
    std::vector<Picture> pics; size_t o = 0; for (size_t s : sizes) { pics.push_back(tim(Reader(Bytes(out.begin() + o, out.begin() + o + s)))); o += s; } return pics;
}
/// LIBRARY.CMP + .TTF: 128x128 road surfaces, each made of 16 pieces
static std::vector<Picture> roadTiles(const std::vector<Picture> &pieces, const Bytes &ttf) {
    Reader r(ttf); std::vector<Picture> out;
    for (size_t t = 0; t < r.d.size()/42; t++) {
        Picture p{128, 128, std::vector<u32>(128*128)};
        for (int k = 0; k < 16; k++) { size_t i = r.u16(t*42 + 2*k); if (i >= pieces.size() || pieces[i].w != 32 || pieces[i].h != 32) throw Error("bad road surface");
            for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) p.px[(k/4*32+y)*128 + k%4*32 + x] = pieces[i].px[y*32+x]; }
        out.push_back(std::move(p));
    }
    return out;
}

// --- an original track

const std::array<Circuit, 7> circuits = {{{1, "Altima VII", 2, 3}, {2, "Karbonis V", 4, 5}, {3, "Terramax", 1, 6}, {4, "Korodera", 12, 7}, {5, "Arridos IV", 8, 11}, {6, "Silverstream", 9, 13}, {7, "Firestar", 10, 14}}};   // and the folders of their two race classes
const int startSection[15] = {0, 27, 27, 27, 16, 16, 27, 16, 16, 16, 27, 16, 16, 16, 27};      // where the game expects the start line, by folder (fixed in the program)
std::string gameFiles;

std::vector<V3> tangents(const std::vector<V3> &p) { // horizontal direction of a closed line of points
    int n = int(p.size()); std::vector<V3> out; for (int i = 0; i < n; i++) { V3 t = p[(i+2) % n] - p[(i-2+n) % n]; t.y = 0; double l = length(t); out.push_back(l > 1e-6 ? t/l : V3{0, 0, 1}); } return out;
}
const Original &Original::get(int slot) {
    static std::map<int, std::unique_ptr<Original>> cache; if (auto &c = cache[slot]) return *c;
    char f[32]; SDL_snprintf(f, sizeof f, "/WIPEOUT/TRACK%02d/", slot); auto rd = [&](const char *n) { return load(gameFiles + f + n); };
    auto o = std::make_unique<Original>(); o->slot = slot; o->mesh = TrackMesh::read(rd); o->objects = parseScenery(rd("SCENE.PRM")); o->sky = parseScenery(rd("SKY.PRM"));
    o->tiles = roadTiles(unpack(rd("LIBRARY.CMP")), rd("LIBRARY.TTF")); o->sceneTex = unpack(rd("SCENE.CMP")); o->skyTex = unpack(rd("SKY.CMP"));
    auto &m = o->mesh; if (m.sections.empty()) throw Error("the track is empty"); int at = 0; do { o->main.push_back(at); at = m.sections[at].next; } while (at != 0 && o->main.size() <= m.sections.size());
    if (at) throw Error("the lap is not closed");
    o->lapPos.assign(m.sections.size(), -1); for (size_t i = 0; i < o->main.size(); i++) o->lapPos[o->main[i]] = int(i);
    for (int i : o->main) {
        std::vector<V3> p; for (int f : o->road(i)) for (int k : {2, 3}) p.push_back(d3(m.verts[m.faces[f].v[k]]));
        if (p.empty()) throw Error("section " + std::to_string(i) + " has no road");
        V3 a = p[0], b = p[0]; for (V3 x : p) for (V3 y : p) if (length2(x-y) > length2(a-b)) { a = x; b = y; }   // the two road corners furthest apart are the edges
        o->row.push_back((a+b)/2); o->halfWidth.push_back(distance(a, b)/2);
    }
    o->tangent = tangents(o->row); return *(cache[slot] = std::move(o));
}
