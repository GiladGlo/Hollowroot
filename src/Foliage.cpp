#include "Foliage.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

float Hs(int a, int b, int c = 0) {
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + (uint32_t)c * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFFF) / 16777215.0f;
}
float Vn(float x, float y, int s) {
    float xf = std::floor(x), yf = std::floor(y);
    int xi = (int)xf, yi = (int)yf;
    float fx = x - xf, fy = y - yf;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = Hs(xi, yi, s), b = Hs(xi + 1, yi, s), c = Hs(xi, yi + 1, s), d = Hs(xi + 1, yi + 1, s);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
float Fbm(float x, float y, int s) { return Vn(x, y, s) * 0.5f + Vn(x * 2.03f, y * 2.03f, s + 1) * 0.3f + Vn(x * 4.1f, y * 4.1f, s + 2) * 0.2f; }

struct Canvas {
    int w, h;
    std::vector<float> r, g, b, a;
    Canvas(int W, int Hh) : w(W), h(Hh), r((size_t)W * Hh, 0), g((size_t)W * Hh, 0), b((size_t)W * Hh, 0), a((size_t)W * Hh, 0) {}
    bool wrap = false;   // tileable textures: strokes wrap around the cell instead of clipping
    void Over(int x, int y, float cr, float cg, float cb, float cov, int x0, int y0, int x1, int y1) {
        if (cov <= 0) return;
        if (wrap) {
            int W = x1 - x0, Hh = y1 - y0;
            x = x0 + ((x - x0) % W + W) % W;
            y = y0 + ((y - y0) % Hh + Hh) % Hh;
        } else if (x < x0 || y < y0 || x >= x1 || y >= y1) return;
        size_t i = (size_t)y * w + x;
        float ia = 1 - cov;
        r[i] = cr * cov + r[i] * ia; g[i] = cg * cov + g[i] * ia; b[i] = cb * cov + b[i] * ia;
        a[i] = cov + a[i] * ia;
    }
};

struct Rect { int x0, y0, x1, y1; };

// a single leaf: pointed ellipse with midrib, side veins and a light tip
void Leaf(Canvas& cv, const Rect& cl, float cx, float cy, float len, float wid, float ang, const float* col, float rnd, float point = 0.75f) {
    float ca = std::cos(ang), sa = std::sin(ang);
    int bx0 = (int)(cx - len - 2), bx1 = (int)(cx + len + 2), by0 = (int)(cy - len - 2), by1 = (int)(cy + len + 2);
    for (int py = by0; py <= by1; ++py)
        for (int px = bx0; px <= bx1; ++px) {
            float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
            float u = dx * ca + dy * sa, v = -dx * sa + dy * ca;
            float t = (u + len) / (2 * len);
            if (t <= 0 || t >= 1) continue;
            float hw = wid * std::pow(std::sin(3.14159f * t), point);
            float d = std::fabs(v), cov = std::clamp(hw - d + 0.5f, 0.0f, 1.0f);
            if (cov <= 0) continue;
            float sh = 0.7f + 0.42f * t;
            sh *= v > 0 ? 1.0f : 0.86f;
            if (d < 0.9f && t < 0.92f) sh *= 0.78f;
            float vein = std::fmod(std::fabs((u - d * 0.9f) / (len * 0.22f)) + 10.0f, 1.0f);
            if (vein < 0.07f && d > 1.5f) sh *= 0.9f;
            if (hw - d < 1.4f) sh *= 0.86f;
            sh *= 0.92f + 0.16f * rnd;
            cv.Over(px, py, col[0] * sh, col[1] * sh, col[2] * sh, cov, cl.x0, cl.y0, cl.x1, cl.y1);
        }
}

void Twig(Canvas& cv, const Rect& cl, float x0, float y0, float x1, float y1, float th0, float th1, const float* col) {
    int bx0 = (int)(std::min(x0, x1) - th0 - 2), bx1 = (int)(std::max(x0, x1) + th0 + 2);
    int by0 = (int)(std::min(y0, y1) - th0 - 2), by1 = (int)(std::max(y0, y1) + th0 + 2);
    float vx = x1 - x0, vy = y1 - y0, l2 = vx * vx + vy * vy;
    for (int py = by0; py <= by1; ++py)
        for (int px = bx0; px <= bx1; ++px) {
            float wx = px + 0.5f - x0, wy = py + 0.5f - y0;
            float t = std::clamp((wx * vx + wy * vy) / std::max(l2, 1e-4f), 0.0f, 1.0f);
            float ex = wx - vx * t, ey = wy - vy * t, d = std::sqrt(ex * ex + ey * ey);
            float th = th0 + (th1 - th0) * t, cov = std::clamp(th - d + 0.5f, 0.0f, 1.0f);
            float sh = 0.8f + 0.25f * (ex * -vy + ey * vx > 0 ? 1.0f : 0.0f);
            cv.Over(px, py, col[0] * sh, col[1] * sh, col[2] * sh, cov, cl.x0, cl.y0, cl.x1, cl.y1);
        }
}

// broadleaf cluster: branching twig from the bottom centre, leaves along every twig
void LeafCluster(Canvas& cv, Rect cl, int seed, const float greens[4][3], float lenMin, float lenMax, float widF, float point, int leavesPerTwig) {
    const float twigCol[3] = { 0.33f, 0.24f, 0.16f };
    float W = (float)(cl.x1 - cl.x0), cx = cl.x0 + W / 2, by = (float)cl.y1 - W * 0.04f;
    struct T { float x0, y0, x1, y1; };
    std::vector<T> twigs;
    float tx = cx, ty = by;
    const int segs = 5;
    for (int i = 0; i < segs; ++i) {               // main twig, gently curving up
        float nx = cx + (Hs(seed, i, 1) - 0.5f) * W * 0.12f, ny = by - W * 0.68f * (i + 1) / segs;
        twigs.push_back({ tx, ty, nx, ny });
        tx = nx; ty = ny;
    }
    for (int i = 0; i < 7; ++i) {                  // side twigs, alternating
        const T& m = twigs[1 + i % (segs - 1)];
        float s = (i % 2) ? 1.0f : -1.0f, f = Hs(seed, i, 2);
        float x0 = m.x0 + (m.x1 - m.x0) * f, y0 = m.y0 + (m.y1 - m.y0) * f;
        float ang = -1.5708f + s * (0.6f + 0.5f * Hs(seed, i, 3)), l = W * (0.22f + 0.14f * Hs(seed, i, 4));
        twigs.push_back({ x0, y0, x0 + std::cos(ang) * l, y0 + std::sin(ang) * l });
    }
    for (size_t i = 0; i < twigs.size(); ++i)
        Twig(cv, cl, twigs[i].x0, twigs[i].y0, twigs[i].x1, twigs[i].y1, i < (size_t)segs ? 3.2f : 2.0f, i < (size_t)segs ? 2.2f : 1.0f, twigCol);
    int k = 0;
    for (int pass = 0; pass < 2; ++pass)           // inner darker leaves first, brighter on top
        for (size_t i = 0; i < twigs.size(); ++i) {
            const T& t = twigs[i];
            float ta = std::atan2(t.y1 - t.y0, t.x1 - t.x0);
            for (int j = 0; j < leavesPerTwig; ++j, ++k) {
                float f = (j + 0.5f) / leavesPerTwig, s = (j % 2) ? 1.0f : -1.0f;
                float x = t.x0 + (t.x1 - t.x0) * f, y = t.y0 + (t.y1 - t.y0) * f;
                float len = lenMin + (lenMax - lenMin) * Hs(seed, k, 5);
                float ang = ta + s * (0.55f + 0.6f * Hs(seed, k, 6)) + (pass ? 0.3f * (Hs(seed, k, 7) - 0.5f) : 0);
                float lx = x + std::cos(ang) * len * 0.85f, ly = y + std::sin(ang) * len * 0.85f;
                float g[3];
                const float* base = greens[(int)(Hs(seed, k, 8) * 4) % 4];
                float dim = pass ? 1.0f : 0.72f;
                for (int c = 0; c < 3; ++c) g[c] = base[c] * dim;
                Leaf(cv, cl, lx, ly, len, len * widF, ang, g, Hs(seed, k, 9), point);
            }
            if (pass)                                       // leaf at each twig tip
                Leaf(cv, cl, t.x1 + std::cos(ta) * lenMax * 0.7f, t.y1 + std::sin(ta) * lenMax * 0.7f, lenMax, lenMax * widF, ta, greens[k++ % 4], 0.5f, point);
        }
}

void PineSpray(Canvas& cv, Rect cl, int seed) {
    const float twigCol[3] = { 0.30f, 0.21f, 0.14f };
    float W = (float)(cl.x1 - cl.x0), y = cl.y0 + W * 0.5f;
    auto Y = [&](float x) { float t = (x - cl.x0) / W; return y - 10 + t * t * W * 0.12f; };     // slight droop
    for (int layer = 0; layer < 2; ++layer) {
        for (float x = cl.x0 + 8.0f; x < cl.x1 - 30; x += 3.2f) {
            float t = (x - cl.x0) / W, maxLen = W * (0.24f - 0.14f * t);
            for (int s = -1; s <= 1; s += 2) {
                int k = (int)x * 2 + (s > 0) + layer * 9999;
                float ang = s * (0.5f + 0.45f * Hs(seed, k, 1)) + 0.12f;
                float len = maxLen * (0.6f + 0.4f * Hs(seed, k, 2));
                float x0 = x, y0 = Y(x), x1 = x0 + std::cos(ang) * len, y1 = y0 + std::sin(ang) * len;
                float c0[3] = { 0.10f, 0.25f, 0.16f }, c1[3] = { 0.20f, 0.40f, 0.24f };
                float m = layer ? 1.0f : 0.7f, rr = 0.85f + 0.3f * Hs(seed, k, 3);
                float col[3] = { (c0[0] + (c1[0] - c0[0]) * Hs(seed, k, 4)) * m * rr, (c0[1] + (c1[1] - c0[1]) * Hs(seed, k, 4)) * m * rr, (c0[2] + (c1[2] - c0[2]) * Hs(seed, k, 4)) * m * rr };
                Twig(cv, cl, x0, y0, x1, y1, 1.5f, 0.7f, col);
            }
            if (layer == 0 && Hs(seed, (int)x, 7) < 0.04f) {               // side shoot
                float ang = (Hs(seed, (int)x, 8) < 0.5f ? -1 : 1) * 0.7f;
                Twig(cv, cl, x, Y(x), x + std::cos(ang) * W * 0.18f, Y(x) + std::sin(ang) * W * 0.18f, 1.5f, 0.8f, twigCol);
            }
        }
        if (layer == 0)
            for (float x = cl.x0 + 4.0f; x < cl.x1 - 24; x += 2) Twig(cv, cl, x, Y(x), x + 2, Y(x + 2), 3.0f - 1.8f * (x - cl.x0) / W, 3.0f - 1.8f * (x - cl.x0) / W, twigCol);
    }
}

Image ToImage(const Canvas& cv, const float* fill) {
    Image im = GenImageColor(cv.w, cv.h, BLANK);
    Color* px = (Color*)im.data;
    for (size_t i = 0; i < cv.a.size(); ++i) {
        float a = cv.a[i];
        Color c;
        if (a > 0.003f) {
            c = { (unsigned char)std::clamp(cv.r[i] / a * 255.0f, 0.0f, 255.0f), (unsigned char)std::clamp(cv.g[i] / a * 255.0f, 0.0f, 255.0f),
                  (unsigned char)std::clamp(cv.b[i] / a * 255.0f, 0.0f, 255.0f), (unsigned char)(a * 255) };
        } else {
            c = { (unsigned char)(fill[0] * 255), (unsigned char)(fill[1] * 255), (unsigned char)(fill[2] * 255), 0 };   // no dark halos in mips
        }
        px[i] = c;
    }
    return im;
}

// a clump of grass blades rooted along the bottom of the cell (kind 0 short, 1 tall wild, 2 with flowers, 3 dense low)
void GrassClump(Canvas& cv, Rect cl, int seed, int kind) {
    float W = (float)(cl.x1 - cl.x0), bottom = (float)cl.y1 - 3;
    int n = kind == 3 ? 110 : kind == 1 ? 60 : 80;
    for (int i = 0; i < n; ++i) {
        float bx = cl.x0 + W * (0.12f + 0.76f * Hs(seed, i, 1));
        float hgt = W * (kind == 1 ? 0.55f + 0.38f * Hs(seed, i, 2) : kind == 3 ? 0.25f + 0.2f * Hs(seed, i, 2) : 0.4f + 0.42f * Hs(seed, i, 2));
        float lean = (Hs(seed, i, 3) - 0.5f) * W * 0.35f + (bx - (cl.x0 + W / 2)) * 0.5f;
        float th = (kind == 1 ? 2.2f : 3.0f) * (0.7f + 0.6f * Hs(seed, i, 4));
        float dark = 0.55f + 0.45f * (float)i / n;               // back blades darker
        float g0[3] = { 0.16f, 0.26f, 0.08f }, g1[3];
        if (kind == 1) { g1[0] = 0.62f; g1[1] = 0.62f; g1[2] = 0.30f; }
        else { g1[0] = 0.36f + 0.14f * Hs(seed, i, 5); g1[1] = 0.58f + 0.12f * Hs(seed, i, 6); g1[2] = 0.18f; }
        float px = bx, py = bottom;
        const int segs = 7;
        for (int k = 1; k <= segs; ++k) {
            float t = (float)k / segs;
            float x = bx + lean * t * t, y = bottom - hgt * t;
            float col[3];
            for (int c = 0; c < 3; ++c) col[c] = (g0[c] + (g1[c] - g0[c]) * std::pow(t, 0.7f)) * dark;
            Twig(cv, cl, px, py, x, y, th * (1.0f - 0.85f * (t - 1.0f / segs)), th * (1.0f - 0.85f * t), col);
            px = x; py = y;
        }
        if (kind == 1 && Hs(seed, i, 7) < 0.25f) {                // seed heads
            float col[3] = { 0.66f * dark, 0.6f * dark, 0.36f * dark };
            Leaf(cv, cl, px + lean * 0.05f, py - 8, 10, 3.5f, -1.5708f + lean / W, col, 0.5f, 0.6f);
        }
    }
    if (kind == 2)                                                 // wildflowers
        for (int f = 0; f < 7; ++f) {
            float fx = cl.x0 + W * (0.2f + 0.6f * Hs(seed, f, 8)), fy = bottom - W * (0.45f + 0.35f * Hs(seed, f, 9));
            float stem[3] = { 0.22f, 0.4f, 0.14f };
            Twig(cv, cl, fx + (Hs(seed, f, 10) - 0.5f) * 30, bottom, fx, fy, 2.2f, 1.4f, stem);
            int type = (int)(Hs(seed, f, 11) * 3);
            float pc[3][3] = { { 0.95f, 0.95f, 0.9f }, { 0.98f, 0.82f, 0.2f }, { 0.62f, 0.4f, 0.85f } };
            for (int p = 0; p < 6; ++p) {
                float a = 6.2832f * p / 6 + Hs(seed, f, 12);
                Leaf(cv, cl, fx + std::cos(a) * 7, fy + std::sin(a) * 7, 8, 4.5f, a, pc[type], Hs(seed, f, p), 0.5f);
            }
            float cc[3] = { 0.95f, 0.75f, 0.15f };
            Leaf(cv, cl, fx, fy, 4, 4, 0, cc, 0.5f, 0.3f);
        }
}

} // namespace

