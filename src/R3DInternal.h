#pragma once
// Hollowroot - renderer internals shared by the R3D*/…3D.cpp files: mesh builder (MB), vegetation, palettes, level-prop builders
#include "Render3D.h"
#include "Game.h"
#include "Foliage.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <vector>

namespace r3d {
constexpr float ZF = 1.0f;     // front edge of the walkable strip
constexpr float ZB = -4.0f;    // back edge of the walkable strip
// spell rank -> visual strength: 0 = a split ember, 1 = weakest .. 5 = strongest (6 = the frost nova's second wave)
inline float RankS(int r) { return r <= 0 ? 0.33f : 0.55f + 0.225f * (std::min(r, 5) - 1); }

constexpr int   SHADOW_RES = 4096;

// ------------------------------------------------------------------ helpers

inline float H(int a, int b, int c = 0) {
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + (uint32_t)c * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFFF) / 16777215.0f;
}
inline unsigned char U8(float v) { return (unsigned char)std::clamp(v, 0.0f, 255.0f); }
inline Color Shade(Color c, float f) { return { U8(c.r * f), U8(c.g * f), U8(c.b * f), c.a }; }
inline Color Mix(Color a, Color b, float t) {
    return { U8(a.r + (b.r - a.r) * t), U8(a.g + (b.g - a.g) * t), U8(a.b + (b.b - a.b) * t), U8(a.a + (b.a - a.a) * t) };
}
inline Vector3 V3(Color c) { return { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f }; }
inline Vector3 Lerp3(Vector3 a, Vector3 b, float t) { return Vector3Lerp(a, b, t); }

inline Matrix Box(Vector3 size, Vector3 at) { return MatrixMultiply(MatrixScale(size.x, size.y, size.z), MatrixTranslate(at.x, at.y, at.z)); }
// limb hanging down from a pivot, rotated about z (swing in the facing plane)
inline Matrix Limb(Vector3 size, Vector3 pivot, float angDeg, float along = 0) {
    Matrix m = MatrixMultiply(MatrixScale(size.x, size.y, size.z), MatrixTranslate(along, -size.y * 0.5f, 0));
    m = MatrixMultiply(m, MatrixRotateZ(angDeg * DEG2RAD));
    return MatrixMultiply(m, MatrixTranslate(pivot.x, pivot.y, pivot.z));
}

// ------------------------------------------------------------------ mesh builder (flat shaded, vertex colors)
struct MB {
    std::vector<float> p, n;
    std::vector<unsigned char> c;
    std::vector<float> t;   // optional texcoords (tubes / cards)

