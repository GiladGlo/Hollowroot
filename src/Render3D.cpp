#include "Render3D.h"
#include "Game.h"
#include "Foliage.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr float ZF = 1.0f;     // front edge of the walkable strip
constexpr float ZB = -4.0f;    // back edge of the walkable strip
constexpr int   SHADOW_RES = 2048;

// ------------------------------------------------------------------ shaders (embedded, GLSL 330)

const char* LIT_VS = R"(#version 330
in vec3 vertexPosition; in vec3 vertexNormal; in vec4 vertexColor; in vec2 vertexTexCoord;
uniform mat4 matModel; uniform mat4 matNormal; uniform mat4 matView; uniform mat4 matProjection;
uniform float uTime;
out vec3 fragPos; out vec3 fragNormal; out vec4 fragColor; out vec2 fragTexCoord;
void main() {
    vec4 wp = matModel * vec4(vertexPosition, 1.0);
    float sway = 1.0 - vertexColor.a;                       // vertex alpha < 1 marks foliage that moves in the wind
    if (sway > 0.0) {
        wp.x += sin(uTime * 1.7 + wp.x * 0.45 + wp.z * 0.3) * 0.10 * sway;
        wp.z += cos(uTime * 1.3 + wp.x * 0.35) * 0.05 * sway;
    }
    fragPos = wp.xyz;
    fragNormal = normalize(mat3(matNormal) * vertexNormal);
    fragColor = vertexColor;
    fragTexCoord = vertexTexCoord;
    gl_Position = matProjection * matView * wp;
})";

const char* LIT_FS = R"(#version 330
in vec3 fragPos; in vec3 fragNormal; in vec4 fragColor; in vec2 fragTexCoord;
uniform sampler2D texture0; uniform vec4 colDiffuse;
uniform vec3 sunDir; uniform vec3 sunColor; uniform vec3 skyAmb; uniform vec3 groundAmb;
uniform vec3 viewPos; uniform vec3 fogColor; uniform float fogNear; uniform float fogFar;
uniform mat4 lightVP; uniform sampler2D shadowMap; uniform float shadowTexel;
uniform int numLights; uniform vec4 lightPos[8]; uniform vec4 lightCol[8];
uniform float emissive;
out vec4 finalColor;
float Shadow(vec3 n) {
    vec4 lp = lightVP * vec4(fragPos, 1.0);
    lp.xyz /= lp.w; lp.xyz = lp.xyz * 0.5 + 0.5;
    if (lp.x < 0.0 || lp.x > 1.0 || lp.y < 0.0 || lp.y > 1.0 || lp.z > 1.0) return 1.0;
    float bias = 0.0004 + 0.0012 * (1.0 - max(dot(n, -sunDir), 0.0));
    float s = 0.0;
    for (int x = -1; x <= 1; x++)
        for (int y = -1; y <= 1; y++)
            s += (lp.z - bias > texture(shadowMap, lp.xy + vec2(x, y) * shadowTexel).r) ? 0.0 : 1.0;
    return s / 9.0;
}
void main() {
    vec3 base = fragColor.rgb * colDiffuse.rgb * texture(texture0, fragTexCoord).rgb;
    float dist = length(viewPos - fragPos);
    float fog = clamp((dist - fogNear) / (fogFar - fogNear), 0.0, 1.0);
    if (emissive > 0.0) {
        finalColor = vec4(mix(base * emissive, fogColor, fog * 0.6), colDiffuse.a);
        return;
    }
    vec3 n = normalize(fragNormal);
    float ndl = max(dot(n, -sunDir), 0.0);
    float sh = ndl > 0.0 ? Shadow(n) : 0.0;
    vec3 light = mix(groundAmb, skyAmb, n.y * 0.5 + 0.5) + sunColor * ndl * sh;
    for (int i = 0; i < numLights; i++) {
        vec3 d = lightPos[i].xyz - fragPos;
        float l = length(d);
        float att = clamp(1.0 - l / lightPos[i].w, 0.0, 1.0);
        light += lightCol[i].rgb * lightCol[i].a * att * att * (0.35 + 0.65 * max(dot(n, d / max(l, 0.001)), 0.0));
    }
    vec3 v = normalize(viewPos - fragPos);
    float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0);
    vec3 col = base * light + rim * sunColor * 0.18 * (0.4 + 0.6 * sh);
    float low = clamp((1.5 - fragPos.y) / 8.0, 0.0, 1.0);       // depth darkening for pits / underground
    col *= 1.0 - low * 0.7;
    col = 1.0 - exp(-col * 1.4);                                 // filmic exposure curve
    col = mix(col, fogColor, fog);
    finalColor = vec4(col, colDiffuse.a);
})";

const char* DEPTH_VS = R"(#version 330
in vec3 vertexPosition; in vec4 vertexColor;
uniform mat4 matModel; uniform mat4 matView; uniform mat4 matProjection; uniform float uTime;
void main() {
    vec4 wp = matModel * vec4(vertexPosition, 1.0);
    float sway = 1.0 - vertexColor.a;
    if (sway > 0.0) wp.x += sin(uTime * 1.7 + wp.x * 0.45 + wp.z * 0.3) * 0.10 * sway;
    gl_Position = matProjection * matView * wp;
})";

const char* DEPTH_FS = R"(#version 330
out vec4 finalColor;
void main() { finalColor = vec4(1.0); })";

const char* POST_FS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0; uniform sampler2D depthTex;
uniform vec2 texel; uniform float focus; uniform float nearP; uniform float farP; uniform float blurPx;
uniform vec2 sunUV; uniform vec3 rayCol; uniform float rayStrength;
out vec4 finalColor;
float Lin(float d) { float z = d * 2.0 - 1.0; return 2.0 * nearP * farP / (farP + nearP - z * (farP - nearP)); }
float CoC(float z) { return max(smoothstep(focus + 3.0, focus + 40.0, z) * 0.85, smoothstep(focus - 2.0, focus - 6.5, z)); }
vec3 Bright(vec2 uv) {
    vec3 c = texture(texture0, uv).rgb;
    return c * smoothstep(0.86, 1.0, max(max(c.r, c.g), c.b));
}
void main() {
    vec2 uv = fragTexCoord;
    float z = Lin(texture(depthTex, uv).r);
    float coc = CoC(z);
    // depth of field: tilt-shift diorama look, foreground blur may spill over sharp background
    vec3 c = texture(texture0, uv).rgb, acc = c;
    float tw = 1.0;
    for (int i = 0; i < 28; i++) {
        float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) / 28.0);
        vec2 suv = uv + vec2(cos(a), sin(a)) * r * blurPx * texel;
        float sz = Lin(texture(depthTex, suv).r), sc = CoC(sz);
        float reach = sz < z ? sc : min(sc, coc);
        float w = smoothstep(r - 0.15, r, reach);
        acc += texture(texture0, suv).rgb * w; tw += w;
    }
    c = acc / tw;
    // bloom
    vec3 bloom = vec3(0.0); float bt = 0.0;
    for (int i = 0; i < 24; i++) {
        float a = float(i) * 2.39996, r = sqrt(float(i) + 0.5);
        float w = 1.0 / (1.0 + r * 0.6);
        bloom += Bright(uv + vec2(cos(a), sin(a)) * r * texel * 5.0) * w; bt += w;
    }
    c += bloom / bt * 1.1;
    // god rays: march toward the sun through the sky mask (depth == far)
    vec2 st = (sunUV - uv) / 28.0, p = uv;
    float rays = 0.0, decay = 1.0;
    for (int i = 0; i < 28; i++) {
        p += st;
        rays += step(0.99999, texture(depthTex, clamp(p, 0.0, 1.0)).r) * decay;
        decay *= 0.95;
    }
    float sunDist = length((uv - sunUV) * vec2(texel.y / texel.x, 1.0));
    c += rayCol * (rays / 28.0) * rayStrength * (1.0 - smoothstep(0.0, 1.2, sunDist));
    // grade + vignette
    float luma = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(luma), c, 1.15);
    c = (c - 0.5) * 1.07 + 0.5;
    c *= vec3(1.03, 1.0, 0.96);
    c *= 1.0 - smoothstep(0.42, 0.95, distance(uv, vec2(0.5))) * 0.6;
    finalColor = vec4(c, 1.0);
})";

// ------------------------------------------------------------------ helpers

float H(int a, int b, int c = 0) {
    uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u + (uint32_t)c * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFFF) / 16777215.0f;
}
unsigned char U8(float v) { return (unsigned char)std::clamp(v, 0.0f, 255.0f); }
Color Shade(Color c, float f) { return { U8(c.r * f), U8(c.g * f), U8(c.b * f), c.a }; }
Color Mix(Color a, Color b, float t) {
    return { U8(a.r + (b.r - a.r) * t), U8(a.g + (b.g - a.g) * t), U8(a.b + (b.b - a.b) * t), U8(a.a + (b.a - a.a) * t) };
}
Vector3 V3(Color c) { return { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f }; }
Vector3 Lerp3(Vector3 a, Vector3 b, float t) { return Vector3Lerp(a, b, t); }