Image GenLeafAtlas() {
    const int S = 1024, C = S / 2;
    Canvas cv(S * 2, S);
    const float oak[4][3] = { { 0.30f, 0.50f, 0.16f }, { 0.38f, 0.58f, 0.19f }, { 0.25f, 0.43f, 0.15f }, { 0.46f, 0.60f, 0.20f } };
    const float oakD[4][3] = { { 0.22f, 0.40f, 0.14f }, { 0.28f, 0.47f, 0.16f }, { 0.20f, 0.36f, 0.13f }, { 0.33f, 0.50f, 0.17f } };
    const float birch[4][3] = { { 0.52f, 0.64f, 0.22f }, { 0.60f, 0.70f, 0.26f }, { 0.45f, 0.58f, 0.20f }, { 0.66f, 0.68f, 0.24f } };
    LeafCluster(cv, { 6, 6, C - 6, C - 6 }, 11, oak, 30, 46, 0.42f, 0.75f, 6);
    LeafCluster(cv, { C + 6, 6, S - 6, C - 6 }, 23, oakD, 28, 42, 0.46f, 0.7f, 8);
    LeafCluster(cv, { 6, C + 6, C - 6, S - 6 }, 37, birch, 18, 26, 0.62f, 0.55f, 9);
    PineSpray(cv, { C + 4, C + 4, S - 4, S - 4 }, 41);
    GrassClump(cv, { S, 0, S + C, C }, 51, 0);
    GrassClump(cv, { S + C, 0, 2 * S, C }, 52, 1);
    GrassClump(cv, { S, C, S + C, S }, 53, 2);
    GrassClump(cv, { S + C, C, 2 * S, S }, 54, 3);
    const float fill[3] = { 0.28f, 0.45f, 0.17f };
    return ToImage(cv, fill);
}

