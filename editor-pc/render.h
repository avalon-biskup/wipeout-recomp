#pragma once
#include "editor.h"
struct P2 { double x = 0, y = 0; };
struct Camera {
    V3 pos{0, -20000, 0}; double yaw = 0, pitch = -0.4, roll = 0;     // yaw 0 looks along +z, positive turns right; pitch positive looks up
    V3 forward() const { return {std::sin(yaw)*std::cos(pitch), -std::sin(pitch), std::cos(yaw)*std::cos(pitch)}; }
    V3 flatRight() const { return {std::cos(yaw), 0, -std::sin(yaw)}; }
    void look(V3 d) { yaw = std::atan2(d.x, d.z); pitch = std::atan2(-d.y, std::sqrt(d.x*d.x + d.z*d.z)); }
    void axes(V3 &r, V3 &u, V3 &f) const;       // of the screen: right, up, forward
};
Camera seat(const Built &, double row, double side);    // the view from a ship; side -1...1 across the road
struct Mark { V3 p; double size; std::array<float, 3> colour; double pole; };    // diamond on a pole down to the road
/// Draws a built track with the game's textures into a picture of its own. x right, y down, z ahead, as in the game.
struct Renderer {
    static constexpr double fov = 62 * PI/180;
    Camera camera;
    static void setup();                        // once, with the OpenGL context current
    void show(const Built &); void marks(const std::vector<Mark> &);
    u32 draw(int w, int h);                     // the texture holding the picture, bottom row first
    bool project(V3 p, P2 size, P2 &out) const; // where a point appears in a view of this size; false behind the camera
    V3 ray(P2 p, P2 size) const;
private:
    struct Mesh { u32 vao = 0, vbo = 0; int n = 0; }; struct Atlas { u32 tex = 0; std::vector<std::array<float, 4>> rects[3]; };
    struct Vertex { float p[4], uv[4], c[4]; };  // p[3]: 1 textured, 0 plain; uv[2], uv[3]: sprite corner
    Mesh world, sky, mark; const Atlas *atlas = nullptr; int slot = 0; double skyDrop = 0; V3 ground{0.05, 0.06, 0.09};    // ground: below the sky's edge
    u32 fbo = 0, colour = 0, depth = 0, outFbo = 0, out = 0; int w = 0, h = 0;
    static const Atlas &atlasOf(const Original &); static void upload(Mesh &, const std::vector<Vertex> &);
    bool uv(int set, int tex, float u, float v, float *o) const; void append(const std::vector<SceneObject> &, int set, bool local, std::vector<Vertex> &) const;
};
void screenshot(const std::string &file, int w, int h);  // of the window, for tests