Matrix Box(Vector3 size, Vector3 at) { return MatrixMultiply(MatrixScale(size.x, size.y, size.z), MatrixTranslate(at.x, at.y, at.z)); }
// limb hanging down from a pivot, rotated about z (swing in the facing plane)
Matrix Limb(Vector3 size, Vector3 pivot, float angDeg, float along = 0) {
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
        Vector3 t = { base.x + lean, base.y + h, base.z + lean * 0.3f };
        Tri(l, r, t, col, 255, 255, 0);
        Tri(r, l, t, Shade(col, 0.85f), 255, 255, 0);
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
float VN(float x, float y, int s) {
    float xf = std::floor(x), yf = std::floor(y);
    int xi = (int)xf, yi = (int)yf;
    float fx = x - xf, fy = y - yf;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = H(xi, yi, s), b = H(xi + 1, yi, s), c = H(xi, yi + 1, s), d = H(xi + 1, yi + 1, s);
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
float FBM(float x, float y, int s) { return VN(x, y, s) * 0.55f + VN(x * 2.1f, y * 2.1f, s + 1) * 0.3f + VN(x * 4.3f, y * 4.3f, s + 2) * 0.15f; }
Color WithA(Color c, unsigned char a) { c.a = a; return c; }

// extra builders that need per-vertex colours / transforms
void TriC(MB& mb, Vector3 a, Vector3 b, Vector3 c, Color ca, Color cb, Color cc) {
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
void QuadC(MB& mb, Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color ca, Color cb, Color cc, Color cd) {
    TriC(mb, a, b, c, ca, cb, cc);
    TriC(mb, a, c, d, ca, cc, cd);
}
// two-segment curved grass blade, double sided, root -> tip colour gradient, tip sways
void Blade2(MB& mb, Vector3 b, float h, float lean, float w, Color root, Color tip) {
    Vector3 m = { b.x + lean * 0.3f, b.y + h * 0.55f, b.z + lean * 0.1f }, t = { b.x + lean, b.y + h, b.z + lean * 0.3f };
    Color r = WithA(root, 255), mc = WithA(Mix(root, tip, 0.55f), 140), tc = WithA(tip, 0);
    Vector3 l0 = { b.x - w, b.y, b.z }, r0 = { b.x + w, b.y, b.z }, l1 = { m.x - w * 0.6f, m.y, m.z }, r1 = { m.x + w * 0.6f, m.y, m.z };
    QuadC(mb, l0, r0, r1, l1, r, r, mc, mc);
    QuadC(mb, r0, l0, l1, r1, r, r, mc, mc);
    TriC(mb, l1, r1, t, mc, mc, tc);
    TriC(mb, r1, l1, t, mc, mc, tc);
}
// generic prism along local +Y, transformed by m
void PrismM(MB& mb, const Matrix& m, float r0, float r1, float len, int seg, Color col, unsigned char swayTop = 255) {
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
void Fern(MB& mb, Vector3 b, float s, Color col, int seed) {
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
Palette MakePalette(int depth) {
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
    return p;
}


// ------------------------------------------------------------------ textured ground + grass tufts
void PushV(MB& m, Vector3 p, Vector3 n, float u, float v, Color c);
// ground vertex: texcoord carries the material mask (x = soil on top surfaces, y = rock on walls); tint 170 = neutral
void GQuad(MB& g, const Vector3 p[4], const Vector3 n[4], const Vector2 m[4], const Color c[4]) {
    const int ix[6] = { 0, 1, 2, 0, 2, 3 };
    for (int k : ix) PushV(g, p[k], n[k], m[k].x, m[k].y, c[k]);
}
// two crossed alpha-tested grass cards rooted at p (leaf atlas cells 2/3/6/7)
void GrassTuft(MB& m, Vector3 p, float h, float w, int cell, Color tint, float yaw) {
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

void PushV(MB& m, Vector3 p, Vector3 n, float u, float v, Color c) {
    m.p.insert(m.p.end(), { p.x, p.y, p.z });
    m.n.insert(m.n.end(), { n.x, n.y, n.z });
    m.c.insert(m.c.end(), { c.r, c.g, c.b, c.a });
    m.t.insert(m.t.end(), { u, v });
}
// smooth-shaded textured tube along a polyline (bark atlas: u0 = 0 brown, 0.5 birch)
void Tube(MB& m, const std::vector<Vector3>& pts, const std::vector<float>& rad, int sides, Color col, float u0, unsigned char swayTip = 255) {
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
void Card(MB& m, Vector3 c, Vector3 U, Vector3 V, int cell, Color col, Vector3 nrm) {
    float u0 = (cell % 4) * 0.25f + 0.002f, v0 = (cell / 4) * 0.5f + 0.004f, u1 = u0 + 0.246f, v1 = v0 + 0.492f;
    Vector3 a = Vector3Subtract(Vector3Subtract(c, U), V), b = Vector3Subtract(Vector3Add(c, U), V);
    Vector3 cc = Vector3Add(Vector3Add(c, U), V), d = Vector3Add(Vector3Subtract(c, U), V);
    PushV(m, a, nrm, u0, v1, col); PushV(m, b, nrm, u1, v1, col); PushV(m, cc, nrm, u1, v0, col);
    PushV(m, a, nrm, u0, v1, col); PushV(m, cc, nrm, u1, v0, col); PushV(m, d, nrm, u0, v0, col);
}
Vector3 RotV(Vector3 v, float yaw, float pitch, float roll) {
    Matrix r = MatrixMultiply(MatrixMultiply(MatrixRotateZ(roll), MatrixRotateX(pitch)), MatrixRotateY(yaw));
    return Vector3Transform(v, r);
}
// a broadleaf canopy cluster of cards around a point
void LeafClump(MB& m, const Palette& pal, Vector3 at, float spread, float size, int count, int cell, Vector3 crown, float crownR, int seed, bool birch) {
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

void Tree(TreeMB& T, const Palette& pal, Vector3 b, float h, int seed) {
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

void BushCards(MB& m, const Palette& pal, Vector3 b, float s, int seed) {
    Vector3 c = { b.x, b.y + 0.38f * s, b.z };
    LeafClump(m, pal, c, 0.42f * s, 0.55f * s, 12 + (int)(s * 4), H(seed, 1) < 0.5f ? 0 : 1, c, 0.5f * s, seed, false);
}

} // namespace

// ================================================================== lifecycle

void Renderer::Init() {
    lit = LoadShaderFromMemory(LIT_VS, LIT_FS);
    depthSh = LoadShaderFromMemory(DEPTH_VS, DEPTH_FS);
    post = LoadShaderFromMemory(nullptr, POST_FS);
    locSunDir = GetShaderLocation(lit, "sunDir");
    locSunCol = GetShaderLocation(lit, "sunColor");
    locSkyAmb = GetShaderLocation(lit, "skyAmb");
    locGndAmb = GetShaderLocation(lit, "groundAmb");
    locView = GetShaderLocation(lit, "viewPos");
    locFog = GetShaderLocation(lit, "fogColor");
    locFogNear = GetShaderLocation(lit, "fogNear");
    locFogFar = GetShaderLocation(lit, "fogFar");
    locLightVP = GetShaderLocation(lit, "lightVP");
    locShadowMap = GetShaderLocation(lit, "shadowMap");
    locShadowTexel = GetShaderLocation(lit, "shadowTexel");
    locNumLights = GetShaderLocation(lit, "numLights");
    locLightPos = GetShaderLocation(lit, "lightPos");
    locLightCol = GetShaderLocation(lit, "lightCol");
    locEmissive = GetShaderLocation(lit, "emissive");
    locTime = GetShaderLocation(lit, "uTime");
    locDepthTime = GetShaderLocation(depthSh, "uTime");
    locPostTexel = GetShaderLocation(post, "texel");

    cube = LoadModelFromMesh(GenMeshCube(1, 1, 1));
    sphere = LoadModelFromMesh(GenMeshSphere(0.5f, 10, 14));
    {   // portal ring: torus-like band in the XY plane
        MB mb;
        const int seg = 28;
        for (int i = 0; i < seg; ++i) {
            float a0 = 6.2832f * i / seg, a1 = 6.2832f * (i + 1) / seg;
            Vector3 o0 = { std::cos(a0), std::sin(a0), 0 }, o1 = { std::cos(a1), std::sin(a1), 0 };
            const float r0 = 0.88f, r1 = 1.0f, d = 0.06f;
            Vector3 a = Vector3Scale(o0, r0), b = Vector3Scale(o1, r0), c = Vector3Scale(o1, r1), e = Vector3Scale(o0, r1);
            auto Z = [](Vector3 v, float z) { return Vector3{ v.x, v.y, z }; };
            mb.Quad(Z(a, d), Z(e, d), Z(c, d), Z(b, d), WHITE);
            mb.Quad(Z(b, -d), Z(c, -d), Z(e, -d), Z(a, -d), WHITE);
            mb.Quad(Z(e, d), Z(e, -d), Z(c, -d), Z(c, d), WHITE);
        }
        ring = LoadModelFromMesh(mb.Build());
    }

    shadow.id = rlLoadFramebuffer();
    shadow.texture.width = shadow.texture.height = SHADOW_RES;
    rlEnableFramebuffer(shadow.id);
    shadow.depth.id = rlLoadTextureDepth(SHADOW_RES, SHADOW_RES, false);
    shadow.depth.width = shadow.depth.height = SHADOW_RES;
    shadow.depth.format = 19;
    shadow.depth.mipmaps = 1;
    rlFramebufferAttach(shadow.id, shadow.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferComplete(shadow.id);
    rlDisableFramebuffer();

    for (int i = 0; i < 70; ++i) motes.push_back({ { 0, 0, 0 }, H(i, 99) * 6.28f });
    InitSprites();
    BuildPlayerModel();
    {
        Image gi = GenImageGradientRadial(64, 64, 0.0f, WHITE, BLANK);
        glowTex = LoadTextureFromImage(gi);
        UnloadImage(gi);
        SetTextureFilter(glowTex, TEXTURE_FILTER_BILINEAR);
    }
    BuildWolfModel();
    {
        Image la = GenLeafAtlas();
        leafTex = LoadTextureFromImage(la);
        UnloadImage(la);
        GenTextureMipmaps(&leafTex);
        SetTextureFilter(leafTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(leafTex, TEXTURE_WRAP_CLAMP);
        Image ba = GenBarkAtlas();
        barkTex = LoadTextureFromImage(ba);
        UnloadImage(ba);
        GenTextureMipmaps(&barkTex);
        SetTextureFilter(barkTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(barkTex, TEXTURE_WRAP_REPEAT);
        Image ga = GenGroundAtlas();
        groundTex = LoadTextureFromImage(ga);
        UnloadImage(ga);
        GenTextureMipmaps(&groundTex);
        SetTextureFilter(groundTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(groundTex, TEXTURE_WRAP_CLAMP);
        groundSh = LoadShaderFromMemory(GROUND_VS, GROUND_FS);
        foliageSh = LoadShaderFromMemory(FOLIAGE_VS, FOLIAGE_FS);
        foliageDepth = LoadShaderFromMemory(FOLIAGE_DEPTH_VS, FOLIAGE_DEPTH_FS);
    }
}

void Renderer::FreeLevel() {
    for (auto& m : chunks) UnloadModel(m);
    for (auto& m : waterChunks) UnloadModel(m);
    for (auto& m : fgChunks) if (m.meshCount) UnloadModel(m);
    for (auto& m : barkChunks) if (m.meshCount) { m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; UnloadModel(m); }
    for (auto& m : leafChunks) if (m.meshCount) { m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; UnloadModel(m); }
    for (auto& m : groundChunks) { m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; UnloadModel(m); }
    chunks.clear(); waterChunks.clear(); fgChunks.clear(); barkChunks.clear(); leafChunks.clear(); groundChunks.clear();
    mushrooms.clear(); pits.clear(); platformGlows.clear();
    chunkX0.clear();
    if (built) UnloadModel(far);
    built = false;
}

void Renderer::Unload() {
    FreeLevel();
    UnloadSprites();
    for (auto& m : pm) UnloadModel(m);
    UnloadTexture(glowTex);
    for (auto& m : wm) UnloadModel(m);
    UnloadModel(capeModel);
    UnloadTexture(leafTex); UnloadTexture(barkTex); UnloadTexture(groundTex); UnloadShader(groundSh);
    UnloadShader(foliageSh); UnloadShader(foliageDepth);
    UnloadModel(cube); UnloadModel(sphere); UnloadModel(ring);
    UnloadShader(lit); UnloadShader(depthSh); UnloadShader(post);
    if (sceneW) UnloadScene();
    rlUnloadFramebuffer(shadow.id);
    rlUnloadTexture(shadow.depth.id);
}

Vector3 Renderer::W(float px, float py, float z) const {
    return { px / world::TILE, levelRows - py / world::TILE, z };
}

// ================================================================== level geometry

namespace { void BuildPlatformRun(MB& mb, TreeMB& tm, const Palette& pal, int xa, int xb, float top, float groundA, float groundB, float rowBottom, int seed, std::vector<Vector3>& glowsOut); }

void Renderer::Build(const Game& g) {
    FreeLevel();
    const world::Level& L = g.lvl;
    levelRows = L.h;
    builtSeed = L.seed;
    builtDepth = L.depth;
    const Palette pal = MakePalette(L.depth);
    const int h = L.h;

    // smoothed height of the background ground per column
    std::vector<float> backH(L.w);
    for (int x = 0; x < L.w; ++x) {
        float sum = 0; int n = 0;
        for (int k = -6; k <= 6; ++k) {
            int c = std::clamp(x + k, 0, L.w - 1);
            if (L.surf[c] >= 0) { sum += (float)(h - L.surf[c]); ++n; }
        }
        backH[x] = (n ? sum / n : 6.0f) + 0.6f * std::sin(x * 0.13f) + 0.3f;
    }

    auto D = [&](float x, float y) { return ZF + (FBM(x * 0.85f, y * 0.85f, 11) - 0.5f) * 0.55f + 0.08f; };
    auto Top = [&](int x) { return (x >= 0 && x < L.w && L.surf[x] >= 0) ? (float)(h - L.surf[x]) : -10.0f; };

    const int nChunks = (L.w + world::CHUNK_W - 1) / world::CHUNK_W;
    for (int ci = 0; ci < nChunks; ++ci) {
        MB mb, wm, fg, gm;
        TreeMB tm;
        int c0 = ci * world::CHUNK_W, c1 = std::min(L.w, c0 + world::CHUNK_W);
        for (int x = c0; x < c1; ++x) {
            const float x0 = (float)x, x1 = x0 + 1;
            const float top = Top(x);
            if (L.surf[x] >= 0) {
                // ---- cliff face: displaced, smooth-shaded, textured soil/rock with moss tint
                auto FrontN = [&](float x, float y) {
                    const float e = 0.05f;
                    return Vector3Normalize({ -(D(x + e, y) - D(x - e, y)) / (2 * e), -(D(x, y + e) - D(x, y - e)) / (2 * e), 1 });
                };
                auto RockM = [&](float x, float y) {
                    float rk = FBM(x * 0.45f + 7, y * 0.45f, 37);
                    return std::clamp(std::max((rk - 0.42f) * 4.0f, (top - y - 1.0f) * 0.45f), 0.0f, 1.0f) * std::min(1.0f, (top - y) * 2.5f);
                };
                auto CliffTint = [&](float x, float y) {
                    float moss = std::clamp((FBM(x * 0.8f, y * 0.8f, 41) - 0.58f) * 4.0f, 0.0f, 1.0f) * (top - y < 3.0f ? 1.0f : 0.3f);
                    float ao = 0.8f + 0.25f * VN(x * 2, y * 2, 43);
                    return WithA(Shade(Mix(Color{ 170, 170, 170, 255 }, Color{ 105, 150, 70, 255 }, moss * 0.8f), ao), 255);
                };
                const int ny = (int)std::ceil(top * 3);
                for (int j = 0; j < ny; ++j) {
                    float ya = top * j / ny, yb = top * (j + 1) / ny;
                    for (int i = 0; i < 3; ++i) {
                        float xa = x0 + i / 3.0f, xb = x0 + (i + 1) / 3.0f;
                        const float qx[4] = { xa, xb, xb, xa }, qy[4] = { ya, ya, yb, yb };
                        Vector3 P4[4], N4[4]; Vector2 M4[4]; Color C4[4];
                        for (int q = 0; q < 4; ++q) {
                            P4[q] = { qx[q], qy[q], D(qx[q], qy[q]) };
                            N4[q] = FrontN(qx[q], qy[q]);
                            M4[q] = { 0, RockM(qx[q], qy[q]) };
                            C4[q] = CliffTint(qx[q], qy[q]);
                        }
                        GQuad(gm, P4, N4, M4, C4);
                    }
                }
                // ---- side walls where the neighbour is lower (steps and pit edges)
                const float zs[5] = { ZB, -2.8f, -1.6f, -0.4f, 0 };
                for (int side = 0; side < 2; ++side) {
                    int nx = side ? x + 1 : x - 1;
                    if (nx < 0 || nx >= L.w) continue;
                    float lo = Top(nx);
                    if (lo >= top) continue;
                    float xs = side ? x1 : x0, dir = side ? 1.0f : -1.0f;
                    int rows = (int)std::ceil((top - lo) * 3);
                    auto P = [&](float y, int k) {
                        if (k == 4) return Vector3{ xs, y, D(xs, y) };
                        float off = (FBM(y * 1.2f, zs[k] * 1.2f, 23) - 0.5f) * 0.35f * std::min(1.0f, (top - y) * 3);
                        return Vector3{ xs + dir * off, y, zs[k] };
                    };
                    for (int j = 0; j < rows; ++j) {
                        float ya = lo + (top - lo) * j / rows, yb = lo + (top - lo) * (j + 1) / rows;
                        for (int k = 0; k < 4; ++k) {
                            Vector3 P4[4];
                            if (side) { P4[0] = P(ya, k + 1); P4[1] = P(ya, k); P4[2] = P(yb, k); P4[3] = P(yb, k + 1); }
                            else { P4[0] = P(ya, k); P4[1] = P(ya, k + 1); P4[2] = P(yb, k + 1); P4[3] = P(yb, k); }
                            Vector3 nn = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(P4[1], P4[0]), Vector3Subtract(P4[2], P4[0])));
                            Vector3 N4[4] = { nn, nn, nn, nn };
                            Vector2 M4[4]; Color C4[4];
                            for (int q = 0; q < 4; ++q) { M4[q] = { 0, RockM(P4[q].z * 0.7f + xs, P4[q].y) }; C4[q] = Shade(CliffTint(P4[q].z + xs, P4[q].y), 0.92f); }
                            GQuad(gm, P4, N4, M4, C4);
                        }
                    }
                }
                // ---- top surface: grass ground with a worn soil path and bare patches
                const Color grassTint = { (unsigned char)std::min(255, 170 * pal.grass[1].r / 118), (unsigned char)std::min(255, 170 * pal.grass[1].g / 172),
                                          (unsigned char)std::min(255, 170 * pal.grass[1].b / 64), 255 };
                auto SoilM = [&](float x, float z) {
                    float pw = 0.5f + 0.25f * FBM(x * 0.3f, 7, 59), pc = -0.2f + 0.35f * std::sin(x * 0.27f);
                    float path = std::clamp((pw - std::fabs(z - pc)) / 0.3f, 0.0f, 1.0f) * 0.85f;
                    float patch = std::clamp((FBM(x * 0.4f, z * 0.4f, 57) - 0.6f) * 6.0f, 0.0f, 1.0f);
                    return std::max(path, patch);
                };
                auto TopTint = [&](float x, float z) {
                    float n = FBM(x * 0.3f, z * 0.3f, 51), dry = std::clamp((VN(x * 0.9f, z * 0.9f, 53) - 0.65f) * 3.0f, 0.0f, 1.0f);
                    return WithA(Shade(Mix(grassTint, Color{ 200, 185, 120, 255 }, dry * 0.6f), 0.88f + 0.22f * n), 255);
                };
                const float tz[6] = { ZB, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f };
                for (int i = 0; i < 3; ++i) {
                    float xa = x0 + i / 3.0f, xb = x0 + (i + 1) / 3.0f;
                    for (int k = 0; k < 5; ++k) {
                        float za = tz[k], zb = tz[k + 1];
                        float zbA = k == 4 ? D(xa, top) : zb, zbB = k == 4 ? D(xb, top) : zb;
                        Vector3 P4[4] = { { xa, top, zbA }, { xb, top, zbB }, { xb, top, za }, { xa, top, za } };
                        Vector3 N4[4] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 } };
                        Vector2 M4[4]; Color C4[4];
                        for (int q = 0; q < 4; ++q) { M4[q] = { SoilM(P4[q].x, P4[q].z), 0 }; C4[q] = TopTint(P4[q].x, P4[q].z); }
                        GQuad(gm, P4, N4, M4, C4);
                    }
                }
                // ---- overhanging turf lip + hanging roots
                for (int i = 0; i < 12; ++i) {
                    float xa = x0 + i / 12.0f, xb = x0 + (i + 1) / 12.0f, xm = (xa + xb) / 2;
                    float drop = 0.04f + 0.11f * H(x, i, 70);
                    Vector3 P3[3] = { { xa, top + 0.01f, D(xa, top) + 0.07f }, { xm, top - drop, D(xm, top - drop) + 0.07f }, { xb, top + 0.01f, D(xb, top) + 0.07f } };
                    Vector3 up = Vector3Normalize({ 0, 1, 0.5f });
                    Color c0 = TopTint(xa, 1), c1 = Shade(c0, 0.6f);
                    PushV(gm, P3[0], up, 0, 0, c0); PushV(gm, P3[1], up, 0, 0, c1); PushV(gm, P3[2], up, 0, 0, c0);
                }
                for (int i = 0; i < 2; ++i)
                    if (H(x, i, 71) < 0.45f) {
                        float rx = x0 + H(x, i, 72), len = 0.3f + 0.8f * H(x, i, 73);
                        Blade2(mb, { rx, top - 0.05f, D(rx, top) + 0.06f }, -len, 0.06f * (H(x, i, 74) - 0.5f), 0.025f, Shade(pal.trunk, 0.8f), Shade(pal.trunk, 0.6f));
                    }
                for (int i = 0; i < 4; ++i) {                            // tufts spilling over the front edge
                    float ex = x0 + (i + H(x, i, 76)) / 4.0f;
                    GrassTuft(tm.leaf, { ex, top - 0.06f, D(ex, top) + 0.02f }, 0.2f + 0.12f * H(x, i, 77), 0.4f, 7, Shade(TopTint(ex, 1), 1.3f), 0.1f * H(x, i, 78));
                }
                // ---- grass tufts (alpha-tested cards), sparse and short on the path
                for (int i = 0; i < 11; ++i) {
                    float bx = x0 + H(x, i, 6), bz = ZB + 0.15f + (ZF - ZB - 0.3f) * H(x, i, 7);
                    float soil = SoilM(bx, bz);
                    if (soil > 0.7f && H(x, i, 10) < 0.8f) continue;
                    float dens = 0.6f + 0.7f * FBM(bx * 0.4f, bz * 0.4f, 55);
                    float hh = (0.32f + 0.3f * H(x, i, 8)) * dens * (1.0f - 0.6f * soil);
                    float roll = H(x, i, 11);
                    int cell = roll < 0.07f ? 6 : (bz < -2.6f && roll < 0.45f) ? 3 : roll < 0.7f ? 2 : 7;
                    if (cell == 3) hh *= 1.5f;
                    GrassTuft(tm.leaf, { bx, top, bz }, hh, hh * 1.4f, cell, Shade(TopTint(bx, bz), 1.4f), H(x, i, 9) * 3.14f);
                }
                if (H(x, 80) < 0.13f) Fern(mb, { x0 + 0.5f, top, -3.4f + 2.4f * H(x, 81) }, 0.6f + 0.5f * H(x, 82), pal.leaf[x % 3], x * 13);
                if (H(x, 83) < 0.07f) {
                    Vector3 rp = { x0 + 0.5f, top + 0.08f, -2.8f + 2.0f * H(x, 84) };
                    mb.Blob(rp, { 0.32f, 0.22f, 0.28f }, Mix(pal.rock, pal.rockDark, H(x, 85)), 255, x * 7, 4, 7);
                    mb.Blob({ rp.x, rp.y + 0.12f, rp.z }, { 0.26f, 0.08f, 0.22f }, Shade(pal.grass[2], 0.8f), 255, x * 7 + 1, 3, 6);
                }
                if (H(x, 86) < 0.08f)                                   // mushroom cluster
                    for (int i = 0; i < 1 + (int)(H(x, 87) * 3); ++i) {
                        float s = 0.12f + 0.12f * H(x, i, 88);
                        bool glow = L.depth >= 3 || H(x, i, 89) < 0.3f;
                        Color cap = glow ? Color{ 90, 220, 230, 255 } : (H(x, i, 90) < 0.5f ? Color{ 196, 52, 44, 255 } : Color{ 168, 120, 80, 255 });
                        mushrooms.push_back({ { x0 + 0.2f + 0.6f * H(x, i, 91), top, -3.3f + 3.6f * H(x, i, 92) }, s, cap, glow });
                    }
                if (H(x, 93) < 0.025f && Top(x + 1) == top && Top(x + 2) == top) {   // fallen mossy log
                    Matrix m = MatrixMultiply(MatrixMultiply(MatrixRotateZ(-PI / 2), MatrixRotateY(0.25f * (H(x, 94) - 0.5f))), MatrixTranslate(x0 + 0.2f, top + 0.2f, -2.7f));
                    PrismM(mb, m, 0.2f, 0.18f, 2.2f, 8, pal.trunk);
                    mb.Blob({ x0 + 1.2f, top + 0.36f, -2.7f }, { 0.7f, 0.08f, 0.16f }, Shade(pal.grass[2], 0.85f), 220, x * 3, 3, 6);
                } else if (H(x, 95) < 0.03f) {
                    mb.Prism({ x0 + 0.5f, top, -3.0f }, 0.28f, 0.25f, 0.35f, 9, pal.trunk);
                    mb.Cone({ x0 + 0.5f, top + 0.35f, -3.0f }, 0.25f, 0.015f, 9, Color{ 196, 160, 112, 255 }, 255, x);
                }
                // underground continuation below the level
                mb.Quad({ x0, -10, ZF }, { x1, -10, ZF }, { x1, 0.02f, ZF }, { x0, 0.02f, ZF }, Shade(pal.rockDark, 0.7f));
            } else {
                mb.Quad({ x0, -9, ZF }, { x1, -9, ZF }, { x1, -9, ZB }, { x0, -9, ZB }, Shade(pal.rockDark, 0.5f));
                if (!pits.empty() && pits.back().x1 == x0) pits.back().x1 = x1;
                else pits.push_back({ x0, x1, std::max(Top(x - 1), Top(x + 1)) });
            }

            // ---- background terrace with a stream running through it
            const float bh = backH[x], nb = x + 1 < L.w ? backH[x + 1] : bh;
            {
                Vector3 P4[4] = { { x0, -10, ZB }, { x1, -10, ZB }, { x1, nb, ZB }, { x0, bh, ZB } };
                Vector3 N4[4] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 } };
                Vector2 M4[4] = { { 0, 0.6f }, { 0, 0.6f }, { 0, 0.2f }, { 0, 0.2f } };
                Color c = { 140, 140, 140, 255 };
                Color C4[4] = { c, c, c, c };
                GQuad(gm, P4, N4, M4, C4);
            }
            struct Band { float z, dy; };
            const Band bands[7] = { { ZB, 0 }, { -10.4f, 0 }, { -11.2f, -0.8f }, { -13.8f, -0.8f }, { -14.6f, 0 }, { -30, 0 }, { -70, 0 } };
            const Color tTint = { (unsigned char)std::min(255, 150 * pal.grass[1].r / 118), (unsigned char)std::min(255, 150 * pal.grass[1].g / 172),
                                  (unsigned char)std::min(255, 150 * pal.grass[1].b / 64), 255 };
            for (int k = 0; k < 6; ++k) {
                float za = bands[k].z, zb = bands[k + 1].z;
                Vector3 P4[4] = { { x0, bh + bands[k].dy, za }, { x1, nb + bands[k].dy, za }, { x1, nb + bands[k + 1].dy, zb }, { x0, bh + bands[k + 1].dy, zb } };
                Vector3 N4[4] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 } };
                Vector2 M4[4]; Color C4[4];
                for (int q = 0; q < 4; ++q) {
                    bool bank = (k >= 1 && k <= 3) || (k == 4 && q < 2);
                    float patch = std::clamp((FBM(P4[q].x * 0.3f, P4[q].z * 0.3f, 61) - 0.62f) * 5.0f, 0.0f, 1.0f);
                    M4[q] = { bank ? 1.0f : patch, 0 };
                    C4[q] = bank ? Color{ 150, 140, 130, 255 } : Shade(tTint, 0.9f + 0.2f * FBM(P4[q].x * 0.2f, P4[q].z * 0.2f, 63));
                }
                GQuad(gm, P4, N4, M4, C4);
            }
            Color wcol = { 210, 230, 240, 235 };
            wm.Quad({ x0, bh - 0.35f, -10.9f }, { x1, nb - 0.35f, -10.9f }, { x1, nb - 0.35f, -14.1f }, { x0, bh - 0.35f, -14.1f }, wcol, 235);
            for (int i = 0; i < 10; ++i) {
                float bz = H(x, i, 30) < 0.75f ? ZB - 0.2f - 6.0f * H(x, i, 31) : -15.0f - 8.0f * H(x, i, 31);
                float bx = x0 + H(x, i, 32);
                float hh = 0.35f + 0.35f * H(x, i, 33);
                int cell = H(x, i, 34) < 0.08f ? 6 : H(x, i, 34) < 0.4f ? 3 : 2;
                GrassTuft(tm.leaf, { bx, bh + (nb - bh) * (bx - x0), bz }, hh, hh * 1.5f, cell, Shade(tTint, 1.45f), H(x, i, 35) * 3.14f);
            }
            for (int i = 0; i < 2; ++i)                                    // reeds on the banks
                if (H(x, i, 35) < 0.4f) {
                    float rz = i ? -14.4f : -10.7f;
                    for (int r = 0; r < 4; ++r)
                        Blade2(mb, { x0 + H(x, i * 4 + r, 36), bh - 0.25f, rz + 0.2f * (H(x, r, 37) - 0.5f) }, 0.6f + 0.5f * H(x, r, 38), 0.1f * (H(x, r, 39) - 0.5f), 0.03f,
                               Color{ 70, 96, 50, 255 }, Color{ 168, 160, 96, 255 });
                }
            if (H(x, 40) < 0.12f) mb.Blob({ x0 + 0.5f, bh - 0.55f, -12.5f + 2.0f * (H(x, 41) - 0.5f) }, { 0.35f, 0.3f, 0.3f }, pal.rockDark, 255, x * 11, 3, 6);
            if (H(x, 42) < 0.1f) Fern(mb, { x0 + 0.5f, bh, ZB - 0.8f - 3.5f * H(x, 43) }, 0.7f + 0.6f * H(x, 44), pal.leaf[(x + 1) % 3], x * 17);
        }

        // ---- platforms: each run of platform tiles becomes a tree branch, a treehouse ledge or a shelf fungus
        for (int y = 0; y < h; ++y)
            for (int x = c0; x < c1; ++x) {
                if (L.At(x, y) != world::Platform || L.At(x - 1, y) == world::Platform) continue;
                int xe = x;
                while (L.At(xe + 1, y) == world::Platform) ++xe;
                BuildPlatformRun(mb, tm, pal, x, xe + 1, (float)(h - y), Top(x), Top(xe), (float)(h - y - 1), x * 131 + y, platformGlows);
            }
        // ---- decor on the strip (from the level generator)
        for (const auto& d : L.decor) {
            int col = (int)(d.x / world::TILE);
            if (col < c0 || col >= c1) continue;
            Vector3 b = W(d.x, d.y, 0);
            int seed = (int)(d.x * 3 + d.y);
            if (d.kind == 0) Tree(tm, pal, { b.x, b.y, -2.9f - 0.8f * H(seed, 40) }, 3.4f + 1.8f * d.scale, seed);
            else if (d.kind == 1) BushCards(tm.leaf, pal, { b.x, b.y, H(seed, 41) < 0.35f ? 0.72f : -1.8f - 1.2f * H(seed, 42) }, d.scale, seed);
            else mb.Blob({ b.x, b.y + 0.1f, -1.4f - 1.5f * H(seed, 43) }, { 0.45f * d.scale, 0.3f * d.scale, 0.4f * d.scale }, pal.rock, 255, seed, 4, 7);
        }
        // ---- background forest (kept clear of the stream)
        for (int i = 0; i < 30; ++i) {
            int seed = ci * 1000 + i;
            float x = c0 + H(seed, 50) * (c1 - c0);
            float z = ZB - 2.5f - 34.0f * std::pow(H(seed, 51), 0.9f);
            if (z < -9.6f && z > -15.6f) z -= 7.0f;
            int col = std::clamp((int)x, 0, L.w - 1);
            Tree(tm, pal, { x, backH[col], z }, 3.8f + 3.6f * H(seed, 52) + std::fabs(z) * 0.07f, seed);
        }
        for (int i = 0; i < 18; ++i) {
            int seed = ci * 1000 + 500 + i;
            float x = c0 + H(seed, 53) * (c1 - c0);
            int col = std::clamp((int)x, 0, L.w - 1);
            BushCards(tm.leaf, pal, { x, backH[col], ZB - 0.6f - 4.0f * H(seed, 54) }, 0.9f + 0.8f * H(seed, 55), seed);
        }
        // ---- foreground framing foliage (close to the camera, blurred by depth of field)
        for (float fx = (float)c0; fx < c1; fx += 1.6f + 1.4f * H((int)(fx * 10), 60)) {
            int col = std::clamp((int)fx, 0, L.w - 1), seed = (int)(fx * 100);
            float base = (L.surf[col] >= 0 ? Top(col) : backH[col] - 1.0f) - 1.9f;
            Palette dp = pal;
            for (auto& l : dp.leaf) l = Shade(l, 0.55f);
            if (H(seed, 61) < 0.65f) BushCards(tm.leaf, dp, { fx, base, 3.2f + 1.8f * H(seed, 62) }, 2.0f + 1.4f * H(seed, 63), seed);
            else for (int k = 0; k < 3; ++k) GrassTuft(tm.leaf, { fx + (k - 1) * 0.6f, base + 0.6f, 3.4f + 1.6f * H(seed, 64 + k) }, 1.6f + 0.8f * H(seed, 65 + k), 1.8f, k == 1 ? 3 : 2, { 95, 120, 80, 255 }, H(seed, k, 66) * 3.0f);
            if (H(seed, 66) < 0.12f) {                               // overhead branch with hanging leaves
                float by = base + 1.9f + 4.4f + 0.6f * H(seed, 67), bz = 4.0f + 1.0f * H(seed, 68);
                LeafClump(tm.leaf, dp, { fx, by, bz }, 1.6f, 1.5f, 18, 1, { fx, by, bz }, 1.8f, seed, false);
                for (int i = 0; i < 8; ++i)
                    Blade2(fg, { fx - 2 + 4 * H(seed, i, 71), by - 0.3f, bz + 0.5f }, -(0.6f + 1.2f * H(seed, i, 72)), 0.05f, 0.05f, Shade(pal.leaf[1], 0.5f), Shade(pal.leaf[0], 0.6f));
            }
        }
        chunks.push_back(LoadModelFromMesh(mb.Build()));
        Model gmod = LoadModelFromMesh(gm.Build());
        gmod.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = groundTex;
        groundChunks.push_back(gmod);
        chunkX0.push_back((float)c0);
        waterChunks.push_back(LoadModelFromMesh(wm.Build()));
        fgChunks.push_back(fg.Empty() ? Model{} : LoadModelFromMesh(fg.Build()));
        Model bm = tm.bark.Empty() ? Model{} : LoadModelFromMesh(tm.bark.Build());
        if (bm.meshCount) bm.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = barkTex;
        barkChunks.push_back(bm);
        Model lm = tm.leaf.Empty() ? Model{} : LoadModelFromMesh(tm.leaf.Build());
        if (lm.meshCount) lm.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = leafTex;
        leafChunks.push_back(lm);
    }

    // ---- far scenery: ridge of forest silhouettes + mountains
    MB fm;
    const float wUnits = (float)L.w;
    for (float x = -60; x < wUnits + 60; x += 2.2f) {
        int s = (int)(x * 10) + 7777;
        float base = 6.0f + 3.0f * std::sin(x * 0.05f);
        fm.Cone({ x + H(s, 1) * 2, base - 1, -75 - 10 * H(s, 2) }, 2.2f + H(s, 3) * 1.5f, 9 + 8 * H(s, 4), 7, pal.conifer[s % 3], 255, s);
    }
    fm.Quad({ -80, -10, -72 }, { wUnits + 80, -10, -72 }, { wUnits + 80, 7.0f, -72 }, { -80, 7.0f, -72 }, Shade(pal.conifer[2], 0.8f));
    for (float x = -100; x < wUnits + 100; x += 18) {
        int s = (int)x + 4242;
        float mh = 30 + 30 * H(s, 1), mx = x + 8 * H(s, 2), mz = -150 - 40 * H(s, 3);
        fm.Cone({ mx, -5, mz }, mh * 0.9f, mh, 8, { 104, 112, 136, 255 }, 255, s);
        fm.Cone({ mx, -5 + mh * 0.72f, mz }, mh * 0.25f, mh * 0.28f + 0.5f, 8, { 236, 240, 248, 255 }, 255, s);
    }
    far = LoadModelFromMesh(fm.Build());
    built = true;
}

void Renderer::ApplyShader(Shader s) {
    cube.materials[0].shader = s;
    sphere.materials[0].shader = s;
    ring.materials[0].shader = s;
    for (auto& m : pm) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : wm) if (m.meshCount) m.materials[0].shader = s;
    if (capeModel.meshCount) capeModel.materials[0].shader = s;
    if (built) far.materials[0].shader = s;
    for (auto& m : chunks) m.materials[0].shader = s;
    for (auto& m : waterChunks) m.materials[0].shader = s;
    for (auto& m : fgChunks) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : barkChunks) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : groundChunks) m.materials[0].shader = (s.id == depthSh.id) ? depthSh : groundSh;
    for (auto& m : leafChunks) if (m.meshCount) m.materials[0].shader = (s.id == depthSh.id) ? foliageDepth : foliageSh;
}

void Renderer::Part(Model& m, const Matrix& t, Color c, float emissive) {
    if (shadowPass && emissive > 0) return;
    if (!shadowPass && emissive != curEmissive) {
        SetShaderValue(lit, locEmissive, &emissive, SHADER_UNIFORM_FLOAT);
        curEmissive = emissive;
    }
    m.transform = t;
    DrawModel(m, { 0, 0, 0 }, 1.0f, c);
}

// ================================================================== characters

void Renderer::DrawPlayer(const Game& g) {
    const Player& p = g.pl;
    if (!shadowPass && p.invuln > 0 && p.rollT <= 0 && std::fmod(g.time, 0.12f) < 0.06f) return;
    const bool hurt = p.hurtFlash > 0;
    if (useSprites && sPlayer.ok) {
        Vector3 ft = W(p.box.x + p.box.w / 2, p.box.y + p.box.h);
        if (hurt) DrawSprite(sPlayer, "hurt", 0, true, g.time, ft, p.facing, 0.6f);
        else if (p.rollT > 0) DrawSprite(sPlayer, "roll", 1.0f - p.rollT / 0.30f, false, 0, ft, p.facing, 0);
        else if (p.attackT > 0) {
            const char* n = p.combo == 3 ? "attack3" : p.combo == 2 ? "attack2" : "attack1";
            DrawSprite(sPlayer, n, 1.0f - p.attackT / (p.combo == 3 ? 0.36f : 0.28f), false, 0, ft, p.facing, 0);
        } else if (p.bowAnim > 0) DrawSprite(sPlayer, "bow", 1.0f - p.bowAnim / BOW_ANIM, false, 0, ft, p.facing, 0);
        else if (!p.onGround) DrawSprite(sPlayer, "jump", p.vel.y < 0 ? 0.25f : 0.75f, false, 0, ft, p.facing, 0);
        else if (std::fabs(p.vel.x) > 20) DrawSprite(sPlayer, "run", std::fmod(runPhase / (2 * PI), 1.0f), false, 0, ft, p.facing, 0);
        else DrawSprite(sPlayer, "idle", 0, true, g.time, ft, p.facing, 0);
        return;
    }
    DrawPlayerHD(g);
}

void Renderer::DrawWolf(const Game& g, const Enemy& e) {
    static const Color body[3] = { { 136, 124, 112, 255 }, { 84, 74, 96, 255 }, { 46, 36, 70, 255 } };
    static const Color belly[3] = { { 196, 186, 170, 255 }, { 130, 116, 136, 255 }, { 86, 60, 120, 255 } };
    static const Color eye[3] = { { 255, 220, 110, 255 }, { 255, 140, 50, 255 }, { 255, 40, 90, 255 } };
    const bool flash = e.hurtT > 0 || (e.ai == Enemy::Windup && std::fmod(g.time, 0.1f) < 0.05f);
    if (useSprites && sWolf[e.form].ok) {
        const Sheet& sh = sWolf[e.form];
        Vector3 ft = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
        float fl = flash ? 0.6f : 0;
        if (e.hurtT > 0) DrawSprite(sh, "hurt", 0, true, g.time, ft, e.facing, fl, e.scale);
        else if (e.ai == Enemy::Windup) DrawSprite(sh, "windup", 1.0f - e.aiT / 0.35f, false, 0, ft, e.facing, fl, e.scale);
        else if (e.ai == Enemy::Lunge) DrawSprite(sh, "lunge", 1.0f - e.aiT / 0.3f, false, 0, ft, e.facing, fl, e.scale);
        else if (std::fabs(e.vel.x) > 20) DrawSprite(sh, "run", 0, true, g.time + e.box.x * 0.01f, ft, e.facing, fl, e.scale);
        else DrawSprite(sh, "idle", 0, true, g.time + e.box.x * 0.01f, ft, e.facing, fl, e.scale);
        if (!shadowPass && e.elite) glows.push_back({ Vector3Add(ft, { 0, 0.45f * e.scale, 0 }), 0.9f * e.scale, { 255, 200, 60, (unsigned char)(50 + 25 * std::sin(g.time * 5)) } });
        return;
    }
    DrawWolfHD(g, e);
}

// ================================================================== frame

void Renderer::SetupFrame(const Game& g) {
    const int d = g.depth;
    // palette: depth 1 day, 2 golden, 3 dusk, 4+ night (Rootways)
    struct Key { Color top, hor, glow; Vector3 sun, sky, gnd, dir; };
    const Key keys[4] = {
        { { 88, 146, 214, 255 }, { 222, 226, 206, 255 }, { 255, 244, 214, 255 }, { 1.05f, 0.95f, 0.80f }, { 0.44f, 0.50f, 0.62f }, { 0.30f, 0.26f, 0.20f }, { 0.45f, -0.85f, -0.40f } },
        { { 84, 120, 196, 255 }, { 250, 206, 150, 255 }, { 255, 214, 150, 255 }, { 1.10f, 0.86f, 0.62f }, { 0.42f, 0.44f, 0.58f }, { 0.30f, 0.22f, 0.16f }, { 0.60f, -0.65f, -0.45f } },
        { { 58, 46, 104, 255 }, { 246, 140, 92, 255 }, { 255, 150, 90, 255 }, { 1.05f, 0.62f, 0.40f }, { 0.36f, 0.32f, 0.50f }, { 0.26f, 0.16f, 0.16f }, { 0.78f, -0.42f, -0.45f } },
        { { 10, 14, 34, 255 }, { 38, 52, 86, 255 }, { 190, 210, 255, 255 }, { 0.42f, 0.52f, 0.78f }, { 0.16f, 0.19f, 0.30f }, { 0.08f, 0.08f, 0.12f }, { -0.40f, -0.80f, -0.45f } },
    };
    float t = std::clamp((float)(d - 1), 0.0f, 3.0f);
    int k0 = std::min(2, (int)t);
    float f = t - k0;
    const Key &A = keys[k0], &B = keys[k0 + 1];
    skyTop = Mix(A.top, B.top, f);
    skyHor = Mix(A.hor, B.hor, f);
    sunGlow = Mix(A.glow, B.glow, f);
    night = t >= 3 ? 1.0f : std::max(0.0f, t - 2.0f);
    Vector3 sunCol = Lerp3(A.sun, B.sun, f), sky = Lerp3(A.sky, B.sky, f), gnd = Lerp3(A.gnd, B.gnd, f);
    sunDir = Vector3Normalize(Lerp3(A.dir, B.dir, f));
    fogCol = Vector3Lerp(V3(skyHor), V3(skyTop), 0.25f);

    // camera: slightly above and to the side of the gameplay plane
    Vector3 target = W(g.cam.x, g.cam.y, 0);
    target.y += 0.9f;
    if (g.shake > 0) { target.x += (H((int)(g.time * 60), 1) - 0.5f) * 0.18f; target.y += (H((int)(g.time * 60), 2) - 0.5f) * 0.18f; }
    cam.target = target;
    cam.position = Vector3Add(target, { 1.6f, 2.1f, 11.5f });
    cam.up = { 0, 1, 0 };
    cam.fovy = 40;
    cam.projection = CAMERA_PERSPECTIVE;

    lightCam.target = target;
    lightCam.position = Vector3Subtract(target, Vector3Scale(sunDir, 60));
    lightCam.up = { 0, 1, 0 };
    lightCam.fovy = 36;
    lightCam.projection = CAMERA_ORTHOGRAPHIC;

    SetShaderValue(lit, locSunDir, &sunDir, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSunCol, &sunCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSkyAmb, &sky, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locGndAmb, &gnd, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locView, &cam.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locFog, &fogCol, SHADER_UNIFORM_VEC3);
    float fogNear = 16, fogFar = night > 0.5f ? 110.0f : 175.0f, texel = 1.0f / SHADOW_RES, tm = g.time;
    SetShaderValue(lit, locFogNear, &fogNear, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locFogFar, &fogFar, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locShadowTexel, &texel, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locTime, &tm, SHADER_UNIFORM_FLOAT);
    SetShaderValue(depthSh, locDepthTime, &tm, SHADER_UNIFORM_FLOAT);

    // point lights
    lights.clear();
    if (g.state != State::Title) {
        lights.push_back({ Vector3Add(W(g.lvl.exit.x, g.lvl.exit.y), { 0, 1.1f, 0.6f }), 7.5f, { 0.65f, 0.4f, 1.0f }, 1.8f });
        Vector3 pp = W(g.pl.box.x + g.pl.box.w / 2, g.pl.box.y);
        lights.push_back({ Vector3Add(pp, { 0.3f, 0.4f, 1.2f }), 6.0f, { 1.0f, 0.75f, 0.45f }, 0.25f + 0.9f * night });
        int n = 0;
        for (const auto& o : g.orbs) {
            if (n++ >= 4) break;
            lights.push_back({ W(o.pos.x, o.pos.y, 0.2f), 2.6f, o.heal ? Vector3{ 0.4f, 1.0f, 0.5f } : Vector3{ 0.75f, 0.5f, 1.0f }, 1.2f });
        }
    }
    Vector4 lp[8], lc[8];
    int nl = (int)std::min<size_t>(8, lights.size());
    for (int i = 0; i < nl; ++i) {
        lp[i] = { lights[i].p.x, lights[i].p.y, lights[i].p.z, lights[i].radius };
        lc[i] = { lights[i].col.x, lights[i].col.y, lights[i].col.z, lights[i].power };
    }
    SetShaderValue(lit, locNumLights, &nl, SHADER_UNIFORM_INT);
    if (nl) {
        SetShaderValueV(lit, locLightPos, lp, SHADER_UNIFORM_VEC4, nl);
        SetShaderValueV(lit, locLightCol, lc, SHADER_UNIFORM_VEC4, nl);
    }
    SetFrameUniforms(spriteSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetFrameUniforms(groundSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetFrameUniforms(foliageSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetShaderValue(foliageSh, GetShaderLocation(foliageSh, "uTime"), &tm, SHADER_UNIFORM_FLOAT);
    SetShaderValue(foliageDepth, GetShaderLocation(foliageDepth, "uTime"), &tm, SHADER_UNIFORM_FLOAT);
}

void Renderer::DrawSky(const Game& g) {
    DrawRectangleGradientV(0, 0, sceneW, (int)(sceneH * 0.75f), skyTop, skyHor);
    DrawRectangle(0, (int)(sceneH * 0.75f) - 1, sceneW, sceneH, skyHor);
    float sx = sceneW * 0.78f, sy = sceneH * (0.16f + 0.14f * std::min(1.0f, (g.depth - 1) / 2.0f));
    sunScreen = { sx / sceneW, 1.0f - sy / sceneH };
    if (night < 0.5f) {
        DrawCircleGradient((int)sx, (int)sy, sceneH * 0.45f, Color{ sunGlow.r, sunGlow.g, sunGlow.b, 120 }, Color{ sunGlow.r, sunGlow.g, sunGlow.b, 0 });
        DrawCircle((int)sx, (int)sy, sceneH * 0.045f, Color{ 255, 250, 235, 255 });
    } else {
        for (int i = 0; i < 160; ++i) {
            unsigned char a = (unsigned char)(120 + 120 * std::sin(g.time * 2 + i));
            DrawCircle((int)(H(i, 1) * sceneW), (int)(H(i, 2) * sceneH * 0.6f), 1.0f + H(i, 3) * 1.2f, { 230, 236, 255, a });
        }
        DrawCircleGradient((int)sx, (int)sy, sceneH * 0.2f, { 180, 200, 255, 70 }, { 180, 200, 255, 0 });
        DrawCircle((int)sx, (int)sy, sceneH * 0.04f, { 235, 240, 255, 255 });
    }
    // soft clouds drifting with parallax (stacks of radial-gradient puffs)
    for (int i = 0; i < 6; ++i) {
        float span = sceneW * 1.8f;
        float cx = std::fmod(H(i, 4) * span - g.cam.x * 0.06f + g.time * 5 * (0.5f + H(i, 5)), span);
        if (cx < 0) cx += span;
        cx -= sceneW * 0.4f;
        float cy = sceneH * (0.06f + 0.2f * H(i, 6)), s = sceneH * (0.06f + 0.05f * H(i, 7));
        Color in = night > 0.5f ? Color{ 70, 80, 120, 30 } : Color{ 255, 252, 248, 70 };
        Color out = in; out.a = 0;
        for (int j = 0; j < 9; ++j) {
            float ox = (j - 4) * s * 0.55f, oy = std::sin(j * 1.3f + i) * s * 0.18f - (4 - std::abs(j - 4)) * s * 0.08f;
            DrawCircleGradient((int)(cx + ox), (int)(cy + oy), s * (0.7f + 0.5f * H(i, j)), in, out);
        }
    }
}

void Renderer::DrawWorld(const Game& g) {
    Part(far, MatrixIdentity(), WHITE);
    float cx = cam.target.x;
    for (size_t i = 0; i < chunks.size(); ++i)
        if (chunkX0[i] + world::CHUNK_W > cx - 45 && chunkX0[i] < cx + 45) {
            Part(chunks[i], MatrixIdentity(), WHITE);
            groundChunks[i].transform = MatrixIdentity();
            DrawModel(groundChunks[i], { 0, 0, 0 }, 1.0f, WHITE);
            if (barkChunks[i].meshCount) Part(barkChunks[i], MatrixIdentity(), WHITE);
        }
    rlDisableBackfaceCulling();
    for (size_t i = 0; i < leafChunks.size(); ++i)
        if (leafChunks[i].meshCount && chunkX0[i] + world::CHUNK_W > cx - 45 && chunkX0[i] < cx + 45) {
            leafChunks[i].transform = MatrixIdentity();
            DrawModel(leafChunks[i], { 0, 0, 0 }, 1.0f, WHITE);
        }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    for (const auto& m : mushrooms) {
        if (std::fabs(m.p.x - cx) > 22) continue;
        float s = m.s;
        Part(cube, Box({ s * 0.32f, s * 0.9f, s * 0.32f }, { m.p.x, m.p.y + s * 0.45f, m.p.z }), { 226, 214, 190, 255 });
        float em = (m.glow && night > 0.2f) ? 0.5f + 1.1f * night : 0.0f;
        Part(sphere, Box({ s * 1.4f, s * 0.6f, s * 1.4f }, { m.p.x, m.p.y + s * 0.92f, m.p.z }), m.cap, em);
        if (!shadowPass && em > 0) glows.push_back({ { m.p.x, m.p.y + s, m.p.z }, s * 2.2f, { m.cap.r, m.cap.g, m.cap.b, 45 } });
    }
    if (!shadowPass) {
        Color wt = Mix(skyHor, skyTop, 0.35f);
        wt.a = 215;
        for (size_t i = 0; i < chunks.size(); ++i) {
            if (chunkX0[i] + world::CHUNK_W <= cx - 45 || chunkX0[i] >= cx + 45) continue;
            Part(waterChunks[i], MatrixIdentity(), wt, 0.95f);
            if (fgChunks[i].meshCount) Part(fgChunks[i], MatrixIdentity(), WHITE);
        }
    }
    if (g.state == State::Title) return;
    for (const auto& e : g.enemies) DrawWolf(g, e);
    DrawPlayer(g);
    DrawArrows(g);
}

void Renderer::DrawFx(const Game& g) {
    if (g.state != State::Title) {
        // portal
        Vector3 pc = Vector3Add(W(g.lvl.exit.x, g.lvl.exit.y), { 0, 1.15f, 0 });
        for (int i = 0; i < 3; ++i) {
            float s = 0.75f + 0.08f * i + 0.04f * std::sin(g.time * 3 + i);
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(s * 0.85f, s * 1.3f, 1), MatrixRotateY(std::sin(g.time * (0.8f + i * 0.4f) + i) * 0.7f)),
                                      MatrixTranslate(pc.x, pc.y, pc.z));
            Part(ring, m, i == 1 ? Color{ 200, 160, 255, 255 } : Color{ 140, 90, 255, 255 }, 1.4f);
        }
        glows.push_back({ pc, 1.6f, { 120, 70, 255, 70 } });
        glows.push_back({ pc, 0.9f, { 210, 180, 255, 90 } });
        for (int i = 0; i < 14; ++i) {
            float a = g.time * (1.2f + H(i, 1)) + i * 0.45f, r = 0.4f + 0.5f * H(i, 2);
            Vector3 q = { pc.x + std::cos(a) * r * 0.8f, pc.y + std::sin(a) * r * 1.2f, pc.z + 0.1f };
            Part(sphere, Box({ 0.05f, 0.05f, 0.05f }, q), { 220, 190, 255, 255 }, 2.0f);
        }
        // orbs
        for (const auto& o : g.orbs) {
            Vector3 p = W(o.pos.x, o.pos.y, 0.2f);
            Color c = o.heal ? Color{ 110, 255, 140, 255 } : Color{ 196, 140, 255, 255 };
            Part(sphere, Box({ 0.16f, 0.16f, 0.16f }, p), c, 1.6f);
            glows.push_back({ p, 0.45f, { c.r, c.g, c.b, 70 } });
        }
        // particles (gameplay bursts)
        for (const auto& q : g.parts) {
            float life = std::clamp(q.life / q.maxLife, 0.0f, 1.0f);
            float sz = q.size / world::TILE * 1.6f * (0.5f + 0.5f * life);
            Vector3 p = W(q.pos.x, q.pos.y, (H((int)(q.maxLife * 1000), 3) - 0.5f) * 0.8f);
            Part(cube, Box({ sz, sz, sz }, p), q.col, 1.0f + life * 0.6f);
        }
    }
    if (night > 0.2f)                                     // shelf fungus glows faintly at night
        for (const auto& pg : platformGlows)
            if (std::fabs(pg.x - cam.target.x) < 20) glows.push_back({ pg, 0.5f, { 120, 230, 220, (unsigned char)(30 * night + 10 * std::sin(g.time * 2 + pg.x)) } });
    // ambient motes: dust by day, fireflies at dusk/night
    Vector3 c = cam.target;
    Color mc = night > 0.3f ? Color{ 200, 255, 120, 255 } : Color{ 255, 245, 210, 255 };
    for (auto& m : motes) {
        m.phase += frameDt;
        if (m.p.x < c.x - 14 || m.p.x > c.x + 14 || m.p.y < c.y - 8 || m.p.y > c.y + 9) {
            int s = (int)(m.phase * 1000);
            m.p = { c.x - 13 + 26 * H(s, 1), c.y - 6 + 14 * H(s, 2), -6 + 8 * H(s, 3) };
        }
        m.p.x += std::sin(m.phase * 0.7f) * frameDt * 0.4f;
        m.p.y += std::cos(m.phase * 0.9f) * frameDt * 0.3f;
        float tw = 0.5f + 0.5f * std::sin(m.phase * 3);
        Part(sphere, Box({ 0.05f, 0.05f, 0.05f }, m.p), mc, (night > 0.3f ? 1.4f : 0.9f) * (0.4f + tw));
        if (night > 0.3f && tw > 0.7f) glows.push_back({ m.p, 0.12f, { 200, 255, 120, 45 } });
    }

    // falling leaves
    if (leaves.empty())
        for (int i = 0; i < 40; ++i) {
            const Color lc[4] = { { 196, 120, 48, 255 }, { 210, 168, 60, 255 }, { 120, 150, 60, 255 }, { 170, 80, 40, 255 } };
            leaves.push_back({ { c.x - 13 + 26 * H(i, 201), c.y - 6 + 14 * H(i, 202), -5 + 9 * H(i, 203) }, H(i, 204) * 10, lc[i % 4] });
        }
    for (size_t i = 0; i < leaves.size(); ++i) {
        Leaf& l = leaves[i];
        l.ph += frameDt;
        l.p.y -= (0.35f + 0.25f * H((int)i, 205)) * frameDt;
        l.p.x += (std::sin(l.ph * 1.3f + i) * 0.7f + 0.25f) * frameDt;
        if (l.p.y < c.y - 7 || std::fabs(l.p.x - c.x) > 15) {
            int s = (int)(l.ph * 997) + (int)i;
            l.p = { c.x - 13 + 26 * H(s, 1), c.y + 7, -5 + 9 * H(s, 3) };
        }
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.13f, 0.012f, 0.08f), MatrixRotateX(l.ph * 2.1f)), MatrixRotateZ(l.ph * 1.4f)), MatrixTranslate(l.p.x, l.p.y, l.p.z));
        Part(cube, m, l.c);
    }
    // butterflies by day
    if (night < 0.5f && g.state != State::Title)
        for (int i = 0; i < 5; ++i) {
            float t = g.time + i * 7.3f;
            Vector3 p = { c.x - 8 + i * 4.0f + std::sin(t * 0.6f) * 2.5f, c.y - 1.0f + std::sin(t * 1.3f + i) * 0.6f, -2.5f + std::cos(t * 0.45f + i) * 1.8f };
            float flap = std::sin(t * 22) * 1.1f;
            const Color wc[3] = { { 250, 250, 240, 255 }, { 250, 210, 60, 255 }, { 90, 150, 255, 255 } };
            for (int w = -1; w <= 1; w += 2) {
                Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, 0, w * 0.06f), MatrixScale(0.1f, 0.01f, 1)), MatrixRotateX(w * flap)),
                                          MatrixMultiply(MatrixRotateY(t), MatrixTranslate(p.x, p.y, p.z)));
                Part(cube, MatrixMultiply(MatrixScale(1, 1, 0.12f), m), wc[i % 3], 0.4f);
            }
        }
    // mist rising out of the pits
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (const auto& pt : pits) {
        if (pt.x1 < c.x - 16 || pt.x0 > c.x + 16) continue;
        for (int l = 0; l < 3; ++l) {
            float y = pt.y - 1.6f - 1.8f * l + 0.15f * std::sin(g.time * 0.7f + l);
            unsigned char a = (unsigned char)(34 - l * 8);
            Color mc = { (unsigned char)(fogCol.x * 255), (unsigned char)(fogCol.y * 255), (unsigned char)(fogCol.z * 255), a };
            Part(cube, Box({ pt.x1 - pt.x0 + 0.4f, 0.04f, ZF - ZB + 0.6f }, { (pt.x0 + pt.x1) / 2, y, (ZF + ZB) / 2 }), mc, 1.0f);
        }
    }
    rlEnableDepthMask();

    // additive pass: glows + slash trails (already queued in the batch)
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    rlDrawRenderBatchActive();
    for (const auto& gl : glows) {                       // soft camera-facing halos (no visible sphere edges)
        Color c = gl.c;
        c.a = (unsigned char)std::min(255, c.a * 2);
        DrawBillboard(cam, glowTex, gl.p, gl.r * 2.6f, c);
    }
    for (const auto& t : trails) DrawTriangle3D(t.a, t.b, t.c, t.col);
    rlDrawRenderBatchActive();
    EndBlendMode();
    rlEnableDepthMask();
    glows.clear();
    trails.clear();
}

