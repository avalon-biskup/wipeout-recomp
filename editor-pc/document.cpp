#include "document.h"
#include <SDL3/SDL.h>
#include <algorithm>

ControlPoint *Editor::point() { for (auto &p : doc.points) if (p.id == selected) return &p; return nullptr; }
Pad *Editor::pad() { for (auto &p : doc.pads) if (p.id == selectedPad) return &p; return nullptr; }
void Editor::select(const std::string &id) { selected = id; selectedPad.clear(); refreshMarks(); }
void Editor::selectPad(const std::string &id) { selectedPad = id; selected.clear(); refreshMarks(); }
void Editor::open(TrackDoc d, std::string p, bool c) {
    Built b = build(d); doc = savedDoc = std::move(d); path = std::move(p); changed = c; past.clear(); future.clear(); before.reset(); selected.clear(); selectedPad.clear(); softness = doc.fresh ? 0 : 2; shape++; rebuild(); lookDown();
}
void Editor::rebuild() {
    if (doc.points.empty()) { built.reset(); return; }
    try { Built b = build(doc); built = std::move(b); problem.clear(); renderer.show(*built); refreshMarks(); } catch (std::exception &e) { problem = e.what(); }
}
void Editor::change(const char *name, const std::function<void(TrackDoc &)> &f) {
    TrackDoc old = doc, now = doc; f(now); if (now == old) return;
    if (before) { auto &b = *before; if (now.start == old.start) now.start = b.start;      // during a drag, always measure from its beginning
        if (!(now.points == b.points)) for (auto &p : now.pads) for (auto &q : b.pads) if (q.id == p.id) { for (auto &r : old.pads) if (r.id == p.id && r.at == p.at) { p.at = q.at; break; } break; }
        keepPlaces(now, b); } else keepPlaces(now, old);
    doc = std::move(now); rebuild(); if (!before) record(std::move(old), name);
}
void Editor::grab() { if (!before) before = doc; }
void Editor::release(const char *name) { if (!before) return; TrackDoc b = std::move(*before); before.reset(); if (!(b == doc)) record(std::move(b), name); }
void Editor::record(TrackDoc old, const char *name) { past.push_back({std::move(old), name}); if (past.size() > 300) past.erase(past.begin()); future.clear(); changed = true; }
void Editor::step(std::vector<Step> &from, std::vector<Step> &to) {
    if (from.empty() || before) return; Step s = std::move(from.back()); from.pop_back(); to.push_back({doc, s.name}); doc = std::move(s.doc); changed = !(doc == savedDoc);
    if (!point()) selected.clear(); if (!pad()) selectedPad.clear(); rebuild();
}

void Editor::movePoint(const std::string &id, V3 p) {
    change("Move Point", [&](TrackDoc &d) { int n = int(d.points.size()), i = 0; while (i < n && d.points[i].id != id) i++; if (i == n) return; V3 m = p - d.points[i].pos; int r = std::min(int(softness), (n-1)/2); d.points[i].pos = rounded(p);
        for (int k = 1; k <= r; k++) { double w = 0.5*(1 + std::cos(PI*k/(r+1))); for (int j : {(i+k) % n, (i-k+n) % n}) d.points[j].pos = rounded(d.points[j].pos + m*w); } });
}
void Editor::editPoint(const char *name, const std::function<void(ControlPoint &)> &f) { change(name, [&](TrackDoc &d) { for (auto &p : d.points) if (p.id == selected) f(p); }); }
void Editor::editPad(const char *name, const std::function<void(Pad &)> &f) { change(name, [&](TrackDoc &d) { for (auto &p : d.pads) if (p.id == selectedPad) f(p); }); }
void Editor::addPoint(double row) {
    if (!built) return; V3 p = built->at(row).p; std::string id;
    change("Add Point", [&](TrackDoc &d) {
        if (d.fresh) { // between the two points whose stretch of road this is
            int n = int(d.points.size()), best = 0; double N = double(built->row.size()); std::vector<double> at; for (auto &q : d.points) at.push_back(nearestRow(q.pos));
            for (int i = 0; i < n; i++) { double e = at[(i+1) % n] - at[i], x = row - at[i]; if (e <= 0) e += N; if (x < 0) x += N; if (x < e) { best = i; break; } }
            auto &a = d.points[best], &c = d.points[(best+1) % n]; ControlPoint q{newId(), rounded(p), (a.width+c.width)/2, (a.bank+c.bank)/2, 0}; id = q.id; d.points.insert(d.points.begin() + best+1, q);
        } else {
            for (auto &q : d.points) if (std::abs(q.key - row) < 1) return;
            V3 c = reshapedCentre(d, row); auto &s = d.points; auto less = [](auto &a, auto &b) { return a.key < b.key; }; std::stable_sort(s.begin(), s.end(), less); int n = int(s.size()), i = n-1; for (int k = 0; k < n; k++) if (s[k].key < row) i = k;
            ControlPoint q{newId(), rounded(c), (s[i].width+s[(i+1) % n].width)/2, (s[i].bank+s[(i+1) % n].bank)/2, row}; id = q.id; s.push_back(q); std::stable_sort(s.begin(), s.end(), less); } });
    if (!id.empty()) select(id);
}
void Editor::addNext() { // halfway to the next point
    auto *p = point(); if (!p || !built) return; double r = rowOf(*p), N = double(built->row.size()), n = INFINITY, first = INFINITY; for (auto &q : doc.points) { double s = rowOf(q); first = std::min(first, s); if (s > r + 0.5) n = std::min(n, s); }
    if (n == INFINITY) n = first + N; addPoint(std::fmod(std::round(std::fmod((r+n)/2, N)), N));
}
void Editor::deleteSelection() {
    if (!selected.empty()) { if (doc.points.size() <= 4) return; auto id = selected; change("Delete Point", [&](TrackDoc &d) { std::erase_if(d.points, [&](auto &p) { return p.id == id; }); }); select(""); }
    else if (!selectedPad.empty()) { auto id = selectedPad; change("Delete Pad", [&](TrackDoc &d) { std::erase_if(d.pads, [&](auto &p) { return p.id == id; }); }); selectPad(""); }
}
double Editor::viewRow() const { if (riding) return rideRow; auto &c = renderer.camera; V3 f = c.forward(); double d = f.y > 0.05 ? std::min(40000.0, std::max(0.0, -c.pos.y)/f.y) : 9000; return nearestRow(c.pos + f*d); }   // the row now in view: where new pads go
void Editor::addPad(Kind k, Side s) {
    if (!built) return; double N = double(built->row.size()), r = std::fmod(viewRow() + (riding ? 8 : 0), N); Pad p{newId(), k, s, std::min(0.999999, (std::floor(r) + 0.5)/N), k == BOOST ? 2 : 1};
    change("Add Pad", [&](TrackDoc &d) { d.pads.push_back(p); std::stable_sort(d.pads.begin(), d.pads.end(), [](auto &a, auto &b) { return a.at < b.at; }); }); selectPad(p.id);
}
void Editor::startHere() { if (!built) return; double N = double(built->row.size()), r = std::round(viewRow()), now = built->start; change("Move Start Line", [&](TrackDoc &d) { if (d.fresh) d.start = r/N; else { double s = (r - (now - d.start*N))/N; d.start = s - std::floor(s); } }); }