Image GenBarkAtlas() {
    const int W = 512, Hh = 512;
    Image im = GenImageColor(W, Hh, BLANK);
    Color* px = (Color*)im.data;
    for (int y = 0; y < Hh; ++y)
        for (int x = 0; x < W; ++x) {
            float r, g, b;
            if (x < W / 2) {                               // rough brown bark with vertical ridges and cracks
                float fx = x / 256.0f, fy = y / 512.0f;
                float ridge = 1.0f - std::fabs(2.0f * Fbm(fx * 9.0f, fy * 2.2f, 3) - 1.0f);
                float fine = Fbm(fx * 40.0f, fy * 14.0f, 7);
                float v = 0.45f + 0.7f * ridge * ridge;
                if (ridge < 0.3f) v *= 0.45f + ridge;
                v *= 0.8f + 0.4f * fine;
                float moss = std::max(0.0f, Fbm(fx * 3, fy * 3, 9) - 0.62f) * 2.5f;
                r = 0.38f * v; g = 0.27f * v; b = 0.18f * v;
                r += (0.30f - r) * moss * 0.6f; g += (0.40f - g) * moss * 0.6f; b += (0.16f - b) * moss * 0.6f;
            } else {                                       // birch: white with dark lenticels and patches
                float fx = (x - 256) / 256.0f, fy = y / 512.0f;
                float n = Fbm(fx * 6, fy * 6, 13), v = 0.82f + 0.15f * n;
                float lent = Fbm(fx * 2.0f, fy * 40.0f, 17);
                if (lent > 0.68f && Fbm(fx * 12, fy * 3, 19) > 0.45f) v *= 0.25f;
                if (Fbm(fx * 3, fy * 2, 23) > 0.72f) v *= 0.35f;
                r = 0.86f * v; g = 0.84f * v; b = 0.78f * v;
            }
            px[y * W + x] = { (unsigned char)std::clamp(r * 255, 0.0f, 255.0f), (unsigned char)std::clamp(g * 255, 0.0f, 255.0f),
                              (unsigned char)std::clamp(b * 255, 0.0f, 255.0f), 255 };
        }
    return im;
}