    void Tri(Vector3 a, Vector3 b, Vector3 cc, Color col, unsigned char sa = 255, unsigned char sb = 255, unsigned char sc = 255) {
        Vector3 nn = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(cc, a));
        float l = Vector3Length(nn);
        if (l < 1e-9f) return;
        nn = Vector3Scale(nn, 1.0f / l);
        const Vector3 v[3] = { a, b, cc };
        const unsigned char s[3] = { sa, sb, sc };
        for (int i = 0; i < 3; ++i) {
            p.insert(p.end(), { v[i].x, v[i].y, v[i].z });
            n.insert(n.end(), { nn.x, nn.y, nn.z });
            c.insert(c.end(), { col.r, col.g, col.b, s[i] });
        }
    }
    void Quad(Vector3 a, Vector3 b, Vector3 cc, Vector3 d, Color col, unsigned char sway = 255) {
        Tri(a, b, cc, col, sway, sway, sway);
        Tri(a, cc, d, col, sway, sway, sway);
    }
    void BoxM(const Matrix& m, Color col, unsigned char sway = 255) {
        auto P = [&](float x, float y, float z) { return Vector3Transform({ x, y, z }, m); };
        const float h = 0.5f;
        Quad(P(-h, -h, h), P(h, -h, h), P(h, h, h), P(-h, h, h), col, sway);          // +z
        Quad(P(h, -h, -h), P(-h, -h, -h), P(-h, h, -h), P(h, h, -h), col, sway);      // -z
        Quad(P(h, -h, h), P(h, -h, -h), P(h, h, -h), P(h, h, h), Shade(col, 0.97f), sway);   // +x
        Quad(P(-h, -h, -h), P(-h, -h, h), P(-h, h, h), P(-h, h, -h), Shade(col, 0.97f), sway); // -x
        Quad(P(-h, h, h), P(h, h, h), P(h, h, -h), P(-h, h, -h), Shade(col, 1.04f), sway);   // +y
        Quad(P(-h, -h, -h), P(h, -h, -h), P(h, -h, h), P(-h, -h, h), col, sway);      // -y
    }
    void BoxAt(Vector3 ctr, Vector3 size, Color col, float rotY = 0, unsigned char sway = 255) {
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(size.x, size.y, size.z), MatrixRotateY(rotY)), MatrixTranslate(ctr.x, ctr.y, ctr.z));
        BoxM(m, col, sway);
    }
    void Prism(Vector3 base, float r0, float r1, float h, int seg, Color col, float tiltX = 0, unsigned char swayTop = 255) {
        for (int i = 0; i < seg; ++i) {
            float a0 = 6.2832f * i / seg, a1 = 6.2832f * (i + 1) / seg;
            Vector3 b0 = { base.x + std::cos(a0) * r0, base.y, base.z + std::sin(a0) * r0 };
            Vector3 b1 = { base.x + std::cos(a1) * r0, base.y, base.z + std::sin(a1) * r0 };
            Vector3 t0 = { base.x + tiltX + std::cos(a0) * r1, base.y + h, base.z + std::sin(a0) * r1 };
            Vector3 t1 = { base.x + tiltX + std::cos(a1) * r1, base.y + h, base.z + std::sin(a1) * r1 };
            Color cc = Shade(col, 0.9f + 0.2f * H(i, seg, (int)(base.x * 13)));
            Tri(b0, t0, t1, cc, 255, swayTop, swayTop);
            Tri(b0, t1, b1, cc, 255, swayTop, 255);
        }
    }
    void Cone(Vector3 base, float r, float h, int seg, Color col, unsigned char sway, int seed) {
        Vector3 apex = { base.x, base.y + h, base.z };
        float rot = H(seed, 3) * 6.28f;
        for (int i = 0; i < seg; ++i) {
            float a0 = rot + 6.2832f * i / seg, a1 = rot + 6.2832f * (i + 1) / seg;
            float j0 = 0.85f + 0.3f * H(seed, i), j1 = 0.85f + 0.3f * H(seed, (i + 1) % seg);
            Vector3 p0 = { base.x + std::cos(a0) * r * j0, base.y - 0.1f * h * H(seed, i, 2), base.z + std::sin(a0) * r * j0 };
            Vector3 p1 = { base.x + std::cos(a1) * r * j1, base.y - 0.1f * h * H(seed, (i + 1) % seg, 2), base.z + std::sin(a1) * r * j1 };
            Tri(p0, apex, p1, Shade(col, 0.85f + 0.3f * H(seed, i, 7)), 255, sway, 255);
            Tri(p1, base, p0, Shade(col, 0.7f));                                       // underside
        }
    }
    void Blob(Vector3 ctr, Vector3 rad, Color col, unsigned char sway, int seed, int lat = 4, int lon = 7) {
        std::vector<Vector3> g((size_t)(lat + 1) * lon);
        for (int i = 0; i <= lat; ++i)
            for (int j = 0; j < lon; ++j) {
                float th = PI * i / lat, ph = 6.2832f * j / lon + (i % 2) * 0.4f;
                float jit = (i == 0 || i == lat) ? 1.0f : 0.82f + 0.36f * H(seed, i * 31 + j);
                g[(size_t)i * lon + j] = { ctr.x + std::sin(th) * std::cos(ph) * rad.x * jit, ctr.y + std::cos(th) * rad.y * jit,
                                           ctr.z + std::sin(th) * std::sin(ph) * rad.z * jit };
            }
        for (int i = 0; i < lat; ++i)
            for (int j = 0; j < lon; ++j) {
                Vector3 a = g[(size_t)i * lon + j], b = g[(size_t)(i + 1) * lon + j];
                Vector3 c2 = g[(size_t)(i + 1) * lon + (j + 1) % lon], d = g[(size_t)i * lon + (j + 1) % lon];
                Color cc = Shade(col, 0.86f + 0.28f * H(seed, i, j));
                Tri(a, d, c2, cc, sway, sway, sway);
                Tri(a, c2, b, cc, sway, sway, sway);
            }
    }
    void Blade(Vector3 base, float h, float lean, float w, Color col) {
        Vector3 l = { base.x - w, base.y, base.z }, r = { base.x + w, base.y, base.z };
        Vector3 tip = { base.x + lean, base.y + h, base.z + lean * 0.3f };
        Tri(l, r, tip, col, 255, 255, 0);
        Tri(r, l, tip, Shade(col, 0.85f), 255, 255, 0);
    }
    bool Empty() const { return p.empty(); }
    Mesh Build() {
        Mesh m{};
        m.vertexCount = (int)(p.size() / 3);
        m.triangleCount = m.vertexCount / 3;
        m.vertices = (float*)MemAlloc((unsigned)(p.size() * sizeof(float)));
        m.normals = (float*)MemAlloc((unsigned)(n.size() * sizeof(float)));
        m.colors = (unsigned char*)MemAlloc((unsigned)c.size());
        std::memcpy(m.vertices, p.data(), p.size() * sizeof(float));
        std::memcpy(m.normals, n.data(), n.size() * sizeof(float));
        std::memcpy(m.colors, c.data(), c.size());
        if (!t.empty() && t.size() * 3 == p.size() * 2) {
            m.texcoords = (float*)MemAlloc((unsigned)(t.size() * sizeof(float)));
            std::memcpy(m.texcoords, t.data(), t.size() * sizeof(float));
        }
        UploadMesh(&m, false);
        return m;
    }
};

// ------------------------------------------------------------------ vegetation