// --- places

double Editor::nearestRow(V3 p, bool flat) const {
    if (!built) return 0; auto &row = built->row; int n = int(row.size()); auto d2 = [&](V3 a) { V3 d = p - a; if (flat) d.y = 0; return length2(d); };
    int i = 0; double best = INFINITY, at = 0; for (int k = 0; k < n; k++) if (double d = d2(row[k]); d < best) { best = d; i = k; } at = i;
    for (int k : {i-1, i}) { V3 a = row[(k+n) % n], q = row[(k+1) % n] - a, v = p - a; if (flat) v.y = 0; double t = clamp(dot(v, q)/std::max(1.0, length2(q)), 0.0, 1.0), e = d2(a + q*t); if (e < best) { best = e; at = k + t; } }
    return at < 0 ? at + n : at >= n ? at - n : at;
}
V3 Editor::padPlace(const Pad &p) const { auto q = built->at(std::floor(p.at*double(built->row.size())) + p.length/2.0); return q.p + q.r*(p.side == LEFT ? -q.half/2 : q.half/2); }
void Editor::lookDown() {
    if (!built) return; riding = false; V3 lo = built->row[0], hi = lo; for (V3 p : built->row) for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); }
    V3 c = (lo+hi)/2; double s = std::max(hi.x-lo.x, hi.z-lo.z); auto &cam = renderer.camera; cam.pos = c + V3{0, -s*0.62, -s*0.72}; cam.look(c - cam.pos); cam.roll = 0; refreshMarks();
}
void Editor::ride(double row) { if (!built) return; int N = int(built->row.size()); rideRow = row >= 0 ? row : (built->start - 8 + N) % N; rideSide = 0; riding = true; refreshMarks(); }
void Editor::goTo(double row) {
    if (!built) return; if (riding) { rideRow = row; return; } auto &c = renderer.camera; c = seat(*built, row - 5 + double(built->row.size()), 0); c.pos.y -= 1800; c.roll = 0; c.look(built->at(row).p - c.pos); refreshMarks();
}
void Editor::refreshMarks() { // far points stay large enough to grab
    std::vector<Mark> m; if (!built) { renderer.marks(m); return; }
    if (showPoints && !riding) for (auto &p : doc.points) { bool on = p.id == selected; double up = on ? 2600 : 2200; m.push_back({p.pos - V3{0, up, 0}, std::max(on ? 900.0 : 560.0, distance(p.pos, renderer.camera.pos)*(on ? 0.018 : 0.013)), on ? std::array{1.f, 0.82f, 0.1f} : std::array{0.1f, 0.8f, 1.f}, up}); }
    if (auto *p = pad()) m.push_back({padPlace(*p) - V3{0, 1100, 0}, 420, p->kind == BOOST ? std::array{0.3f, 0.6f, 1.f} : std::array{1.f, 0.35f, 0.3f}, 1100});
    renderer.marks(m);
}