const char* FOLIAGE_VS = R"(#version 330
in vec3 vertexPosition; in vec3 vertexNormal; in vec4 vertexColor; in vec2 vertexTexCoord;
uniform mat4 matModel; uniform mat4 matNormal; uniform mat4 matView; uniform mat4 matProjection;
uniform float uTime;
out vec3 fragPos; out vec3 fragNormal; out vec4 fragColor; out vec2 fragTexCoord;
void main() {
    vec4 wp = matModel * vec4(vertexPosition, 1.0);
    float sway = 1.0 - vertexColor.a;
    float ph = uTime * 1.6 + wp.x * 0.4 + wp.z * 0.25;
    wp.x += (sin(ph) * 0.07 + sin(ph * 2.7 + wp.y) * 0.025) * sway;
    wp.y += sin(ph * 1.9 + wp.x) * 0.02 * sway;
    wp.z += cos(ph * 0.8) * 0.04 * sway;
    fragPos = wp.xyz;
    fragNormal = normalize(mat3(matNormal) * vertexNormal);
    fragColor = vertexColor;
    fragTexCoord = vertexTexCoord;
    gl_Position = matProjection * matView * wp;
})";

const char* FOLIAGE_FS = R"(#version 330
in vec3 fragPos; in vec3 fragNormal; in vec4 fragColor; in vec2 fragTexCoord;
uniform sampler2D texture0; uniform vec4 colDiffuse;
uniform vec3 sunDir; uniform vec3 sunColor; uniform vec3 skyAmb; uniform vec3 groundAmb;
uniform vec3 fogColor; uniform float fogNear; uniform float fogFar; uniform vec3 viewPos;
uniform mat4 lightVP; uniform sampler2D shadowMap; uniform float shadowTexel;
uniform int numLights; uniform vec4 lightPos[16]; uniform vec4 lightCol[16];
out vec4 finalColor;
float Shadow() {
    vec4 lp = lightVP * vec4(fragPos, 1.0);
    lp.xyz /= lp.w; lp.xyz = lp.xyz * 0.5 + 0.5;
    if (lp.x < 0.0 || lp.x > 1.0 || lp.y < 0.0 || lp.y > 1.0 || lp.z > 1.0) return 1.0;
    float s = 0.0;
    for (int x = -2; x <= 2; x++)
        for (int y = -2; y <= 2; y++)
            s += (lp.z - 0.0025 > texture(shadowMap, lp.xy + vec2(x, y) * shadowTexel).r) ? 0.0 : 1.0;
    return s / 25.0;
}
void main() {
    vec4 tex = texture(texture0, fragTexCoord);
    if (tex.a < 0.42) discard;
    vec3 base = tex.rgb * fragColor.rgb * colDiffuse.rgb;
    vec3 n = normalize(fragNormal);
    vec3 v = normalize(viewPos - fragPos);
    float sh = Shadow();
    float wrap = clamp(dot(n, -sunDir) * 0.6 + 0.4, 0.0, 1.0);
    float trans = pow(max(dot(v, sunDir), 0.0), 2.0) * 0.55;                  // sunlight through the leaves
    vec3 light = mix(groundAmb, skyAmb, n.y * 0.5 + 0.5) + sunColor * (wrap * sh + trans * (0.35 + 0.65 * sh));
    for (int i = 0; i < numLights; i++) {
        float l = length(lightPos[i].xyz - fragPos);
        float att = clamp(1.0 - l / lightPos[i].w, 0.0, 1.0);
        light += lightCol[i].rgb * lightCol[i].a * att * att * 0.7;
    }
    vec3 col = 1.0 - exp(-base * light * 1.45);
    float low = clamp((1.5 - fragPos.y) / 8.0, 0.0, 1.0);
    col *= 1.0 - low * 0.7;
    float fog = clamp((length(viewPos - fragPos) - fogNear) / (fogFar - fogNear), 0.0, 1.0);
    finalColor = vec4(mix(col, fogColor, fog), 1.0);
})";