// smooth value noise / fbm in [0,1]
inline float VN(float x, float y, int s) {
    float xf = std::floor(x), yf = std::floor(y);
    int xi = (int)xf, yi = (int)yf;
    float fx = x - xf, fy = y - yf;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = H(xi, yi, s), b = H(xi + 1, yi, s), c = H(xi, yi + 1, s), d = H(xi + 1, yi + 1, s);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
inline float FBM(float x, float y, int s) { return VN(x, y, s) * 0.55f + VN(x * 2.1f, y * 2.1f, s + 1) * 0.3f + VN(x * 4.3f, y * 4.3f, s + 2) * 0.15f; }
inline Color WithA(Color c, unsigned char a) { c.a = a; return c; }

// extra builders that need per-vertex colours / transforms
inline void TriC(MB& mb, Vector3 a, Vector3 b, Vector3 c, Color ca, Color cb, Color cc) {
    Vector3 nn = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
    float l = Vector3Length(nn);
    if (l < 1e-9f) return;
    nn = Vector3Scale(nn, 1.0f / l);
    const Vector3 v[3] = { a, b, c };
    const Color col[3] = { ca, cb, cc };
    for (int i = 0; i < 3; ++i) {
        mb.p.insert(mb.p.end(), { v[i].x, v[i].y, v[i].z });
        mb.n.insert(mb.n.end(), { nn.x, nn.y, nn.z });
        mb.c.insert(mb.c.end(), { col[i].r, col[i].g, col[i].b, col[i].a });
    }
}
inline void QuadC(MB& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color ca, Color cb, Color cc, Color cd) {
    TriC(mb, a, b, c, ca, cb, cc);
    TriC(mb, a, c, d, ca, cc, cd);
}
// two-segment curved grass blade, double sided, root -> tip colour gradient, tip sways
inline void Blade2(MB& mb, Vector3 b, float h, float lean, float w, Color root, Color tip) {
    Vector3 m = { b.x + lean * 0.3f, b.y + h * 0.55f, b.z + lean * 0.1f }, t = { b.x + lean, b.y + h, b.z + lean * 0.3f };
    Color r = WithA(root, 255), mc = WithA(Mix(root, tip, 0.55f), 140), tc = WithA(tip, 0);
    Vector3 l0 = { b.x - w, b.y, b.z }, r0 = { b.x + w, b.y, b.z }, l1 = { m.x - w * 0.6f, m.y, m.z }, r1 = { m.x + w * 0.6f, m.y, m.z };
    QuadC(mb, l0, r0, r1, l1, r, r, mc, mc);
    QuadC(mb, r0, l0, l1, r1, r, r, mc, mc);
    TriC(mb, l1, r1, t, mc, mc, tc);
    TriC(mb, r1, l1, t, mc, mc, tc);
}
// generic prism along local +Y, transformed by m
inline void PrismM(MB& mb, const Matrix& m, float r0, float r1, float len, int seg, Color col, unsigned char swayTop = 255) {
    for (int i = 0; i < seg; ++i) {
        float a0 = 6.2832f * i / seg, a1 = 6.2832f * (i + 1) / seg;
        Vector3 b0 = Vector3Transform({ std::cos(a0) * r0, 0, std::sin(a0) * r0 }, m), b1 = Vector3Transform({ std::cos(a1) * r0, 0, std::sin(a1) * r0 }, m);
        Vector3 t0 = Vector3Transform({ std::cos(a0) * r1, len, std::sin(a0) * r1 }, m), t1 = Vector3Transform({ std::cos(a1) * r1, len, std::sin(a1) * r1 }, m);
        Color cc = Shade(col, 0.88f + 0.24f * H(i, seg, 77));
        mb.Tri(b0, t0, t1, cc, 255, swayTop, swayTop);
        mb.Tri(b0, t1, b1, cc, 255, swayTop, 255);
    }
}
// arching fern: fronds radiating from the base
inline void Fern(MB& mb, Vector3 b, float s, Color col, int seed) {
    int n = 6 + (int)(H(seed, 1) * 4);
    for (int i = 0; i < n; ++i) {
        float ang = 6.2832f * i / n + H(seed, i) * 0.6f;
        Vector3 dir = { std::cos(ang), 0, std::sin(ang) * 0.8f };
        Vector3 side = { -dir.z, 0, dir.x };
        float len = s * (0.7f + 0.45f * H(seed, i, 2));
        Vector3 pts[4]; float wd[4]; Color cs[4];
        for (int k = 0; k < 4; ++k) {
            float t = k / 3.0f;
            pts[k] = { b.x + dir.x * len * t, b.y + len * (1.1f * t - 0.85f * t * t) + 0.02f, b.z + dir.z * len * t };
            wd[k] = s * 0.1f * (1.0f - 0.85f * t);
            cs[k] = WithA(Shade(Mix(Shade(col, 0.7f), Shade(col, 1.25f), t), 0.9f + 0.2f * H(seed, i, 3)), (unsigned char)(255 - 200 * t));
        }
        for (int k = 0; k < 3; ++k) {
            Vector3 a = Vector3Subtract(pts[k], Vector3Scale(side, wd[k])), bb = Vector3Add(pts[k], Vector3Scale(side, wd[k]));
            Vector3 c = Vector3Add(pts[k + 1], Vector3Scale(side, wd[k + 1])), d = Vector3Subtract(pts[k + 1], Vector3Scale(side, wd[k + 1]));
            QuadC(mb, a, bb, c, d, cs[k], cs[k], cs[k + 1], cs[k + 1]);
            QuadC(mb, bb, a, d, c, cs[k], cs[k], cs[k + 1], cs[k + 1]);
        }
    }
}

struct Palette {
    Color grass[3], dirt, dirtDark, rock, rockDark, wood, leaf[4], conifer[3], trunk, birch;
};
inline Palette MakePalette(int depth) {
    Palette p;
    float t = std::clamp((depth - 3) / 3.0f, 0.0f, 1.0f);       // forest -> mossy Rootways
    p.grass[0] = Mix({ 92, 156, 58, 255 }, { 54, 112, 88, 255 }, t);
    p.grass[1] = Mix({ 118, 172, 64, 255 }, { 70, 128, 96, 255 }, t);
    p.grass[2] = Mix({ 72, 132, 50, 255 }, { 44, 92, 74, 255 }, t);
    p.dirt = Mix({ 116, 82, 54, 255 }, { 82, 64, 60, 255 }, t);
    p.dirtDark = Mix({ 86, 62, 44, 255 }, { 60, 48, 50, 255 }, t);
    p.rock = { 118, 112, 104, 255 };
    p.rockDark = { 84, 80, 78, 255 };
    p.wood = { 132, 92, 58, 255 };
    p.leaf[0] = Mix({ 62, 128, 52, 255 }, { 46, 98, 84, 255 }, t);
    p.leaf[1] = Mix({ 86, 148, 56, 255 }, { 60, 116, 92, 255 }, t);
    p.leaf[2] = Mix({ 48, 104, 50, 255 }, { 38, 80, 72, 255 }, t);
    p.leaf[3] = Mix({ 150, 160, 60, 255 }, { 96, 120, 90, 255 }, t);
    p.conifer[0] = Mix({ 36, 86, 58, 255 }, { 30, 66, 62, 255 }, t);
    p.conifer[1] = Mix({ 46, 100, 64, 255 }, { 36, 78, 70, 255 }, t);
    p.conifer[2] = Mix({ 30, 72, 54, 255 }, { 24, 56, 56, 255 }, t);
    p.trunk = { 92, 64, 44, 255 };
    p.birch = { 222, 218, 204, 255 };
    if (world::Region(depth) == 2) {                             // Ruins Deep: dry olive grass, dark cypress greens
        p.grass[0] = { 128, 140, 72, 255 }; p.grass[1] = { 150, 160, 86, 255 }; p.grass[2] = { 104, 118, 60, 255 };
        p.leaf[0] = { 74, 104, 52, 255 }; p.leaf[1] = { 96, 122, 58, 255 }; p.leaf[2] = { 58, 86, 46, 255 }; p.leaf[3] = { 150, 150, 70, 255 };
        p.conifer[0] = { 36, 66, 44, 255 }; p.conifer[1] = { 44, 76, 50, 255 }; p.conifer[2] = { 30, 56, 40, 255 };
        p.rock = { 150, 138, 118, 255 }; p.rockDark = { 104, 96, 86, 255 };
    }
    return p;
}


// ------------------------------------------------------------------ textured ground + grass tufts
inline void PushV(MB& m, Vector3 p, Vector3 n, float u, float v, Color c);
// ground vertex: texcoord carries the material mask (x = soil on top surfaces, y = rock on walls); tint 170 = neutral
inline void GQuad(MB& g, const Vector3 p[4], const Vector3 n[4], const Vector2 m[4], const Color c[4]) {
    const int ix[6] = { 0, 1, 2, 0, 2, 3 };
    for (int k : ix) PushV(g, p[k], n[k], m[k].x, m[k].y, c[k]);
}
// two crossed alpha-tested grass cards rooted at p (leaf atlas cells 2/3/6/7)
inline void GrassTuft(MB& m, Vector3 p, float h, float w, int cell, Color tint, float yaw) {
    float u0 = (cell % 4) * 0.25f + 0.002f, v0 = (cell / 4) * 0.5f + 0.004f, u1 = u0 + 0.246f, v1 = v0 + 0.492f;
    Color bot = WithA(Shade(tint, 0.75f), 255), tp = WithA(tint, 40);
    for (int k = 0; k < 2; ++k) {
        float a = yaw + k * 1.4f;
        Vector3 U = { std::cos(a) * w * 0.5f, 0, std::sin(a) * w * 0.5f }, up = { 0, 1, 0 };
        Vector3 a0 = Vector3Subtract(p, U), a1 = Vector3Add(p, U), a2 = { a1.x, a1.y + h, a1.z }, a3 = { a0.x, a0.y + h, a0.z };
        PushV(m, a0, up, u0, v1, bot); PushV(m, a1, up, u1, v1, bot); PushV(m, a2, up, u1, v0, tp);
        PushV(m, a0, up, u0, v1, bot); PushV(m, a2, up, u1, v0, tp); PushV(m, a3, up, u0, v0, tp);
    }
}

// ------------------------------------------------------------------ realistic trees: textured branching trunks + leaf cards
struct TreeMB { MB bark, leaf; };

inline void PushV(MB& m, Vector3 p, Vector3 n, float u, float v, Color c) {
    m.p.insert(m.p.end(), { p.x, p.y, p.z });
    m.n.insert(m.n.end(), { n.x, n.y, n.z });
    m.c.insert(m.c.end(), { c.r, c.g, c.b, c.a });
    m.t.insert(m.t.end(), { u, v });
}
// smooth-shaded textured tube along a polyline (bark atlas: u0 = 0 brown, 0.5 birch)
inline void Tube(MB& m, const std::vector<Vector3>& pts, const std::vector<float>& rad, int sides, Color col, float u0, unsigned char swayTip = 255) {
    const int n = (int)pts.size();
    std::vector<Vector3> N(n), B(n);
    for (int i = 0; i < n; ++i) {
        Vector3 T = Vector3Normalize(Vector3Subtract(pts[std::min(i + 1, n - 1)], pts[std::max(i - 1, 0)]));
        Vector3 ref = std::fabs(T.y) < 0.95f ? Vector3{ 0, 1, 0 } : Vector3{ 1, 0, 0 };
        N[i] = Vector3Normalize(Vector3CrossProduct(T, ref));
        B[i] = Vector3CrossProduct(T, N[i]);
    }
    float v = 0;
    for (int i = 0; i + 1 < n; ++i) {
        float v1 = v + Vector3Distance(pts[i], pts[i + 1]) * 0.45f;
        unsigned char s0 = (unsigned char)(255 - (255 - swayTip) * i / (n - 1)), s1 = (unsigned char)(255 - (255 - swayTip) * (i + 1) / (n - 1));
        for (int s = 0; s < sides; ++s) {
            float a0 = 6.2832f * s / sides, a1 = 6.2832f * (s + 1) / sides;
            Vector3 d00 = Vector3Add(Vector3Scale(N[i], std::cos(a0)), Vector3Scale(B[i], std::sin(a0)));
            Vector3 d01 = Vector3Add(Vector3Scale(N[i], std::cos(a1)), Vector3Scale(B[i], std::sin(a1)));
            Vector3 d10 = Vector3Add(Vector3Scale(N[i + 1], std::cos(a0)), Vector3Scale(B[i + 1], std::sin(a0)));
            Vector3 d11 = Vector3Add(Vector3Scale(N[i + 1], std::cos(a1)), Vector3Scale(B[i + 1], std::sin(a1)));
            Vector3 p00 = Vector3Add(pts[i], Vector3Scale(d00, rad[i])), p01 = Vector3Add(pts[i], Vector3Scale(d01, rad[i]));
            Vector3 p10 = Vector3Add(pts[i + 1], Vector3Scale(d10, rad[i + 1])), p11 = Vector3Add(pts[i + 1], Vector3Scale(d11, rad[i + 1]));
            float ua = u0 + 0.49f * s / sides, ub = u0 + 0.49f * (s + 1) / sides;
            Color c0 = WithA(col, s0), c1 = WithA(col, s1);
            PushV(m, p00, d00, ua, v, c0); PushV(m, p01, d01, ub, v, c0); PushV(m, p11, d11, ub, v1, c1);
            PushV(m, p00, d00, ua, v, c0); PushV(m, p11, d11, ub, v1, c1); PushV(m, p10, d10, ua, v1, c1);
        }
        v = v1;
    }
}
// alpha-tested leaf card from the 2x2 leaf atlas; U/V are half-extent vectors, normal is shared (volumetric canopy lighting)
inline void Card(MB& m, Vector3 c, Vector3 U, Vector3 V, int cell, Color col, Vector3 nrm) {
    float u0 = (cell % 4) * 0.25f + 0.002f, v0 = (cell / 4) * 0.5f + 0.004f, u1 = u0 + 0.246f, v1 = v0 + 0.492f;
    Vector3 a = Vector3Subtract(Vector3Subtract(c, U), V), b = Vector3Subtract(Vector3Add(c, U), V);
    Vector3 cc = Vector3Add(Vector3Add(c, U), V), d = Vector3Add(Vector3Subtract(c, U), V);
    PushV(m, a, nrm, u0, v1, col); PushV(m, b, nrm, u1, v1, col); PushV(m, cc, nrm, u1, v0, col);
    PushV(m, a, nrm, u0, v1, col); PushV(m, cc, nrm, u1, v0, col); PushV(m, d, nrm, u0, v0, col);
}
inline Vector3 RotV(Vector3 v, float yaw, float pitch, float roll) {
    Matrix r = MatrixMultiply(MatrixMultiply(MatrixRotateZ(roll), MatrixRotateX(pitch)), MatrixRotateY(yaw));
    return Vector3Transform(v, r);
}
// a broadleaf canopy cluster of cards around a point
inline void LeafClump(MB& m, const Palette& pal, Vector3 at, float spread, float size, int count, int cell, Vector3 crown, float crownR, int seed, bool birch) {
    for (int i = 0; i < count; ++i) {
        float a = 6.2832f * H(seed, i, 1), e = (H(seed, i, 2) - 0.35f) * 1.6f, r = spread * std::cbrt(H(seed, i, 3));
        Vector3 p = { at.x + std::cos(a) * std::cos(e) * r, at.y + std::sin(e) * r * 0.8f, at.z + std::sin(a) * std::cos(e) * r * 0.8f };
        float s = size * (0.75f + 0.5f * H(seed, i, 4));
        float yaw = (H(seed, i, 5) - 0.5f) * 2.4f, pitch = (H(seed, i, 6) - 0.5f) * 1.1f, roll = H(seed, i, 7) * 6.2832f;
        Vector3 U = RotV({ s * 0.5f, 0, 0 }, yaw, pitch, roll), V = RotV({ 0, s * 0.5f, 0 }, yaw, pitch, roll);
        Vector3 off = Vector3Subtract(p, crown);
        float dist = std::min(1.0f, Vector3Length(off) / crownR);
        Vector3 nrm = Vector3Normalize(Vector3Add(Vector3Normalize(off), { 0, 0.35f, 0 }));
        float ao = 0.5f + 0.5f * dist;
        ao *= 0.78f + 0.22f * std::clamp((p.y - crown.y) / crownR + 0.5f, 0.0f, 1.0f);
        Color tint = Mix(WHITE, birch ? pal.leaf[3] : pal.leaf[(seed + i) % 3], 0.3f);
        tint = Shade(tint, ao * (0.88f + 0.24f * H(seed, i, 8)));
        Card(m, p, U, V, cell, WithA(tint, 150), nrm);
    }
}

inline void Tree(TreeMB& T, const Palette& pal, Vector3 b, float h, int seed, bool distantForest=false) {
    const float kind = H(seed, 1);
    auto Lerp = [](Vector3 a, Vector3 c, float t) { return Vector3Lerp(a, c, t); };
    if (kind < 0.42f) {                                             // conifer: straight trunk + drooping needle sprays in whorls
        const float r0 = h * 0.032f;
        std::vector<Vector3> tp; std::vector<float> tr;
        for (int i = 0; i <= 6; ++i) { float t = i / 6.0f; tp.push_back({ b.x + std::sin(t * 2 + seed) * 0.02f * h, b.y + h * 0.97f * t, b.z }); tr.push_back(r0 * (1 - 0.92f * t) * (i == 0 ? 1.3f : 1)); }
        Tube(T.bark, tp, tr, 7, Shade(pal.trunk, 1.1f), 0.0f);
        for (int i = 0; i < 3; ++i) {
            float a = 6.2832f * i / 3 + H(seed, 30);
            Vector3 d = { std::cos(a), 0, std::sin(a) };
            Tube(T.bark, { { b.x + d.x * r0 * 3, b.y - 0.05f, b.z + d.z * r0 * 3 }, { b.x + d.x * r0 * 0.6f, b.y + h * 0.06f, b.z + d.z * r0 * 0.6f } }, { r0 * 0.4f, r0 * 0.6f }, 5, pal.trunk, 0.0f);
        }
        int k = 0;
        for (float yr = 0.16f; yr < 0.97f; yr += 0.055f) {
            int count = 7 + (int)(H(seed, k, 9) * 3);
            float len = (1.02f - yr) * h * 0.36f + 0.25f;
            Vector3 c = { b.x + std::sin(yr * 2 + seed) * 0.02f * h, b.y + h * yr, b.z };
            for (int i = 0; i < count; ++i, ++k) {
                float a = 6.2832f * i / count + yr * 7 + H(seed, k, 10) * 0.6f;
                Vector3 dir = { std::cos(a), -0.22f - 0.15f * H(seed, k, 11), std::sin(a) };
                dir = Vector3Normalize(dir);
                Vector3 side = Vector3Normalize(Vector3CrossProduct(dir, { 0, 1, 0 }));
                side = Vector3Normalize(Vector3Add(side, { 0, 0.55f, 0 }));        // tilt the spray so the side camera sees it
                float L = len * (0.8f + 0.35f * H(seed, k, 12));
                Vector3 mid = Vector3Add(c, Vector3Scale(dir, L * 0.5f));
                Vector3 nrm = Vector3Normalize(Vector3Add(dir, { 0, 0.9f, 0 }));
                float ao = 0.55f + 0.45f * yr;
                Color tint = Shade(Mix(WHITE, pal.conifer[k % 3], 0.35f), ao * (0.85f + 0.3f * H(seed, k, 13)));
                Card(T.leaf, mid, Vector3Scale(dir, L * 0.5f), Vector3Scale(side, L * 0.5f), 5, WithA(tint, 165), nrm);
                // Distant whorls retain every silhouette card and alternate their crossed infill.
                if (distantForest && (k % 2 == 0)) continue;
                Vector3 side2 = Vector3Normalize(Vector3Add(Vector3Scale(side, 0.3f), { 0, -1.0f, 0 }));     // crossed card for volume
                Card(T.leaf, Vector3Add(mid, { 0, -0.04f * L, 0 }), Vector3Scale(dir, L * 0.45f), Vector3Scale(side2, L * 0.4f), 5, WithA(Shade(tint, 0.85f), 165), nrm);
            }
        }
        for (int i = 0; i < 3; ++i) {                               // crown tip
            float a = 1.047f * i;
            float L = 0.22f * h;
            Card(T.leaf, { b.x, b.y + h * 0.95f, b.z }, { 0, L * 0.5f, 0 }, { std::cos(a) * L * 0.5f, 0, std::sin(a) * L * 0.5f }, 5,
                 WithA(Shade(Mix(WHITE, pal.conifer[1], 0.35f), 1.05f), 150), { 0, 1, 0 });
        }
        return;
    }
    const bool birch = kind > 0.85f;
    const float barkU = birch ? 0.5f : 0.0f;
    const Color barkC = birch ? Color{ 235, 232, 225, 255 } : Shade(pal.trunk, 1.15f);
    const float r0 = h * (birch ? 0.028f : 0.045f), th = h * (birch ? 0.7f : 0.6f);
    const float bendX = (H(seed, 2) - 0.5f) * 0.14f * h, bendZ = (H(seed, 3) - 0.5f) * 0.06f * h;
    std::vector<Vector3> tp; std::vector<float> tr;
    for (int i = 0; i <= 6; ++i) {
        float t = i / 6.0f;
        tp.push_back({ b.x + bendX * t * t + std::sin(t * 3 + seed) * 0.02f * h, b.y + th * t, b.z + bendZ * t * t });
        tr.push_back(r0 * (1 - 0.5f * t) * (i == 0 ? 1.3f : 1.0f));
    }
    Tube(T.bark, tp, tr, 9, barkC, barkU);
    for (int i = 0; i < 4; ++i) {                                   // root flares
        float a = 6.2832f * i / 4 + H(seed, 31);
        Vector3 d = { std::cos(a), 0, std::sin(a) };
        Tube(T.bark, { { b.x + d.x * r0 * 3.2f, b.y - 0.06f, b.z + d.z * r0 * 3.2f }, { b.x + d.x * r0 * 1.4f, b.y + 0.05f * h, b.z + d.z * r0 * 1.4f },
                       { b.x + d.x * r0 * 0.4f, b.y + 0.14f * h, b.z + d.z * r0 * 0.4f } }, { r0 * 0.35f, r0 * 0.55f, r0 * 0.5f }, 5, barkC, barkU);
    }
    const Vector3 crown = { b.x + bendX, b.y + h * 0.74f, b.z + bendZ };
    const float crownR = h * 0.3f;
    const int cell = birch ? 4 : (H(seed, 4) < 0.5f ? 0 : 1);
    const int nb = birch ? 5 : 6 + (int)(H(seed, 5) * 3);
    for (int k = 0; k < nb; ++k) {
        float t0 = 0.45f + 0.5f * H(seed, k, 20);
        int seg = std::min(5, (int)(t0 * 6));
        Vector3 start = Lerp(tp[seg], tp[seg + 1], t0 * 6 - seg);
        float ang = 6.2832f * k / nb + (H(seed, k, 21) - 0.5f) * 0.8f, elev = 0.55f + 0.5f * H(seed, k, 22);
        Vector3 dir = { std::cos(ang) * std::cos(elev), std::sin(elev), std::sin(ang) * std::cos(elev) * 0.7f };
        float len = h * (0.24f + 0.16f * H(seed, k, 23)) * (1.2f - 0.5f * t0);
        std::vector<Vector3> bp; std::vector<float> br;
        for (int i = 0; i <= 3; ++i) {
            float t = i / 3.0f;
            bp.push_back(Vector3Add(Vector3Add(start, Vector3Scale(dir, len * t)), { 0, 0.12f * len * t * t, 0 }));
            br.push_back(r0 * 0.42f * (1 - 0.75f * t));
        }
        Tube(T.bark, bp, br, 6, barkC, barkU, 200);
        for (int s = 0; s < 2; ++s) {                               // sub-branches
            float sa = ang + (s ? 0.7f : -0.7f);
            Vector3 sd = Vector3Normalize({ std::cos(sa), 0.6f, std::sin(sa) * 0.7f });
            Vector3 sp = bp[2], ep = Vector3Add(sp, Vector3Scale(sd, len * 0.45f));
            Tube(T.bark, { sp, Lerp(sp, ep, 0.5f), ep }, { r0 * 0.16f, r0 * 0.11f, r0 * 0.06f }, 4, barkC, barkU, 170);
            LeafClump(T.leaf, pal, ep, h * 0.08f, h * 0.16f, 6, cell, crown, crownR, seed * 31 + k * 7 + s, birch);
        }
        LeafClump(T.leaf, pal, bp[3], h * 0.11f, h * 0.19f, 9, cell, crown, crownR, seed * 17 + k, birch);
    }
    // fill the crown so it reads as one mass
    LeafClump(T.leaf, pal, crown, crownR * 0.85f, h * 0.2f, birch ? 16 : 26, cell, crown, crownR, seed * 7 + 99, birch);
    LeafClump(T.leaf, pal, tp.back(), h * 0.1f, h * 0.18f, 8, cell, crown, crownR, seed * 7 + 98, birch);
}

inline void BushCards(MB& m, const Palette& pal, Vector3 b, float s, int seed) {
    Vector3 c = { b.x, b.y + 0.38f * s, b.z };
    LeafClump(m, pal, c, 0.42f * s, 0.55f * s, 12 + (int)(s * 4), H(seed, 1) < 0.5f ? 0 : 1, c, 0.5f * s, seed, false);
}


// defined in LevelProps3D.cpp / Cave3D.cpp
void BuildPlatformRun(MB& mb, TreeMB& tm, const Palette& pal, int xa, int xb, float top, float groundA, float groundB, float rowBottom, int seed, std::vector<Vector3>& glowsOut,
                      const std::function<float(float, float)>& groundUnder);
void BuildClimbTree(MB& mb, TreeMB& tm, const Palette& pal, const world::Level& L, const world::ClimbTree& t, std::vector<MB>& crumbOut);
void BuildMushroom(MB& mb, Vector3 p, float s, int kind, int seed);
void BuildRock(MB& mb, TreeMB& tm, const Palette& pal, Vector3 p, float s, int seed, bool weathered=false);
void BuildRemains(MB& mb, Vector3 p, float dir, int seed);
void Spike(MB& mb, Vector3 base, Vector3 dir, float len, float r, Color c, int seed);
void BuildCaveLedge(MB& mb, float xa, float xb, float top, int seed, const std::function<float(float, float)>& groundUnder, std::vector<Renderer::CaveCrystal>& crystals);
void CrystalCluster(std::vector<Renderer::CaveCrystal>& out, Vector3 p, float s, int seed, bool light);
void BuildBridge(MB& mb, float xa, float xb, float top, int region, bool cave, int seed, std::vector<Vector3>& glowsOut, bool wornDeck, float gap0 = -1, float gap1 = -1);   // gap: a broken stretch of front hand-rope (the way down to the golem)
extern const Color CAVE_ROCK, CAVE_ROCK_DARK, CAVE_MOSS;
// Ruins Deep props (Ruins3D.cpp)
extern const Color RUIN_STONE, RUIN_DARK, RUIN_MOSS, CRYPT_STONE;
void RuinColumn(MB& mb, Vector3 b, float h, float r, bool broken, int seed, Color c);
void RuinArch(MB& mb, Vector3 spring, float rx, float ry, float thick, int seed, Color c);
void RuinWall(MB& mb, Vector3 b, float len, float h, float thick, int arches, float rotY, int seed, Color c);
void RuinBuilding(MB& mb, Vector3 b, float w, float d, float h, int seed, Color c);
Image GenCypressSprays();
void Cypress(TreeMB& tree, MB& sprays, Vector3 b, float h, int seed);
void RuinBlock(MB& mb, Vector3 p, float s, int seed, Color c);
void RuinLedge(MB& mb, float xa, float xb, float top, int seed, const std::function<float(float, float)>& groundUnder, Color c);
void RuinRoad(MB& road, MB& dressing, MB& wet, MB& leaves, const world::Level& L, int c0, int c1);
void Sarcophagus(MB& mb, Vector3 p, float rotY, int seed);
void Bones(MB& mb, Vector3 p, float s, int seed);
inline float xs_seed(int x, int side) { return x * 1.37f + side * 4.1f; }
// lava source: the flow pours out of a tunnel mouth in a rock outcrop behind the road (shared by BuildLavaSource and DrawLava)
inline constexpr float LAVA_LIP_Z = -4.85f;     // front edge of the tunnel floor
inline constexpr float LAVA_MOUTH_Y = 1.4f;     // tunnel floor height above the lava surface on the road
inline constexpr float LAVA_MOUTH_H = 1.7f;     // tunnel opening height
void BuildLavaSource(MB& mb, float xa, float xb, float y, int seed);

// ---- model kit (sculpted parts, hero part ids, transform helpers) - used by Player3D, Hero3D, Creature3D, LevelProps3D

enum PM { PM_THIGH, PM_SHIN, PM_BOOT, PM_UPPER, PM_FORE, PM_HAND, PM_TORSO, PM_SKIRT, PM_HEAD, PM_HAIR, PM_SWORD, PM_BOW, PM_QUIVER, PM_ARROW, PM_HELM_0, PM_HELM_1, PM_HELM_2, PM_SWORD_0, PM_SWORD_1, PM_SWORD_2, PM_BOW_0, PM_BOW_1, PM_BOW_2, PM_WORN_SHIN, PM_WORN_BOOT, PM_WORN_TORSO, PM_WORN_SKIRT, PM_GOLD_SHOULDER, PM_COUNT };

inline const Color kSkin{ 232, 190, 156, 255 }, kHair{ 92, 58, 34, 255 }, kTunic{ 44, 92, 162, 255 }, kVest{ 110, 76, 48, 255 }, kPants{ 66, 54, 46, 255 },
            kBoot{ 64, 44, 32, 255 }, kGlove{ 88, 60, 40, 255 }, kBelt{ 54, 36, 26, 255 }, kSteel{ 212, 218, 228, 255 }, kGold{ 214, 176, 88, 255 };

// smooth grid surface: rows x cols (cols wrap), normals from central differences, oriented away from In(row)
inline void GridSurf(MB& m, int rows, int cols, const std::function<Vector3(int, int)>& P, const std::function<Color(int, int)>& C,
              const std::function<Vector3(int)>& In) {
    std::vector<Vector3> g((size_t)(rows + 1) * cols), nr((size_t)(rows + 1) * cols);
    for (int i = 0; i <= rows; ++i) for (int j = 0; j < cols; ++j) g[(size_t)i * cols + j] = P(i, j);
    auto G = [&](int i, int j) { i = std::clamp(i, 0, rows); j = ((j % cols) + cols) % cols; return g[(size_t)i * cols + j]; };
    for (int i = 0; i <= rows; ++i)
        for (int j = 0; j < cols; ++j) {
            Vector3 n = Vector3CrossProduct(Vector3Subtract(G(i, j + 1), G(i, j - 1)), Vector3Subtract(G(i + 1, j), G(i - 1, j)));
            Vector3 out = Vector3Subtract(G(i, j), In(i));
            if (Vector3Length(n) < 1e-7f) n = out;
            if (Vector3DotProduct(n, out) < 0) n = Vector3Negate(n);
            nr[(size_t)i * cols + j] = Vector3Normalize(n);
        }
    auto Emit = [&](int ia, int ja, int ib, int jb, int ic, int jc, int row) {
        Vector3 a = G(ia, ja), b = G(ib, jb), c = G(ic, jc);
        Vector3 fn = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
        if (Vector3Length(fn) < 1e-10f) return;
        Vector3 cen = Vector3Scale(Vector3Add(Vector3Add(a, b), c), 1.0f / 3);
        Vector3 mid = Vector3Scale(Vector3Add(In(row), In(row + 1)), 0.5f);
        if (Vector3DotProduct(fn, Vector3Subtract(cen, mid)) < 0) { std::swap(ib, ic); std::swap(jb, jc); }
        PushV(m, G(ia, ja), nr[(size_t)ia * cols + ((ja % cols) + cols) % cols], 0, 0, C(ia, ja));
        PushV(m, G(ib, jb), nr[(size_t)ib * cols + ((jb % cols) + cols) % cols], 0, 0, C(ib, jb));
        PushV(m, G(ic, jc), nr[(size_t)ic * cols + ((jc % cols) + cols) % cols], 0, 0, C(ic, jc));
    };
    for (int i = 0; i < rows; ++i)
        for (int j = 0; j < cols; ++j) { Emit(i, j, i, j + 1, i + 1, j + 1, i); Emit(i, j, i + 1, j + 1, i + 1, j, i); }
}

inline void Ellipsoid(MB& m, Vector3 c, Vector3 r, Color col, int lat = 10, int lon = 14, Color col2 = BLANK) {
    GridSurf(m, lat, lon,
        [&](int i, int j) { float th = PI * i / lat, ph = 2 * PI * j / lon; return Vector3{ c.x + std::sin(th) * std::cos(ph) * r.x, c.y + std::cos(th) * r.y, c.z + std::sin(th) * std::sin(ph) * r.z }; },
        [&](int i, int) { return col2.a ? Mix(col, col2, (float)i / lat) : col; },
        [&](int) { return c; });
}

// tapered, rounded limb hanging from the joint along -Y; colour runs c0 -> c1 with an optional hard switch at `cut`
inline void LimbMesh(MB& m, float len, float r0, float r1, Color c0, Color c1, float bulge = 0, float cut = -1, Color c2 = BLANK, float zScale = 1) {
    std::vector<float> ys, rs;
    ys.push_back(r0 * 0.75f); rs.push_back(0);
    ys.push_back(r0 * 0.55f); rs.push_back(r0 * 0.7f);
    for (int k = 0; k <= 8; ++k) {
        float t = k / 8.0f;
        ys.push_back(-len * t);
        rs.push_back((r0 + (r1 - r0) * t) * (1 + bulge * std::sin(PI * t)));
    }
    ys.push_back(-len - r1 * 0.55f); rs.push_back(r1 * 0.7f);
    ys.push_back(-len - r1 * 0.75f); rs.push_back(0);
    int rows = (int)ys.size() - 1;
    GridSurf(m, rows, 12,
        [&](int i, int j) { float a = 2 * PI * j / 12; return Vector3{ std::cos(a) * rs[i], ys[i], std::sin(a) * rs[i] * zScale }; },
        [&](int i, int) {
            float t = std::clamp(-ys[i] / len, 0.0f, 1.0f);
            if (cut >= 0 && t >= cut) return c2;
            return Mix(c0, c1, t);
        },
        [&](int i) { return Vector3{ 0, ys[i], 0 }; });
}

struct Ring { float y, rx, rz; };
inline void Loft(MB& m, const std::vector<Ring>& rings, const std::function<Color(int, float)>& col, bool capBottom, bool capTop) {
    std::vector<Ring> R;
    if (capBottom) R.push_back({ rings.front().y - 0.02f, 0, 0 });
    R.insert(R.end(), rings.begin(), rings.end());
    if (capTop) R.push_back({ rings.back().y + 0.02f, 0, 0 });
    int off = capBottom ? 1 : 0;
    GridSurf(m, (int)R.size() - 1, 16,
        [&](int i, int j) { float a = 2 * PI * j / 16; return Vector3{ std::cos(a) * R[i].rx, R[i].y, std::sin(a) * R[i].rz }; },
        [&](int i, int j) { return col(std::clamp(i - off, 0, (int)rings.size() - 1), std::cos(2 * PI * j / 16)); },
        [&](int i) { return Vector3{ 0, R[i].y, 0 }; });
}

inline Matrix Tz(float x, float y, float z) { return MatrixTranslate(x, y, z); }
inline Matrix Rz(float deg) { return MatrixRotateZ(deg * DEG2RAD); }
inline Matrix Mul(const Matrix& a, const Matrix& b) { return MatrixMultiply(a, b); }

inline Transform HLerp(const Transform& a, const Transform& b, float u) {
    return { Vector3Lerp(a.translation, b.translation, u), QuaternionSlerp(a.rotation, b.rotation, u), Vector3Lerp(a.scale, b.scale, u) };
}
inline Matrix HMat(const Transform& t) {
    return MatrixMultiply(QuaternionToMatrix(t.rotation), MatrixTranslate(t.translation.x, t.translation.y, t.translation.z));
}
} // namespace r3d
using namespace r3d;
