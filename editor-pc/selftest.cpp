// --selftest: the checks of the Mac editor. "--selftest export DIR TRACKFILE" writes a track's game files, "--selftest rewrite IN OUT" opens and saves a document.
#include "editor.h"
#include <cstdio>

static bool same(const FileSet &a, const FileSet &b) { return a == b; }
/// Every link, corner and list is in range and the files read back the same.
static bool sound(const Built &b) {
    auto &m = b.mesh; auto f = b.files(); TrackMesh r = TrackMesh::read([&](const char *n) { return f.at(n); }); FileSet x, y; r.encode(x); m.encode(y); if (!same(x, y) || parseScenery(f.at("SCENE.PRM")).size() != b.objects.size()) return false;
    int i = 0; size_t lap = 0; do { auto &s = m.sections[m.sections[i].next]; if (s.prev != i && !(s.flags & S_JUNCTION_END)) return false; i = m.sections[i].next; lap++; } while (i && lap <= m.sections.size());
    bool jump = false; for (auto &s : m.sections) jump |= s.flags & S_JUMP; if (lap != b.row.size() || !jump) return false;
    for (auto &f : m.faces) if (std::abs(length(d3(f.n)) - 4096) >= 8 || f.tile >= int(b.original->tiles.size())) return false;
    return true;
}
int selfTest(const std::vector<std::string> &a) try {
    if (a.size() == 3 && a[0] == "export") { Built b = build(TrackDoc::parse(load(a[2]))); for (auto &[n, x] : b.files()) save(a[1] + "/" + n, x); printf("%d\n", b.original->slot); return 0; }
    if (a.size() == 3 && a[0] == "rewrite") { auto s = TrackDoc::parse(load(a[1])).json(); save(a[2], Bytes(s.begin(), s.end())); return 0; }
    int bad = 0; auto check = [&](bool ok, const std::string &t) { if (!ok) { bad++; printf("FAILED %s\n", t.c_str()); } };
    for (auto &c : circuits) for (bool rapier : {false, true}) {
        TrackDoc d = TrackDoc::reshape(c.id); d.rapier = rapier; if (rapier) d.pads = Original::get(d.slot()).pads(); Built b = build(d); auto &o = *b.original; std::string name = std::string(c.name) + (rapier ? " Rapier" : " Venom");
        FileSet x; o.mesh.encode(x); x["SCENE.PRM"] = encodeScenery(o.objects); check(same(b.files(), x), name + ": unedited track changes"); check(b.issues.empty(), name + ": original has issues");
        for (size_t k = 0; k < d.points.size(); k += 5) { auto e = d; e.points[k].pos = e.points[k].pos + V3{5000, -2000, 3000}; e.points[k].width = 1.3; e.points[k].bank = 10; e.start = double(k)/double(d.points.size()); check(sound(build(e)), name + ": edit at point " + std::to_string(k)); }
        for (int s = 0; s < 5; s++) { auto e = TrackDoc::blank(c.id); e.rapier = rapier; for (int i = 0; i < int(e.points.size()); i++) e.points[i].pos = e.points[i].pos + V3{std::sin(i*s)*8000, std::cos(i+s)*1500, std::cos(i*s+1)*8000}; e.start = s/5.0; check(sound(build(e)), name + ": new circuit " + std::to_string(s)); }
        auto big = TrackDoc::blank(c.id); for (auto &p : big.points) { p.pos.x *= 3.4; p.pos.z *= 3.4; } check(!build(big).canDrive(), name + ": an overlong circuit is let through");
        auto p = TrackDoc::blank(c.id), q = p; Built was = build(p); V3 s0 = was.at(p.start*double(was.row.size())).p; p.points[6].pos.x -= 30000; keepPlaces(p, q); Built now = build(p); check(distance(now.at(p.start*double(now.row.size())).p, s0) < 1500, name + ": start line drifts");
        auto j = d.json(); check(TrackDoc::parse(Bytes(j.begin(), j.end())) == d, name + ": save and open");
    }
    int refused = 0, tries = 0; auto j = TrackDoc::blank(1).json(); for (size_t n = 0; n < j.size(); n += 7) { tries++; try { TrackDoc::parse(Bytes(j.begin(), j.begin() + n)); } catch (Error &) { refused++; } } check(refused == tries, "a cut-off document is accepted");
    printf(bad ? "%d failed\n" : "all checks passed\n", bad); return bad != 0;
} catch (std::exception &e) { printf("FAILED %s\n", e.what()); return 1; }