void Renderer::DrawHudWorld(const Game& g, float s, float offX, float offY) {
    if (g.state == State::Title) return;
    auto ToHud = [&](Vector3 p) {
        Vector2 v = GetWorldToScreenEx(p, cam, sceneW, sceneH);
        return Vector2{ (v.x - offX) / s, (v.y - offY) / s };
    };
    for (const auto& e : g.enemies) {
        if (e.hp >= e.maxHp) continue;
        Vector2 a = ToHud(W(e.box.x, e.box.y - 10, 0)), b = ToHud(W(e.box.x + e.box.w, e.box.y - 10, 0));
        float w = std::max(14.0f, b.x - a.x);
        DrawRectangle((int)a.x, (int)a.y, (int)w, 3, { 30, 10, 10, 200 });
        DrawRectangle((int)a.x, (int)a.y, (int)(w * std::max(0.0f, e.hp / e.maxHp)), 3, e.elite ? Color{ 255, 200, 60, 255 } : Color{ 230, 60, 60, 255 });
    }
    for (const auto& t : g.texts) {
        Vector2 p = ToHud(W(t.pos.x, t.pos.y, 0.5f));
        Color col = t.col; col.a = (unsigned char)(255 * std::clamp(1.0f - t.t, 0.0f, 1.0f));
        int w = MeasureText(t.text.c_str(), 10);
        DrawText(t.text.c_str(), (int)p.x - w / 2 + 1, (int)p.y + 1, 10, { 0, 0, 0, (unsigned char)(col.a * 0.7f) });
        DrawText(t.text.c_str(), (int)p.x - w / 2, (int)p.y, 10, col);
    }
}

