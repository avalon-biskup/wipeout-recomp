// Draws the launcher into one picture (stb_truetype, from editor-pc/imgui): no toolkit is needed on the computer. Coordinates are in units of the 740 x 752 window.
#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <tuple>
#include <vector>
#if defined __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../editor-pc/imgui/imstb_truetype.h"
#if defined __GNUC__
#pragma GCC diagnostic pop
#endif

struct Color { float r, g, b, a = 255; Color times(float f) const { return {std::min(255.f, r * f), std::min(255.f, g * f), std::min(255.f, b * f), a}; } };
struct Rect { double x, y, w, h; bool has(double px, double py) const { return px >= x && py >= y && px < x + w && py < y + h; } Rect in(double d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; } };
constexpr int Normal = 0, Bold = 1;
struct Font {
    void *data = nullptr; stbtt_fontinfo f;
    bool load(const std::string &p) { size_t n; data = SDL_LoadFile(p.c_str(), &n); return data && stbtt_InitFont(&f, (const unsigned char *)data, 0); }
    double advance(int a, int b, double size) const { int w, l; stbtt_GetCodepointHMetrics(&f, a, &w, &l); if (b) w += stbtt_GetCodepointKernAdvance(&f, a, b); return w * stbtt_ScaleForMappingEmToPixels(&f, (float)size); }
};