const char* FOLIAGE_DEPTH_VS = R"(#version 330
in vec3 vertexPosition; in vec4 vertexColor; in vec2 vertexTexCoord;
uniform mat4 matModel; uniform mat4 matView; uniform mat4 matProjection; uniform float uTime;
out vec2 fragTexCoord;
void main() {
    vec4 wp = matModel * vec4(vertexPosition, 1.0);
    float sway = 1.0 - vertexColor.a;
    float ph = uTime * 1.6 + wp.x * 0.4 + wp.z * 0.25;
    wp.x += (sin(ph) * 0.07 + sin(ph * 2.7 + wp.y) * 0.025) * sway;
    fragTexCoord = vertexTexCoord;
    gl_Position = matProjection * matView * wp;
})";

const char* FOLIAGE_DEPTH_FS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
out vec4 finalColor;
void main() {
    if (texture(texture0, fragTexCoord).a < 0.42) discard;
    finalColor = vec4(1.0);
})";

// ------------------------------------------------------------------ ground: tileable atlas (height in alpha) + triplanar shader

namespace {
float PVn(float x, float y, int P, int s) {           // periodic value noise (tiles every P units)
    float xf = std::floor(x), yf = std::floor(y);
    int xi = (int)xf, yi = (int)yf;
    float fx = x - xf, fy = y - yf;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    auto L = [&](int a, int b) { return Hs(((a % P) + P) % P, ((b % P) + P) % P, s); };
    float a = L(xi, yi), b = L(xi + 1, yi), c = L(xi, yi + 1), d = L(xi + 1, yi + 1);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
float PFbm(float u, float v, int P, int s) {           // u, v in [0,1) -> tileable fbm
    return PVn(u * P, v * P, P, s) * 0.5f + PVn(u * P * 2, v * P * 2, P * 2, s + 1) * 0.3f + PVn(u * P * 4, v * P * 4, P * 4, s + 2) * 0.2f;
}
}

Image GenGroundAtlas() {
    const int S = 1024, C = 512;
    Canvas cv(S, S);
    std::vector<float> ht((size_t)S * S, 0.3f);
    auto Base = [&](int cx, int cy, auto&& fn) {
        for (int y = 0; y < C; ++y)
            for (int x = 0; x < C; ++x) {
                float r, g, b, h;
                fn(x / (float)C, y / (float)C, r, g, b, h);
                size_t i = (size_t)(cy + y) * S + cx + x;
                cv.r[i] = r; cv.g[i] = g; cv.b[i] = b; cv.a[i] = 1; ht[i] = h;
            }
    };
    // 0 grass ground (seen from above)
    Base(0, 0, [](float u, float v, float& r, float& g, float& b, float& h) {
        float n = PFbm(u, v, 6, 101); r = 0.16f + 0.1f * n; g = 0.24f + 0.12f * n; b = 0.09f; h = 0.25f + 0.2f * n; });
    // 1 soil
    Base(C, 0, [](float u, float v, float& r, float& g, float& b, float& h) {
        float n = PFbm(u, v, 8, 111), f = PFbm(u, v, 32, 113);
        float m = 0.7f + 0.45f * n * (0.7f + 0.3f * f); r = 0.36f * m; g = 0.27f * m; b = 0.19f * m; h = 0.3f + 0.25f * n + 0.1f * f; });
    // 2 cliff rock: warped horizontal strata with cracks
    Base(0, C, [](float u, float v, float& r, float& g, float& b, float& h) {
        float warp = PFbm(u, v, 3, 121) * 0.12f;
        float layer = (v + warp) * 7.0f, li = std::floor(layer), lf = layer - li;
        float tone = Hs((int)li & 7, 3, 129);                          // each stratum its own tone
        float edge = std::min(1.0f, std::min(lf, 1.0f - lf) * 14.0f);   // dark seams between layers
        float ridge = 1.0f - std::fabs(2.0f * PFbm(u, v, 6, 123) - 1.0f);
        float crack = ridge > 0.972f ? 0.6f : 1.0f;
        float f = PFbm(u, v, 32, 125), g2 = PFbm(u, v, 12, 126);
        float m = (0.62f + 0.28f * tone + 0.18f * f + 0.1f * g2) * (0.55f + 0.45f * edge) * crack;
        r = (0.46f + 0.06f * tone) * m; g = (0.41f + 0.02f * tone) * m; b = 0.36f * m;
        h = (0.4f + 0.3f * lf * edge + 0.2f * f) * crack; });
    // 3 forest floor: dark humus with moss
    Base(C, C, [](float u, float v, float& r, float& g, float& b, float& h) {
        float n = PFbm(u, v, 6, 131), moss = std::min(1.0f, std::max(0.0f, PFbm(u, v, 4, 133) - 0.45f) * 3);
        r = 0.22f + 0.08f * n; g = 0.17f + 0.07f * n; b = 0.11f;
        r += (0.25f - r) * moss; g += (0.38f - g) * moss; b += (0.13f - b) * moss; h = 0.3f + 0.2f * n; });
    cv.wrap = true;
    auto Stamp = [&](Rect cl, int x, int y, float hv) { x = cl.x0 + ((x - cl.x0) % C + C) % C; y = cl.y0 + ((y - cl.y0) % C + C) % C; float& h = ht[(size_t)y * S + x]; h = std::max(h, hv); };
    // grass blades over cell 0
    {
        Rect cl{ 0, 0, C, C };
        for (int i = 0; i < 9000; ++i) {
            float x0 = Hs(i, 1, 201) * C, y0 = Hs(i, 2, 201) * C, a = Hs(i, 3, 201) * 6.2832f, l = 5 + 11 * Hs(i, 4, 201);
            float c[3] = { 0.22f + 0.2f * Hs(i, 5, 201), 0.38f + 0.24f * Hs(i, 6, 201), 0.12f + 0.06f * Hs(i, 7, 201) };
            float sh = 0.75f + 0.35f * (float)i / 9000;
            for (float& q : c) q *= sh;
            Twig(cv, cl, x0, y0, x0 + std::cos(a) * l, y0 + std::sin(a) * l, 1.6f, 0.6f, c);
            Stamp(cl, (int)(x0 + std::cos(a) * l * 0.5f), (int)(y0 + std::sin(a) * l * 0.5f), 0.55f + 0.4f * (float)i / 9000);
        }
    }
    // pebbles over soil (cell 1) and a few on rock / forest floor
    auto Pebbles = [&](Rect cl, int n, int seed, float scale) {
        for (int i = 0; i < n; ++i) {
            float x0 = cl.x0 + Hs(i, 1, seed) * C, y0 = cl.y0 + Hs(i, 2, seed) * C, rr = (3 + 8 * Hs(i, 3, seed) * Hs(i, 3, seed)) * scale;
            float base = 0.35f + 0.3f * Hs(i, 4, seed);
            for (int y = (int)(y0 - rr - 2); y <= (int)(y0 + rr + 2); ++y)
                for (int x = (int)(x0 - rr - 2); x <= (int)(x0 + rr + 2); ++x) {
                    float dx = (x - x0) / rr, dy = (y - y0) / (rr * 0.8f), d = dx * dx + dy * dy;
                    if (d > 1.15f) continue;
                    if (d > 1.0f) { float c[3] = { 0.12f, 0.09f, 0.07f }; cv.Over(x, y, c[0], c[1], c[2], 0.5f, cl.x0, cl.y0, cl.x1, cl.y1); continue; }
                    float lit = 0.75f + 0.4f * (-dx - dy) * 0.5f;
                    float c[3] = { base * lit * 1.05f, base * lit, base * lit * 0.92f };
                    cv.Over(x, y, c[0], c[1], c[2], 1.0f, cl.x0, cl.y0, cl.x1, cl.y1);
                    Stamp(cl, x, y, 0.6f + 0.4f * (1 - d));
                }
        }
    };
    Pebbles({ C, 0, S, C }, 160, 301, 1.0f);
    // leaf litter + twigs on the forest floor (cell 3)
    {
        Rect cl{ C, C, S, S };
        const float lc[5][3] = { { 0.40f, 0.29f, 0.15f }, { 0.46f, 0.35f, 0.17f }, { 0.32f, 0.24f, 0.14f }, { 0.36f, 0.36f, 0.17f }, { 0.42f, 0.26f, 0.13f } };
        for (int i = 0; i < 220; ++i) {
            float x0 = C + Hs(i, 1, 401) * C, y0 = C + Hs(i, 2, 401) * C, l = 9 + 9 * Hs(i, 3, 401);
            Leaf(cv, cl, x0, y0, l, l * 0.45f, Hs(i, 4, 401) * 6.28f, lc[i % 5], Hs(i, 5, 401));
            Stamp(cl, (int)x0, (int)y0, 0.6f);
        }
        float tc[3] = { 0.28f, 0.2f, 0.13f };
        for (int i = 0; i < 25; ++i) {
            float x0 = C + Hs(i, 6, 401) * C, y0 = C + Hs(i, 7, 401) * C, a = Hs(i, 8, 401) * 6.28f, l = 25 + 40 * Hs(i, 9, 401);
            Twig(cv, cl, x0, y0, x0 + std::cos(a) * l, y0 + std::sin(a) * l, 2.2f, 1.2f, tc);
        }
    }
    Image im = GenImageColor(S, S, BLANK);
    Color* px = (Color*)im.data;
    for (size_t i = 0; i < (size_t)S * S; ++i) {
        float a = std::max(cv.a[i], 1e-4f);
        px[i] = { (unsigned char)std::clamp(cv.r[i] / a * 255.0f, 0.0f, 255.0f), (unsigned char)std::clamp(cv.g[i] / a * 255.0f, 0.0f, 255.0f),
                  (unsigned char)std::clamp(cv.b[i] / a * 255.0f, 0.0f, 255.0f), (unsigned char)std::clamp(ht[i] * 255.0f, 0.0f, 255.0f) };
    }
    return im;
}

const char* GROUND_VS = R"(#version 330
in vec3 vertexPosition; in vec3 vertexNormal; in vec4 vertexColor; in vec2 vertexTexCoord;
uniform mat4 matModel; uniform mat4 matNormal; uniform mat4 matView; uniform mat4 matProjection;
out vec3 fragPos; out vec3 fragNormal; out vec4 fragColor; out vec2 fragMask;
void main() {
    vec4 wp = matModel * vec4(vertexPosition, 1.0);
    fragPos = wp.xyz;
    fragNormal = normalize(mat3(matNormal) * vertexNormal);
    fragColor = vertexColor;
    fragMask = vertexTexCoord;
    gl_Position = matProjection * matView * wp;
})";

