#include "gamedata.h"
#include "miniz/miniz.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <vector>
using std::string, std::vector;

namespace {
constexpr int SECTOR = 2352, CHUNK = SECTOR * 1024;
const char *const programs[2][2] = {{"WIPEGAME.EXE", "b53eebe2b83a15e8bdbc4138919c3c53d7cf5216cf9600cd05f173126bfe565c"}, {"MOVIE.EXE", "de6520edc65a81b94c89e012f0ef6ec91c7e0edcc327fb2cbd4b954e23a47b68"}};
const char *const windows[3] = {"a6dd82d06e79f16b2a49ef1d83b097ba973d6414ab15c77aaec128e9ad75a8cd", "f70b5caa39361cd73fbf4f26192f5fe38c9a1c4299bb3388f0334a2ec0b02efd",
    "d2cf4adafab7707df827e936913ec3e68a4ea1b52df88b0ef16ac1358caed819"};     // D3D.EXE of Wipeout 2097 and XL, WIPEOUT.EXE of the ATI edition
gamedata::Title later(const string &sum) { for (int k = 0; k < 3; k++) if (sum == windows[k]) return (gamedata::Title)(k + 1); return gamedata::First; }     // First: none of them
const vector<string> needed[4] = {{"extracted/WIPEGAME.EXE", "extracted/MOVIE.EXE", "CD/WipeO.bin", "CD/WipeO.cue"}, {"game/D3D.EXE", "game/TRACK01/TRACK.WAD", "game/COMMON/CNTRL.PRM"}, {"game/D3D.EXE", "game/TRACK01/TRACK.WAD", "game/COMMON/CNTRL.PRM"}, {"game/WIPEOUT.EXE", "game/WIPEOUT/TRACK02/TRACK.TRV", "game/WIPEOUT/COMMON/ALLSH.PRM"}};
const string noImage = "Wipeout checks for its original CD, so it needs the CD image with its music: a .cue file and its .bin.";
struct Stopped : ImportError { Stopped() : ImportError("") {} };

string q(const string &s) { return "“" + s + "”"; }
string lower(string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32); return s; }
string upper(string s) { for (char &c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 32); return s; }
size_t slash(const string &p) {
#ifdef _WIN32
    return p.find_last_of("/\\");
#else
    return p.rfind('/');
#endif
}
string parent(const string &p) { size_t s = slash(p); return s == string::npos ? "." : s == 0 ? "/" : p.substr(0, s); }
string stem(const string &p) { string n = gamedata::leaf(p); size_t d = n.rfind('.'); return d == string::npos || !d ? n : n.substr(0, d); }
bool isFile(const string &p) { SDL_PathInfo i; return SDL_GetPathInfo(p.c_str(), &i) && i.type == SDL_PATHTYPE_FILE; }
Sint64 sizeOf(const string &p) { SDL_PathInfo i; return SDL_GetPathInfo(p.c_str(), &i) && i.type == SDL_PATHTYPE_FILE ? (Sint64)i.size : 0; }
vector<string> names(const string &folder) { // sorted, so that the same choice always gives the same result
    vector<string> v; SDL_EnumerateDirectory(folder.c_str(), [](void *u, const char *, const char *n) { ((vector<string> *)u)->push_back(n); return SDL_ENUM_CONTINUE; }, &v);
    for (string &n : v) while (!n.empty() && (n.back() == '/' || n.back() == '\\')) n.pop_back();
    std::sort(v.begin(), v.end()); return v;
}
void makeFolder(const string &p) { if (!SDL_CreateDirectory(p.c_str())) throw ImportError("The folder " + q(p) + " can’t be made: " + SDL_GetError() + "."); }
/// A link goes, what it leads to stays.
void removeAll(const string &p) { if (SDL_RemovePath(p.c_str())) return; for (auto &n : names(p)) removeAll(p + "/" + n); SDL_RemovePath(p.c_str()); }