void Renderer::Draw(Game& g) {
    frameDt = GetFrameTime();
    if (IsKeyPressed(KEY_F3)) useSprites = !useSprites;
    if (!built || g.lvl.seed != builtSeed || g.lvl.depth != builtDepth) Build(g);
    int sw = GetRenderWidth(), sh = GetRenderHeight();   // real framebuffer size (Windows display scaling)
    if (sw != sceneW || sh != sceneH) {
        if (sceneW) UnloadScene();
        LoadScene(sw, sh);
    }
    const Player& p = g.pl;
    if (p.onGround) runPhase += std::fabs(p.vel.x) * frameDt * 0.055f;
    if (g.state != State::Title) UpdateCape(g);

    SetupFrame(g);

    // 1) shadow map from the sun
    shadowPass = true;
    ApplyShader(depthSh);
    quad.materials[0].shader = spriteDepth;
    BeginTextureMode(shadow);
    ClearBackground(WHITE);
    rlSetClipPlanes(1.0, 140.0);
    BeginMode3D(lightCam);
    Matrix lv = rlGetMatrixModelview(), lpj = rlGetMatrixProjection();
    DrawWorld(g);
    EndMode3D();
    EndTextureMode();
    Matrix lightVP = MatrixMultiply(lv, lpj);
    glows.clear();

    // 2) lit scene
    shadowPass = false;
    ApplyShader(lit);
    quad.materials[0].shader = spriteSh;
    curEmissive = -1;
    SetShaderValueMatrix(lit, locLightVP, lightVP);
    BeginTextureMode(scene);
    ClearBackground(skyHor);
    DrawSky(g);
    rlSetClipPlanes(0.1, 600.0);
    BeginMode3D(cam);
    rlEnableShader(lit.id);
    int slot = 10;
    rlActiveTextureSlot(slot);
    rlEnableTexture(shadow.depth.id);
    rlSetUniform(locShadowMap, &slot, SHADER_UNIFORM_INT, 1);
    for (Shader sh : { spriteSh, foliageSh, groundSh }) {
        rlEnableShader(sh.id);
        rlSetUniform(GetShaderLocation(sh, "shadowMap"), &slot, SHADER_UNIFORM_INT, 1);
        SetShaderValueMatrix(sh, GetShaderLocation(sh, "lightVP"), lightVP);
    }
    rlActiveTextureSlot(0);
    DrawWorld(g);
    DrawFx(g);
    EndMode3D();
    EndTextureMode();
    rlActiveTextureSlot(slot);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlSetClipPlanes(RL_CULL_DISTANCE_NEAR, RL_CULL_DISTANCE_FAR);

    // 3) post-process to screen, then HUD (virtual 640x360 scaled up)
    BeginDrawing();
    ClearBackground(BLACK);
    Vector2 texel = { 1.0f / sw, 1.0f / sh };
    SetShaderValue(post, locPostTexel, &texel, SHADER_UNIFORM_VEC2);
    {
        auto U = [&](const char* n, const void* v, int t) { SetShaderValue(post, GetShaderLocation(post, n), v, t); };
        float focus = Vector3Distance(cam.position, cam.target), nearP = 0.1f, farP = 600.0f, blurPx = 11.0f * sh / 720.0f;
        float rayStrength = night > 0.5f ? 0.12f : 0.55f;
        Vector3 rc = V3(sunGlow);
        U("focus", &focus, SHADER_UNIFORM_FLOAT); U("nearP", &nearP, SHADER_UNIFORM_FLOAT); U("farP", &farP, SHADER_UNIFORM_FLOAT);
        U("blurPx", &blurPx, SHADER_UNIFORM_FLOAT); U("sunUV", &sunScreen, SHADER_UNIFORM_VEC2);
        U("rayCol", &rc, SHADER_UNIFORM_VEC3); U("rayStrength", &rayStrength, SHADER_UNIFORM_FLOAT);
        rlEnableShader(post.id);
        int dslot = 11;
        rlActiveTextureSlot(dslot);
        rlEnableTexture(scene.depth.id);
        rlSetUniform(GetShaderLocation(post, "depthTex"), &dslot, SHADER_UNIFORM_INT, 1);
        rlActiveTextureSlot(0);
    }
    BeginShaderMode(post);
    DrawTextureRec(scene.texture, { 0, 0, (float)sw, -(float)sh }, { 0, 0 }, WHITE);
    EndShaderMode();
    rlActiveTextureSlot(11);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    float s = std::min((float)sw / VW, (float)sh / VH);
    float offX = (sw - VW * s) / 2, offY = (sh - VH * s) / 2;
    Camera2D hud{};
    hud.offset = { offX, offY };
    hud.zoom = s;
    BeginMode2D(hud);
    DrawHudWorld(g, s, offX, offY);
    g.DrawOverlay();
    EndMode2D();
    if (shotPath) {                                      // own capture: TakeScreenshot over-reads on scaled Windows displays
        Image im = { rlReadScreenPixels(sw, sh), sw, sh, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        ExportImage(im, shotPath);
        UnloadImage(im);
        shotPath = nullptr;
    }
    EndDrawing();
}

void Renderer::LoadScene(int w, int h) {
    scene = RenderTexture2D{};
    scene.id = rlLoadFramebuffer();
    rlEnableFramebuffer(scene.id);
    scene.texture.id = rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    scene.texture.width = w; scene.texture.height = h;
    scene.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; scene.texture.mipmaps = 1;
    scene.depth.id = rlLoadTextureDepth(w, h, false);
    scene.depth.width = w; scene.depth.height = h; scene.depth.format = 19; scene.depth.mipmaps = 1;
    rlFramebufferAttach(scene.id, scene.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferAttach(scene.id, scene.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferComplete(scene.id);
    rlDisableFramebuffer();
    SetTextureFilter(scene.texture, TEXTURE_FILTER_BILINEAR);
    sceneW = w; sceneH = h;
}

void Renderer::UnloadScene() {
    rlUnloadFramebuffer(scene.id);
    rlUnloadTexture(scene.texture.id);
    rlUnloadTexture(scene.depth.id);
    sceneW = sceneH = 0;
}

#include "Player3D.inl"