const char* GROUND_FS = R"(#version 330
in vec3 fragPos; in vec3 fragNormal; in vec4 fragColor; in vec2 fragMask;
uniform sampler2D texture0; uniform vec4 colDiffuse; uniform int underground;
uniform vec3 sunDir; uniform vec3 sunColor; uniform vec3 skyAmb; uniform vec3 groundAmb;
uniform vec3 fogColor; uniform float fogNear; uniform float fogFar; uniform vec3 viewPos;
uniform mat4 lightVP; uniform sampler2D shadowMap; uniform float shadowTexel;
uniform int numLights; uniform vec4 lightPos[16]; uniform vec4 lightCol[16];
out vec4 finalColor;
// sample one 512px cell of the 2x2 atlas with tiling + correct mip selection
vec4 Cell(int c, vec2 p) {
    vec2 off = vec2(float(c % 2), float(c / 2)) * 0.5;
    vec2 uv = off + 0.004 + fract(p) * 0.492;
    return textureGrad(texture0, uv, dFdx(p) * 0.492, dFdy(p) * 0.492);
}
float Hn(vec2 p) { return fract(sin(dot(floor(p), vec2(127.1, 311.7))) * 43758.5453); }
float Vn(vec2 p) {
    vec2 f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hn(p), Hn(p + vec2(1, 0)), f.x), mix(Hn(p + vec2(0, 1)), Hn(p + vec2(1, 1)), f.x), f.y);
}
// material for one projection: blend two cells by mask, using the height (alpha) for a natural edge
vec4 Mat(int a, int b, vec2 p, float m) {
    vec4 A = Cell(a, p), B = Cell(b, p);
    float t = smoothstep(0.4, 0.6, m + (B.a - A.a) * 0.35);
    return mix(A, B, t);
}
float Shadow(vec3 n) {
    vec4 lp = lightVP * vec4(fragPos, 1.0);
    lp.xyz /= lp.w; lp.xyz = lp.xyz * 0.5 + 0.5;
    if (lp.x < 0.0 || lp.x > 1.0 || lp.y < 0.0 || lp.y > 1.0 || lp.z > 1.0) return 1.0;
    float bias = 0.0004 + 0.0012 * (1.0 - max(dot(n, -sunDir), 0.0));
    float s = 0.0;
    for (int x = -2; x <= 2; x++)
        for (int y = -2; y <= 2; y++)
            s += (lp.z - bias > texture(shadowMap, lp.xy + vec2(x, y) * shadowTexel).r) ? 0.0 : 1.0;
    return s / 25.0;
}
void main() {
    vec3 n0 = normalize(fragNormal);
    vec3 w = pow(abs(n0), vec3(4.0)); w /= (w.x + w.y + w.z);
    float litter = smoothstep(0.55, 0.75, Vn(fragPos.xz * 0.35) * 0.7 + fragMask.x * 0.5);
    vec2 pTop = fragPos.xz * 0.55, pFront = fragPos.xy * vec2(0.62, 0.55), pSide = fragPos.zy * vec2(0.62, 0.55);
    vec4 top = Mat(0, 1, pTop, fragMask.x);
    top = mix(top, Cell(3, pTop), litter * (1.0 - fragMask.x) * 0.8);
    if (underground == 1) top = mix(Mat(1, 2, pTop, fragMask.y), Cell(1, pTop), fragMask.x * 0.6);   // caves / ruins: rock and gravel, no grass or leaf litter
    vec4 front = Mat(1, 2, pFront, fragMask.y);
    vec4 side = Mat(1, 2, pSide, fragMask.y);
    vec4 tex = top * w.y + front * w.z + side * w.x;
    // bump from the height channel (finite differences in screen space)
    float hgt = tex.a;
    vec3 dpx = dFdx(fragPos), dpy = dFdy(fragPos);
    float dhx = dFdx(hgt), dhy = dFdy(hgt);
    vec3 r1 = cross(dpy, n0), r2 = cross(n0, dpx);
    float det = dot(dpx, r1);
    vec3 grad = sign(det) * (dhx * r1 + dhy * r2);
    vec3 n = normalize(abs(det) * n0 - grad * 0.12);
    vec3 base = tex.rgb * fragColor.rgb * 1.5 * colDiffuse.rgb;
    float ndl = max(dot(n, -sunDir), 0.0);
    float sh = ndl > 0.0 ? Shadow(n0) : 0.0;
    float cavity = mix(0.65, 1.1, hgt);
    vec3 light = (mix(groundAmb, skyAmb, n.y * 0.5 + 0.5) * cavity) + sunColor * ndl * sh;
    for (int i = 0; i < numLights; i++) {
        vec3 d = lightPos[i].xyz - fragPos;
        float l = length(d);
        float att = clamp(1.0 - l / lightPos[i].w, 0.0, 1.0);
        light += lightCol[i].rgb * lightCol[i].a * att * att * (0.35 + 0.65 * max(dot(n, d / max(l, 0.001)), 0.0));
    }
    vec3 col = 1.0 - exp(-base * light * 1.4);
    float low = clamp((1.5 - fragPos.y) / 8.0, 0.0, 1.0);
    col *= 1.0 - low * 0.7;
    float fog = clamp((length(viewPos - fragPos) - fogNear) / (fogFar - fogNear), 0.0, 1.0);
    finalColor = vec4(mix(col, fogColor, fog), 1.0);
})";