struct File {
    SDL_IOStream *io; string path;
    File(const string &p, const char *mode) : io(SDL_IOFromFile(p.c_str(), mode)), path(p) { if (!io) throw ImportError(*mode == 'w' ? notWritten() : q(gamedata::leaf(p)) + " can’t be read."); }
    ~File() { if (io) SDL_CloseIO(io); }
    File(const File &) = delete; File &operator=(const File &) = delete;
    string notWritten() const { return q(gamedata::leaf(path)) + " can’t be written: " + SDL_GetError() + ". Is the disk full? The copy needs about 600 MB."; }
    void write(const void *d, size_t n) { if (SDL_WriteIO(io, d, n) != n) throw ImportError(notWritten()); }
    void finish() { auto was = io; io = nullptr; if (!SDL_CloseIO(was)) throw ImportError(notWritten()); }
};
string slurp(const string &p, size_t most) { File f(p, "rb"); if (SDL_GetIOSize(f.io) > (Sint64)most) throw ImportError(q(gamedata::leaf(p)) + " can’t be read."); string s(most, 0); s.resize(SDL_ReadIO(f.io, s.data(), most)); return s; }

string sha256(const string &d) {
    static const Uint32 K[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    Uint32 h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}; auto rr = [](Uint32 x, int n) { return x >> n | x << (32 - n); };
    string m = d + '\x80'; while (m.size() % 64 != 56) m += '\0'; for (int i = 7; i >= 0; i--) m += (char)((Uint64)d.size() * 8 >> (i * 8));
    for (size_t p = 0; p < m.size(); p += 64) {
        Uint32 w[64], v[8]; for (size_t i = 0; i < 16; i++) { auto b = (const Uint8 *)m.data() + p + i * 4; w[i] = (Uint32)b[0] << 24 | (Uint32)b[1] << 16 | (Uint32)b[2] << 8 | b[3]; }
        for (int i = 16; i < 64; i++) w[i] = w[i-16] + (rr(w[i-15], 7) ^ rr(w[i-15], 18) ^ w[i-15] >> 3) + w[i-7] + (rr(w[i-2], 17) ^ rr(w[i-2], 19) ^ w[i-2] >> 10);
        memcpy(v, h, 32);
        for (int i = 0; i < 64; i++) {
            Uint32 a = v[7] + (rr(v[4], 6) ^ rr(v[4], 11) ^ rr(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], b = (rr(v[0], 2) ^ rr(v[0], 13) ^ rr(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int j = 7; j; j--) v[j] = v[j-1]; v[4] += a; v[0] = a + b; }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    string s; for (Uint32 x : h) { char t[9]; SDL_snprintf(t, 9, "%08x", (unsigned)x); s += t; } return s;
}

vector<string> words(const string &line) { vector<string> v; string w; for (char c : line + " ") if (c == ' ' || c == '\t' || c == '\r') { if (!w.empty()) v.push_back(w); w.clear(); } else w += c; return v; }

/// A cue sheet and its files, read as one disc of 2352-byte sectors; or an .iso, which only has the files.
struct Disc {
    struct Part { string path; int start, sectors; }; struct Track { int number; bool audio; int start, end = 0; }; struct Entry { string path; int sector, size; };
    vector<Part> parts; vector<Track> tracks; std::unique_ptr<File> data; bool plain = false;     // plain: 2048 bytes a sector

    explicit Disc(const string &cue) {
        if (gamedata::extension(cue) == "iso") { Sint64 n = sizeOf(cue); if (n <= 16 * 2048 || n > (Sint64)1 << 31) throw ImportError(q(gamedata::leaf(cue)) + " isn’t a CD-ROM image."); plain = true; parts.push_back({cue, 0, (int)(n / 2048)}); data = std::make_unique<File>(cue, "rb"); return; }
        std::map<int, int> gaps; string name = gamedata::leaf(cue), text = slurp(cue, 1 << 20), line; int end = 0; Track open{0, false, 0}; if (text.starts_with("\xef\xbb\xbf")) text.erase(0, 3);
        for (char &c : text) if (c == '\r') c = '\n';
        for (char c : text + "\n") { if (c != '\n') { line += c; continue; }
            auto w = words(line); string l = line; line.clear(); if (w.empty()) continue; string key = upper(w[0]);
            if (key == "FILE") {
                if (upper(w.back()) != "BINARY") throw ImportError("The music of " + q(name) + " is in " + w.back() + " files, which the launcher can’t use. It needs a .cue with .bin files.");
                size_t a = l.find('"'), b = l.rfind('"'); string file; if (a != string::npos && b > a) file = l.substr(a + 1, b - a - 1); else for (size_t i = 1; i + 1 < w.size(); i++) file += (i > 1 ? " " : "") + w[i];
                file = file.substr(file.find_last_of("/\\") + 1); string p = find(file, cue); if (p.empty()) throw ImportError(q(file) + " is missing: it belongs with " + q(name) + ".");
                Sint64 n = sizeOf(p) / SECTOR; if (n > 1000000) n = 0; parts.push_back({p, end, (int)n}); end += (int)n;
            } else if (key == "TRACK" && w.size() >= 3) {
                int n = SDL_atoi(w[1].c_str()); if (n < 1 || n > 99) continue; string mode = upper(w[2]);
                if (mode != "AUDIO" && !mode.ends_with("/2352")) throw ImportError(q(name) + " is a " + mode + " image, which the launcher can’t use. It needs a raw one (2352 bytes a sector).");
                open = {n, mode == "AUDIO", 0};
            } else if (key == "INDEX" && w.size() >= 3 && SDL_atoi(w[1].c_str()) < 2 && open.number && !parts.empty()) {
                int m, s, f; if (SDL_sscanf(w[2].c_str(), "%d:%d:%d", &m, &s, &f) != 3 || m < 0 || s < 0 || f < 0 || m > 99 || s > 99 || f > 99) continue;
                int at = parts.back().start + (m * 60 + s) * 75 + f; if (!SDL_atoi(w[1].c_str())) { gaps[open.number] = at; continue; }
                tracks.push_back({open.number, open.audio, at}); open.number = 0;
            }
        }
        if (tracks.empty() || end <= 16) throw ImportError(q(name) + " doesn’t describe a CD.");
        for (auto &t : tracks) if (t.start >= end) throw ImportError(q(gamedata::leaf(parts[0].path)) + " is incomplete: it is shorter than " + q(name) + " says.");
        for (size_t i = 0; i < tracks.size(); i++) if (i + 1 == tracks.size()) tracks[i].end = end; else { auto &n = tracks[i + 1]; auto g = gaps.find(n.number); tracks[i].end = g == gaps.end() ? n.start : std::min(g->second, n.start); }
        data = std::make_unique<File>(parts[0].path, "rb");
    }
    bool hasMusic() const { return tracks.size() > 1 && std::any_of(tracks.begin(), tracks.end(), [](auto &t) { return t.audio; }); }
    /// The file a cue sheet names; it may have been renamed along with the sheet.
    static string find(const string &name, const string &cue) {
        string d = parent(cue); auto all = names(d); for (auto &n : all) if (lower(n) == lower(name)) return d + "/" + n;
        for (auto &n : all) if (string e = gamedata::extension(n); (e == "bin" || e == "img") && stem(n) == stem(cue)) return d + "/" + n;
        return "";
    }
    string read(int sector, int size) {
        ImportError bad(q(gamedata::leaf(parts[0].path)) + " is damaged or incomplete."); if (size < 0 || sector < 0) throw bad;
        int count = (int)(((Sint64)size + 2047) / 2048); if ((Sint64)sector + count > parts[0].sectors || SDL_SeekIO(data->io, (Sint64)sector * (plain ? 2048 : SECTOR), SDL_IO_SEEK_SET) < 0) throw bad;
        if (plain) { string d((size_t)size, 0); if (SDL_ReadIO(data->io, d.data(), d.size()) != d.size()) throw bad; return d; }
        string raw((size_t)count * SECTOR, 0), out; if (SDL_ReadIO(data->io, raw.data(), raw.size()) != raw.size()) throw bad; out.reserve((size_t)count * 2048);
        for (size_t i = 0; i < (size_t)count; i++) out.append(raw, i * SECTOR + (raw[i * SECTOR + 15] == 2 ? 24 : 16), 2048);
        out.resize((size_t)size); return out;
    }
    /// The files of the data track (ISO 9660).
    vector<Entry> files() {
        string v = read(16, 2048); if (v.compare(1, 5, "CD001")) throw ImportError(q(gamedata::leaf(parts[0].path)) + " isn’t a CD-ROM image."); vector<Entry> found; walk(v, 156, "", 0, found); return found;
    }
    static int u32(const string &d, size_t i) { auto b = (const Uint8 *)d.data() + i; return (int)((Uint32)b[0] | (Uint32)b[1] << 8 | (Uint32)b[2] << 16 | (Uint32)b[3] << 24); }
    void walk(const string &r, size_t at, const string &path, int depth, vector<Entry> &found) {
        int size = u32(r, at + 10); if (depth > 8 || size < 0 || size >= 1 << 22) return; string d = read(u32(r, at + 2), size);
        for (size_t p = 0; p < d.size();) {
            size_t n = (Uint8)d[p]; if (!n) { p = (p / 2048 + 1) * 2048; continue; } if (n < 34 || p + n > d.size() || 33 + (size_t)(Uint8)d[p + 32] > n) return;
            size_t e = p; p += n; string name = d.substr(e + 33, (Uint8)d[e + 32]); if (name.size() == 1 && name[0] < 2) continue;
            name = upper(name.substr(0, name.find(';'))); if (name.empty() || name[0] == '.' || std::any_of(name.begin(), name.end(), [](char c) { return (Uint8)c < 32 || strchr("/\\:*?\"<>|", c); })) continue;
            if (d[e + 25] & 2) walk(d, e, path + name + "/", depth + 1, found); else if (!name.ends_with(".SWP")) /* 2097 and XL list their music again, as files that lie in the sound tracks */ found.push_back({path + name, u32(d, e + 2), u32(d, e + 10)});
        }
    }
    /// music/track02.cdda and so on: the sound alone, 44100 times a second two 16-bit numbers.
    void writeMusic(const string &folder, const std::function<void(size_t)> &did) {
        makeFolder(folder); vector<char> b(CHUNK);
        for (auto &t : tracks) if (t.audio) {
            char n[40]; SDL_snprintf(n, sizeof n, "/track%02d.cdda", t.number); File out(folder + n, "wb");
            for (auto &p : parts) if (p.start < t.end && p.start + p.sectors > t.start) {
                int from = std::max(t.start, p.start), to = std::min(t.end, p.start + p.sectors); File in(p.path, "rb"); SDL_SeekIO(in.io, (Sint64)(from - p.start) * SECTOR, SDL_IO_SEEK_SET);
                for (Sint64 left = (Sint64)(to - from) * SECTOR; left;) { size_t k = (size_t)std::min<Sint64>(left, CHUNK); if (SDL_ReadIO(in.io, b.data(), k) != k) throw ImportError(q(gamedata::leaf(p.path)) + " can’t be read to its end."); out.write(b.data(), k); left -= (Sint64)k; did(k); }
            }
            out.finish(); }
    }
    double bytes() const { double n = 0; for (auto &p : parts) n += (double)p.sectors * SECTOR; return n; }
    /// CD/WipeO.bin and its cue sheet; a file for each track becomes one.
    void write(const string &folder, const std::function<void(size_t)> &did) {
        makeFolder(folder); File out(folder + "/WipeO.bin", "wb"); vector<char> b(CHUNK);
        for (auto &p : parts) { File in(p.path, "rb"); for (Sint64 left = (Sint64)p.sectors * SECTOR; left;) {
            size_t n = (size_t)std::min<Sint64>(left, CHUNK); if (SDL_ReadIO(in.io, b.data(), n) != n) throw ImportError(q(gamedata::leaf(p.path)) + " can’t be read to its end."); out.write(b.data(), n); left -= (Sint64)n; did(n); } }
        out.finish(); string cue = "FILE \"WipeO.bin\" BINARY\n";
        for (auto &t : tracks) { char l[99]; SDL_snprintf(l, sizeof l, "   TRACK %d %s\n   INDEX 1 %02d:%02d:%02d\n", t.number, t.audio ? "AUDIO" : "MODE1/2352", t.start / 4500, t.start / 75 % 60, t.start % 75); cue += l; }
        File c(folder + "/WipeO.cue", "wb"); c.write(cue.data(), cue.size()); c.finish();
    }
};

/// Takes only what can be a CD image out of a zip, and nothing that leads out of the folder.
void unzip(const string &archive, const string &folder, const std::function<void(double)> &did) {
    string name = gamedata::leaf(archive); File in(archive, "rb"); mz_zip_archive z = {}; z.m_pIO_opaque = in.io;
    z.m_pRead = [](void *u, mz_uint64 at, void *b, size_t n) -> size_t { auto io = (SDL_IOStream *)u; return SDL_SeekIO(io, (Sint64)at, SDL_IO_SEEK_SET) < 0 ? 0 : SDL_ReadIO(io, b, n); };
    Sint64 size = SDL_GetIOSize(in.io); if (size < 1 || !mz_zip_reader_init(&z, (mz_uint64)size, 0)) throw ImportError(q(name) + " can’t be unpacked: it is damaged, or not a .zip.");
    std::unique_ptr<mz_zip_archive, void (*)(mz_zip_archive *)> guard(&z, [](mz_zip_archive *a) { mz_zip_reader_end(a); });
    vector<std::pair<mz_uint, string>> take; double all = 0, done = 0; bool whole = false, sheet = false;      // whole: a zipped installation of 2097 or XL, which has no CD image
    for (mz_uint i = 0, n = mz_zip_reader_get_num_files(&z); i < n; i++) { mz_zip_archive_file_stat s; if (!mz_zip_reader_file_stat(&z, i, &s)) continue; string p = s.m_filename; whole |= upper(gamedata::leaf(p)) == "D3D.EXE"; sheet |= gamedata::extension(p) == "cue"; } whole &= !sheet;
    for (mz_uint i = 0, n = mz_zip_reader_get_num_files(&z); i < n; i++) {
        mz_zip_archive_file_stat s; if (!mz_zip_reader_file_stat(&z, i, &s) || s.m_is_directory) continue;
        string p = s.m_filename, e = gamedata::extension(p), up = upper(gamedata::leaf(p)); if (!whole && e != "cue" && e != "bin" && e != "img" && e != "iso" && up != "WIPEGAME.EXE") continue;
        for (char &c : p) if (c == '\\') c = '/'; else if ((Uint8)c < 32 || strchr(":*?\"<>|", c)) c = '_';
        if (p[0] == '/' || ("/" + p + "/").find("/../") != string::npos) throw ImportError(q(name) + " can’t be unpacked: it has unsafe paths.");
        if (s.m_is_encrypted) throw ImportError(q(name) + " is locked with a password. Unpack it first, then choose the folder.");
        if (!s.m_is_supported) throw ImportError(q(name) + " is packed in a way the launcher can’t read. Unpack it first, then choose the folder.");
        if (up == "WIPEGAME.EXE") { File f(folder + "/" + gamedata::leaf(p), "wb"); continue; }     // its name is enough
        take.push_back({i, p}); all += (double)s.m_uncomp_size;
    }
    for (auto &[i, p] : take) {
        makeFolder(parent(folder + "/" + p)); File out(folder + "/" + p, "wb"); struct Sink { File *f; const std::function<void(double)> *did; double *done, all; string error; bool stopped; } sink{&out, &did, &done, all, "", false};
        bool ok = mz_zip_reader_extract_to_callback(&z, i, [](void *u, mz_uint64, const void *b, size_t n) -> size_t { auto s = (Sink *)u;     // (no C++ error may pass through C)
            try { s->f->write(b, n); *s->done += (double)n; (*s->did)(*s->done / std::max(1., s->all)); return n; } catch (Stopped &) { s->stopped = true; } catch (std::exception &x) { s->error = x.what(); } return 0; }, &sink, 0);
        if (sink.stopped) throw Stopped(); if (!sink.error.empty()) throw ImportError(sink.error); if (!ok) throw ImportError(q(name) + " can’t be unpacked: " + q(gamedata::leaf(p)) + " in it is damaged.");
        out.finish();
    }
}

struct Search { vector<string> cues, isos, installed; string other; bool game = false; };
void search(const string &folder, int depth, Search &s, const std::function<void()> &tick) {
    tick(); for (auto &n : names(folder)) {
        if (n[0] == '.' || n.starts_with("import-")) continue; string p = folder + "/" + n, e = gamedata::extension(n);
        if (gamedata::isDirectory(p)) { if (depth < 6) search(p, depth + 1, s, tick); }
        else if (e == "cue") s.cues.push_back(p); else if (e == "iso") s.isos.push_back(p); else if (e == "bin" || e == "img") { if (s.other.empty()) s.other = n; } else if (upper(n) == "WIPEGAME.EXE") s.game = true; else if (upper(n) == "D3D.EXE" || upper(n) == "WIPEOUT.EXE") s.installed.push_back(folder);
    }
}

struct Found { gamedata::Title title; std::unique_ptr<Disc> disc; vector<Disc::Entry> files; string folder; };       // a disc, or the folder of an installed game
/// The path of a file whose name may be in other letters; empty: not there.
string inside(const string &folder, const string &path) { string at = folder, part; for (char c : path + "/") { if (c != '/') { part += c; continue; } string hit; for (auto &n : names(at)) if (upper(n) == part) hit = n; if (hit.empty()) return ""; at += "/" + hit; part.clear(); } return at; }

/// Which game a disc has; `c` is what the user knows it by.
gamedata::Title identify(Disc &disc, vector<Disc::Entry> &files, const string &c) {
    auto file = [&](const string &n) { return std::find_if(files.begin(), files.end(), [&](auto &e) { return e.path == n; }); };
    if (file("WIPEGAME.EXE") != files.end()) {
        for (auto &[program, sum] : programs) if (auto e = file(program); e == files.end() || sha256(disc.read(e->sector, e->size)) != sum)
            throw ImportError(c + " is another version of Wipeout (" + program + " differs). This launcher only runs the version it was built from.");
        if (!disc.hasMusic()) throw ImportError(c + " has no music tracks. " + noImage); return gamedata::First; }
    if (auto e = file("D3D.EXE"); e != files.end()) {
        auto t = later(sha256(disc.read(e->sector, e->size)));
        if (t == gamedata::First) throw ImportError(c + " is another version of Wipeout 2097 or XL (D3D.EXE differs). This launcher only runs the versions it was built from.");
        for (auto &n : needed[t]) if (file(n.substr(5)) == files.end()) throw ImportError(c + " is damaged or incomplete."); return t; }
    if (auto e = file("WIPEOUT/WIPEOUT.EXE"); e != files.end()) {
        if (later(sha256(disc.read(e->sector, e->size))) != gamedata::ATI) throw ImportError(c + " is another version of Wipeout’s ATI 3D Rage edition (WIPEOUT.EXE differs). This launcher only runs the version it was built from.");
        for (auto &n : needed[gamedata::ATI]) if (file("WIPEOUT/" + n.substr(5)) == files.end()) throw ImportError(c + " is damaged or incomplete.");
        std::erase_if(files, [](auto &x) { return !x.path.starts_with("WIPEOUT/"); }); for (auto &x : files) x.path.erase(0, 8); return gamedata::ATI; }     // the rest of that disc is its installer
    for (auto &e : files) if (e.path.starts_with("CORPORAT/")) throw ImportError(c + " is the press CD of Wip3out: pictures, music and texts for magazines, without the game.");
    throw ImportError(c + " isn’t a CD of Wipeout, Wipeout 2097 or Wipeout XL.");
}
Found findDisc(const string &place, const string &name, const std::function<void()> &tick) {
    Search s;
    if (gamedata::isDirectory(place)) search(place, 0, s, tick);
    else if (!isFile(place)) throw ImportError(q(name) + " isn’t there any more.");
    else if (gamedata::extension(place) == "cue") s.cues = {place};
    else { // the image itself: the cue sheet beside it
        if (gamedata::extension(place) == "iso") s.isos = {place}; s.other = gamedata::leaf(place); string d = parent(place);
        for (auto &n : names(d)) if (gamedata::extension(n) == "cue") { string text; try { text = lower(slurp(d + "/" + n, 1 << 20)); } catch (ImportError &) {} if (stem(n) == stem(place) || text.find(lower(s.other)) != string::npos) s.cues.push_back(d + "/" + n); }
    }
    string why; s.cues.insert(s.cues.end(), s.isos.begin(), s.isos.end());
    for (auto &cue : s.cues) try {
        tick(); Found f{gamedata::First, std::make_unique<Disc>(cue), {}, ""}; f.files = f.disc->files(); f.title = identify(*f.disc, f.files, q(gamedata::leaf(cue))); return f;
    } catch (Stopped &) { throw; } catch (ImportError &e) { if (why.empty()) why = e.what(); }
    for (auto &folder : s.installed) try {
        tick(); string p = inside(folder, "D3D.EXE"); bool old = p.empty(); auto t = later(sha256(slurp(old ? inside(folder, "WIPEOUT.EXE") : p, 1 << 24))); if (t == gamedata::First && old) continue;       // some other program
        if (t == gamedata::First) throw ImportError(q(name) + " has another version of Wipeout 2097 or XL (D3D.EXE differs). This launcher only runs the versions it was built from.");
        for (auto &n : needed[t]) if (inside(folder, n.substr(5)).empty()) throw ImportError(q(name) + " is a small installation of " + gamedata::titles[t] + ", which reads the rest from its CD. Choose the CD image instead.");
        return Found{t, nullptr, {}, folder};
    } catch (Stopped &) { throw; } catch (ImportError &e) { if (why.empty()) why = e.what(); }
    if (!why.empty()) throw ImportError(why);
    if (!s.other.empty()) throw ImportError(q(s.other) + " has no .cue file with it. A CD image is a .cue file and its .bin.");
    throw ImportError(s.game ? q(name) + " has the game, but not its CD. " + noImage : "There is no CD image of Wipeout, Wipeout 2097 or Wipeout XL in " + q(name) + ".");
}
}

namespace gamedata {
string leaf(const string &path) { string p = path; while (p.size() > 1 && slash(p) == p.size() - 1) p.pop_back(); size_t s = slash(p); return s == string::npos || p.size() == 1 ? p : p.substr(s + 1); }
string extension(const string &path) { string n = leaf(path); size_t d = n.rfind('.'); return d == string::npos ? "" : lower(n.substr(d + 1)); }
bool isDirectory(const string &p) { SDL_PathInfo i; return SDL_GetPathInfo(p.c_str(), &i) && i.type == SDL_PATHTYPE_DIRECTORY; }
string home(Title t, const string &support) { return t == First ? support : support + "/" + keys[t]; }
bool isReady(Title t, const string &support) { for (auto &f : needed[t]) if (!isFile(home(t, support) + "/" + f)) return false; return true; }
bool hasMusic(Title t, const string &support) { return t == First || isFile(home(t, support) + "/game/music/track02.cdda"); }
void clean(const string &support) { for (auto &n : names(support)) if (n.starts_with("import-")) removeAll(support + "/" + n); }

static void copyTree(const string &from, const string &to, const std::function<void(size_t)> &did) {       // with the names in capitals, as on the discs
    makeFolder(to); vector<char> b(CHUNK);
    for (auto &n : names(from)) { string f = from + "/" + n, t = to + "/" + (lower(n) == "music" || gamedata::extension(n) == "cdda" ? lower(n) : upper(n)); if (isDirectory(f)) { copyTree(f, t, did); continue; }
        File in(f, "rb"), out(t, "wb"); while (size_t k = SDL_ReadIO(in.io, b.data(), b.size())) { out.write(b.data(), k); did(k); } out.finish(); }
}

Title add(const string &chosen, const string &support, const Progress &progress) {
    string name = leaf(chosen), e = extension(chosen), work = support + "/import-" + std::to_string(SDL_GetTicksNS()), place = chosen; double from = 0;
    auto tell = [&](double x) { if (!progress(x)) throw Stopped(); };
    makeFolder(work); struct Clean { const string &p; ~Clean() { removeAll(p); } } cleaner{work};
    if (!isDirectory(chosen)) {
        if (e == "7z" || e == "rar") throw ImportError("The launcher can’t read ." + e + " files. Unpack " + q(name) + " first, then choose the folder.");
        if (e == "zip") { place = work + "/archive"; makeFolder(place); from = .6; unzip(chosen, place, [&](double x) { tell(x * .6); }); }
    }
    Found f = findDisc(place, name, [&] { tell(from); });
    bool first = f.title == First; string at = home(f.title, support), into = work + (first ? "/extracted" : "/game"); double all = f.disc ? f.disc->bytes() : 1.5e8, done = 0; for (auto &x : f.files) all += x.size;
    auto did = [&](size_t n) { done += (double)n; tell(from + (1 - from) * std::min(1., done / all)); };
    for (auto &x : f.files) { string to = into + "/" + x.path, d = f.disc->read(x.sector, x.size); makeFolder(parent(to)); File out(to, "wb"); out.write(d.data(), d.size()); out.finish(); did(d.size()); }
    if (!f.disc) copyTree(f.folder, into, did); else if (first) f.disc->write(work + "/CD", did); else if (f.disc->hasMusic()) f.disc->writeMusic(into + "/music", did);
    if (!first && isDirectory(at + "/game/music") && !isDirectory(into + "/music")) copyTree(at + "/game/music", into + "/music", did);     // a copy without the music leaves the music that is there already
    f.disc.reset(); makeFolder(at);
    for (string n : first ? vector<string>{"extracted", "CD"} : vector<string>{"game"}) { // links to the disc inside an older AppImage, or an earlier copy
        removeAll(at + "/" + n); if (!SDL_RenamePath((work + "/" + n).c_str(), (at + "/" + n).c_str())) throw ImportError("The copy can’t be put in place: " + string(SDL_GetError()) + ".");
    }
    return f.title;
}
}
