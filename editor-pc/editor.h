// The track editor for Windows and Linux. Same documents and same tracks as the Mac editor in ../editor, whose code this follows.
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
typedef uint8_t u8; typedef uint32_t u32; typedef std::vector<u8> Bytes; typedef std::map<std::string, Bytes> FileSet;
struct Error : std::runtime_error { using runtime_error::runtime_error; };
constexpr double PI = 3.14159265358979323846;

struct V3 { double x = 0, y = 0, z = 0; double &operator[](int i) { return (&x)[i]; } double operator[](int i) const { return (&x)[i]; } bool operator==(const V3 &) const = default; };
inline V3 operator+(V3 a, V3 b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
inline V3 operator*(V3 a, double k) { return {a.x*k, a.y*k, a.z*k}; }
inline V3 operator/(V3 a, double k) { return {a.x/k, a.y/k, a.z/k}; }
inline V3 operator-(V3 a) { return {-a.x, -a.y, -a.z}; }
inline double dot(V3 a, V3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline double length2(V3 a) { return dot(a, a); }
inline double length(V3 a) { return std::sqrt(length2(a)); }
inline double distance(V3 a, V3 b) { return length(a-b); }
inline V3 cross(V3 a, V3 b) { return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x}; }
inline V3 mix(V3 a, V3 b, double t) { return a + (b-a)*t; }
inline V3 normalize(V3 a) { return a*(1/std::sqrt(length2(a))); }
inline V3 right(V3 t) { return {t.z, 0, -t.x}; }
inline V3 rounded(V3 a) { return {std::round(a.x), std::round(a.y), std::round(a.z)}; }
struct I3 { int x = 0, y = 0, z = 0; int operator[](int i) const { return (&x)[i]; } bool operator==(const I3 &) const = default; };
inline V3 d3(I3 p) { return {double(p.x), double(p.y), double(p.z)}; }
I3 i3(V3 p);
template<class T> T clamp(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }
inline double wrap(double x, double n) { double m = std::fmod(std::fmod(x, n) + n, n); return m; }

// --- gamedata.cpp: the game's own files. Big-endian, except textures.
struct Reader { // bounds-checked
    Bytes d; Reader(Bytes b) : d(std::move(b)) {}
    int u8_(size_t o) const { need(o, 1); return d[o]; }
    int u16(size_t o) const { need(o, 2); return d[o] << 8 | d[o+1]; }
    int s16(size_t o) const { return int16_t(u16(o)); }
    int s32(size_t o) const { need(o, 4); return int(u32(u16(o)) << 16 | u32(u16(o+2))); }
    int le16(size_t o) const { need(o, 2); return d[o] | d[o+1] << 8; }
    int64_t le32(size_t o) const { need(o, 4); return int64_t(le16(o)) | int64_t(le16(o+2)) << 16; }
    void need(size_t o, size_t n) const { if (o > d.size() || d.size() - o < n) throw Error("file ends too early"); }
};
Bytes load(const std::string &path); void save(const std::string &path, const Bytes &);   // whole files; save never leaves half a file

enum { F_ROAD = 1, F_WEAPON_LEFT = 2, F_FLIP = 4, F_WEAPON_RIGHT = 8, F_BOOST = 32, F_PADS = 2 | 8 | 32 };
enum { S_JUMP = 1, S_JUNCTION_END = 8 };
struct Face { std::array<int, 4> v{}; I3 n; int tile = 0, flags = 0; std::array<u8, 3> rgb{}; u8 pad = 0; };   // corners: ahead right, ahead left, behind left, behind right
struct TrackSection { Bytes raw; int junction = -1, prev = 0, next = 0; I3 centre; std::array<int, 15> counts{}; std::array<int, 8> near_{}; int first = 0, count = 0, flags = 0; };   // the fields replace raw's when written
struct TrackMesh {
    std::vector<I3> verts; std::vector<Face> faces; std::vector<TrackSection> sections;
    std::vector<std::array<std::vector<int>, 15>> view;     // per section: lists (level * 5 + direction, in file order) of visible sections
    static TrackMesh read(const std::function<Bytes(const char *)> &file);
    void encode(FileSet &) const;
};
struct PolyVertex { int index = 0; float u = 0, v = 0; std::array<u8, 3> rgb{}; };
struct Sprite { int index; float w, h; bool top; int tex; std::array<u8, 3> rgb; };
struct SceneObject {
    std::string name; Bytes raw; I3 origin; int nverts = 0; std::vector<PolyVertex> tris; std::vector<int> triTex; std::vector<Sprite> sprites;   // three corners per triangle; texture -1: none
    I3 vertex(int i) const; V3 world(int i) const;
    std::optional<SceneObject> moved(V3 origin, const std::vector<V3> &verts) const;   // nothing when it no longer fits the format
};
std::vector<SceneObject> parseScenery(const Bytes &); Bytes encodeScenery(const std::vector<SceneObject> &);
struct Picture { int w = 0, h = 0; std::vector<u32> px; };  // RGBA, 0 = see-through

struct Circuit { int id; const char *name; int venom, rapier; };
extern const std::array<Circuit, 7> circuits; extern const int startSection[15];
enum Kind { BOOST, WEAPON }; enum Side { LEFT, RIGHT };
struct Pad { std::string id; Kind kind = BOOST; Side side = LEFT; double at = 0; int length = 1; bool operator==(const Pad &) const = default; };   // at: share of the lap, 0..<1; length in sections
struct Look { int road = 0; std::optional<std::pair<int, int>> pad[2][2]; };     // what plain road and pads look like: tile, flip
struct Original {
    int slot; TrackMesh mesh; std::vector<SceneObject> objects, sky; std::vector<Picture> tiles, sceneTex, skyTex;
    std::vector<int> main, lapPos; std::vector<V3> row, tangent; std::vector<double> halfWidth;    // main lap: sections in order; middle of the road where each begins. lapPos: -1 on alternate routes
    std::vector<int> road(int section) const; std::vector<Pad> pads() const; Look look() const;
    static const Original &get(int slot);
};
extern std::string gameFiles;       // the folder with WIPEOUT/ in it
std::vector<V3> tangents(const std::vector<V3> &);

// --- track.cpp: what the user edits (TrackDoc) and how it becomes a track the game can load (Built)
std::string newId();
struct ControlPoint { std::string id; V3 pos; double width = 1, bank = 0, key = 0; bool operator==(const ControlPoint &) const = default; };  // bank in degrees, positive: right side down; key: the row of the original lap this point holds
struct TrackDoc {
    int version = 1; std::string name = "My Track"; int circuit = 2; bool rapier = false, fresh = false;   // fresh: a new road, not an original lap reshaped
    std::vector<ControlPoint> points; std::vector<Pad> pads; double start = 0; bool scenery = true, autoBank = true;
    bool operator==(const TrackDoc &) const = default;
    int slot() const;
    static TrackDoc reshape(int circuit), blank(int circuit), parse(const Bytes &);
    std::string json() const;
};
struct Issue { bool blocking; std::string text; int row; };
struct Place { V3 p, t, r; double half; };
struct Built {
    const Original *original; TrackMesh mesh; std::vector<SceneObject> objects;
    std::vector<V3> row, tangent, lateral; std::vector<double> half; std::vector<bool> gap;    // one per section of the lap, in lap order
    int start = 0; std::vector<Issue> issues; double length = 0; int dropped = 0; std::vector<double> pointShare;   // new circuits: where in the lap each point is, 0..<1
    bool canDrive() const { for (auto &i : issues) if (i.blocking) return false; return true; }
    FileSet files() const; Place at(double row) const;
};
Built build(const TrackDoc &); V3 reshapedCentre(const TrackDoc &, double key);
void keepPlaces(TrackDoc &now, const TrackDoc &old);        // a new circuit's start line and pads stay put relative to the points around them

int selfTest(const std::vector<std::string> &args);         // selftest.cpp