struct Canvas {
    using Text = std::vector<int>;
    struct Glyph { std::vector<Uint8> a; int w = 0, h = 0, x = 0, y = 0; };
    int w = 0, h = 0; double k = 1, ox = 0, oy = 0; std::vector<Uint32> px; Font fonts[2]; std::map<std::tuple<int, int, int, int>, Glyph> glyphs;   // font, size, letter, quarter of a pixel
    void size(int w_, int h_, double k_, double x, double y) { if (k != k_) glyphs.clear(); w = w_; h = h_; k = k_; ox = x; oy = y; px.assign((size_t)w * (size_t)h, 0xff000000u); }
    void put(int x, int y, Color c, float cover) {
        if (x < 0 || y < 0 || x >= w || y >= h) return; float a = std::min(1.f, c.a / 255 * cover); if (a <= 0) return; Uint32 &p = px[(size_t)y * (size_t)w + (size_t)x];
        auto m = [&](int s, float v) { float o = (float)(p >> s & 255); return (Uint32)lroundf(o + (v - o) * a) << s; }; p = 0xff000000u | m(16, c.r) | m(8, c.g) | m(0, c.b);
    }
    /// A box with round corners; `edge` > 0: only its outline, that wide.
    void box(Rect r, double rad, Color c, double edge = 0) {
        double x0 = ox + r.x * k, y0 = oy + r.y * k, bw = r.w * k, bh = r.h * k, R = std::min(rad * k, std::min(bw, bh) / 2), cx = x0 + bw / 2, cy = y0 + bh / 2, e = edge * k;
        for (int y = std::max(0, (int)floor(y0) - 1); y < std::min(h, (int)ceil(y0 + bh) + 1); y++) for (int x = std::max(0, (int)floor(x0) - 1); x < std::min(w, (int)ceil(x0 + bw) + 1); x++) {
            double dx = fabs(x + .5 - cx) - bw / 2 + R, dy = fabs(y + .5 - cy) - bh / 2 + R, d = hypot(std::max(dx, 0.), std::max(dy, 0.)) + std::min(std::max(dx, dy), 0.) - R;
            if (e > 0) d = fabs(d + e / 2) - e / 2; put(x, y, c, (float)std::clamp(.5 - d, 0., 1.)); }
    }
    void stroke(double ax, double ay, double bx, double by, double wide, Color c) {
        ax = ox + ax * k; ay = oy + ay * k; bx = ox + bx * k; by = oy + by * k; double t = std::max(1., wide * k) / 2, l = std::max(1e-9, (bx - ax) * (bx - ax) + (by - ay) * (by - ay));
        for (int y = (int)(std::min(ay, by) - t) - 1; y <= std::max(ay, by) + t + 1; y++) for (int x = (int)(std::min(ax, bx) - t) - 1; x <= std::max(ax, bx) + t + 1; x++) {
            double q = std::clamp(((x + .5 - ax) * (bx - ax) + (y + .5 - ay) * (by - ay)) / l, 0., 1.); put(x, y, c, (float)std::clamp(t + .5 - hypot(x + .5 - ax - q * (bx - ax), y + .5 - ay - q * (by - ay)), 0., 1.)); }
    }
    static Text letters(const std::string &s) { Text v; const char *p = s.c_str(); size_t n = s.size(); while (n) { Uint32 c = SDL_StepUTF8(&p, &n); if (!c) break; v.push_back((int)c); } return v; }
    double width(const Text &v, double size, int f) const { double x = 0; for (size_t i = 0; i < v.size(); i++) x += fonts[f].advance(v[i], i + 1 < v.size() ? v[i + 1] : 0, size); return x; }
    void row(Text v, Rect r, double size, Color c, int f, bool centred) {
        if (width(v, size, f) > r.w + .5) { do v.pop_back(); while (!v.empty() && width(v, size, f) + fonts[f].advance(0x2026, 0, size) > r.w); v.push_back(0x2026); }
        float sc = stbtt_ScaleForMappingEmToPixels(&fonts[f].f, (float)(size * k)); double x = ox + (r.x + (centred ? (r.w - width(v, size, f)) / 2 : 0)) * k; int base = (int)lround(oy + (r.y + r.h / 2 + size * .355) * k);
        for (size_t i = 0; i < v.size(); i++) {
            int q = (int)floor((x - floor(x)) * 4); auto key = std::make_tuple(f, (int)lround(size * 64), v[i], q); auto it = glyphs.find(key);
            if (it == glyphs.end()) { Glyph n; int x1, y1; stbtt_GetCodepointBitmapBoxSubpixel(&fonts[f].f, v[i], sc, sc, (float)q / 4, 0, &n.x, &n.y, &x1, &y1); n.w = x1 - n.x; n.h = y1 - n.y;
                if (n.w > 0 && n.h > 0) { n.a.resize((size_t)n.w * (size_t)n.h); stbtt_MakeCodepointBitmapSubpixel(&fonts[f].f, n.a.data(), n.w, n.h, n.w, sc, sc, (float)q / 4, 0, v[i]); } it = glyphs.emplace(key, std::move(n)).first; }
            const Glyph &n = it->second; for (int yy = 0; yy < n.h; yy++) for (int xx = 0; xx < n.w; xx++) if (Uint8 a = n.a[(size_t)yy * (size_t)n.w + (size_t)xx]) put((int)floor(x) + n.x + xx, base + n.y + yy, c, (float)a / 255);
            x += fonts[f].advance(v[i], i + 1 < v.size() ? v[i + 1] : 0, size) * k;
        }
    }
    void text(const std::string &s, Rect r, double size, Color c, int f = Normal, bool centred = false) { row(letters(s), r, size, c, f, centred); }
    /// Words in lines from the top of R; the last line that fits ends with an ellipsis if there is more. Returns the lines' height.
    double wrapped(const std::string &s, Rect r, double size, Color c, int f = Normal) {
        Text v = letters(s); double lh = size * 1.32; int most = std::max(1, (int)((r.h + 1) / lh)), n = 0;
        for (size_t a = 0; a < v.size() && n < most; n++) {
            size_t e = a, cut = v.size(); double x = 0; if (n + 1 < most) for (size_t i = a; i < v.size(); i++) { if (v[i] == ' ') e = i; x += fonts[f].advance(v[i], 0, size); if (x > r.w) { cut = e > a ? e : std::max(i, a + 1); break; } }
            row(Text(v.begin() + (long)a, v.begin() + (long)cut), {r.x, r.y + n * lh, r.w, lh}, size, c, f, false); a = cut; while (a < v.size() && v[a] == ' ') a++; }
        return n * lh;
    }
    /// Fills R with the middle of the picture, faded into `back` over the last `fade` units.
    void picture(const SDL_Surface *p, Rect r, Color back, double fade) {
        double sw = std::min((double)p->w, p->h * r.w / r.h), sh = std::min((double)p->h, p->w * r.h / r.w), sx = (p->w - sw) / 2, sy = (p->h - sh) / 2; int x0 = (int)lround(ox + r.x * k), y0 = (int)lround(oy + r.y * k), W = (int)lround(r.w * k), H = (int)lround(r.h * k);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { // the average of the picture's points under each point of the window
            double ax = sx + x * sw / W, bx = std::max(ax + sw / W, ax + 1), ay = sy + y * sh / H, by = std::max(ay + sh / H, ay + 1), c[3] = {}, n = 0;
            for (int v = (int)ay; v < by && v < p->h; v++) for (int u = (int)ax; u < bx && u < p->w; u++) { double q = (std::min(bx, u + 1.) - std::max(ax, (double)u)) * (std::min(by, v + 1.) - std::max(ay, (double)v)); auto s = (const Uint8 *)p->pixels + v * p->pitch + u * 3; for (int i = 0; i < 3; i++) c[i] += s[i] * q; n += q; }
            if (n <= 0) continue; float t = (float)std::clamp((y - H + fade * k) / (fade * k), 0., 1.); auto m = [&](int i, float b) { float v = (float)(c[i] / n); return v + (b - v) * t; }; put(x0 + x, y0 + y, {m(0, back.r), m(1, back.g), m(2, back.b)}, 1); }
    }
};
