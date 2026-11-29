#include "Render3D.h"
#include "Game.h"
#include "Foliage.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

namespace {

constexpr float ZF = 1.0f;     // front edge of the walkable strip
constexpr float ZB = -4.0f;    // back edge of the walkable strip
// spell rank -> visual strength: 0 = a split ember, 1 = weakest .. 5 = strongest (6 = the frost nova's second wave)
static float RankS(int r) { return r <= 0 ? 0.33f : 0.55f + 0.225f * (std::min(r, 5) - 1); }

constexpr int   SHADOW_RES = 4096;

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
uniform int numLights; uniform vec4 lightPos[16]; uniform vec4 lightCol[16];
uniform float emissive;
out vec4 finalColor;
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
    if (texture(texture0, fragTexCoord).a < 0.35) discard;            // alpha cutout (hair cards); procedural meshes use an opaque white texture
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

// FXAA (after Timothy Lottes' FXAA, console-style): finds luma edges and blends along them, smoothing the jaggies
// and foliage edges the supersampling leaves behind.
const char* FXAA_FS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0; uniform vec2 texel;
out vec4 finalColor;
float L(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec2 uv = fragTexCoord;
    vec3 nw = texture(texture0, uv + vec2(-1.0, -1.0) * texel).rgb, ne = texture(texture0, uv + vec2(1.0, -1.0) * texel).rgb;
    vec3 sw = texture(texture0, uv + vec2(-1.0, 1.0) * texel).rgb, se = texture(texture0, uv + vec2(1.0, 1.0) * texel).rgb;
    vec3 m = texture(texture0, uv).rgb;
    float lnw = L(nw), lne = L(ne), lsw = L(sw), lse = L(se), lm = L(m);
    float lmin = min(lm, min(min(lnw, lne), min(lsw, lse))), lmax = max(lm, max(max(lnw, lne), max(lsw, lse)));
    if (lmax - lmin < max(0.0312, lmax * 0.125)) { finalColor = vec4(m, 1.0); return; }   // no edge: leave it sharp
    vec2 dir = vec2(-((lnw + lne) - (lsw + lse)), (lnw + lsw) - (lne + lse));
    float red = max((lnw + lne + lsw + lse) * 0.25 * (1.0 / 8.0), 1.0 / 128.0);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + red);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * texel;
    vec3 a = 0.5 * (texture(texture0, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(texture0, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(texture0, uv - dir * 0.5).rgb + texture(texture0, uv + dir * 0.5).rgb);
    float lb = L(b);
    finalColor = vec4((lb < lmin || lb > lmax) ? a : b, 1.0);
}
)";

const char* POST_FS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0; uniform sampler2D depthTex;
uniform vec2 texel; uniform float focus; uniform float nearP; uniform float farP; uniform float blurPx;
uniform vec2 sunUV; uniform vec3 rayCol; uniform float rayStrength;
uniform int hazeN; uniform vec4 haze[6]; uniform float ptime;
uniform float frostAmt;
uniform mat4 VP; uniform mat4 invVP; uniform vec3 camPos; uniform vec3 sunL; uniform vec3 skyC; uniform int rtOn;
out vec4 finalColor;
vec3 WPos(vec2 t) { vec4 w = invVP * vec4(t * 2.0 - 1.0, texture(depthTex, t).r * 2.0 - 1.0, 1.0); return w.xyz / w.w; }
vec3 Proj(vec3 p) { vec4 c = VP * vec4(p, 1.0); return vec3(c.xy / c.w * 0.5 + 0.5, c.z / c.w * 0.5 + 0.5); }
float Lin(float d) { float z = d * 2.0 - 1.0; return 2.0 * nearP * farP / (farP + nearP - z * (farP - nearP)); }
float CoC(float z) { return max(smoothstep(focus + 3.0, focus + 40.0, z) * 0.85, smoothstep(focus - 2.0, focus - 6.5, z)); }
// box-filtered downscale of the supersampled scene: 4 bilinear taps across this screen pixel's footprint
vec3 Down(vec2 uv) {
    vec2 o = texel * 0.25;
    return 0.25 * (texture(texture0, uv + vec2(-o.x, -o.y)).rgb + texture(texture0, uv + vec2(o.x, -o.y)).rgb +
                   texture(texture0, uv + vec2(-o.x, o.y)).rgb + texture(texture0, uv + vec2(o.x, o.y)).rgb);
}
vec3 Bright(vec2 uv) {
    vec3 c = texture(texture0, uv).rgb;
    return c * smoothstep(0.86, 1.0, max(max(c.r, c.g), c.b));
}
void main() {
    vec2 uv = fragTexCoord;
    // heat haze: shimmering refraction around fire (explosions, firebolts, burning wolves)
    vec2 asp = vec2(texel.y / texel.x, 1.0), duv = vec2(0.0);
    for (int i = 0; i < 6; i++) {
        if (i >= hazeN) break;
        float r = length((uv - haze[i].xy) * asp) / haze[i].z;
        if (r < 1.0) {
            float k = (1.0 - r) * (1.0 - r) * haze[i].w;
            duv += vec2(sin(uv.y * 150.0 + ptime * 23.0 + float(i) * 1.7), cos(uv.x * 130.0 + ptime * 19.0)) * k * 0.0035;
        }
    }
    uv += duv;
    float z = Lin(texture(depthTex, uv).r);
    float coc = CoC(z);
    // depth of field: tilt-shift diorama look, foreground blur may spill over sharp background
    vec3 c = Down(uv), acc = c;
    float tw = 1.0;
    for (int i = 0; i < 48; i++) {
        float a = float(i) * 2.39996, r = sqrt((float(i) + 0.5) / 48.0);
        vec2 suv = uv + vec2(cos(a), sin(a)) * r * blurPx * texel;
        float sz = Lin(texture(depthTex, suv).r), sc = CoC(sz);
        float reach = sz < z ? sc : min(sc, coc);
        float w = smoothstep(r - 0.15, r, reach);
        acc += texture(texture0, suv).rgb * w; tw += w;
    }
    c = acc / tw;
    // ---- screen-space "ray traced" lighting: ambient occlusion, contact shadows, stream reflections
    float d0 = texture(depthTex, uv).r;
    if (rtOn == 1 && d0 < 0.99999) {
        vec3 P = WPos(uv);
        vec3 N = normalize(cross(dFdx(P), dFdy(P)));
        if (dot(N, camPos - P) < 0.0) N = -N;
        float rnd = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2832;
        vec3 T = normalize(cross(N, abs(N.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))), B = cross(N, T);
        float occ = 0.0;
        for (int i = 0; i < 12; i++) {                       // hemisphere samples around the surface point
            float a = float(i) * 2.39996 + rnd, rr = 0.25 + 0.75 * fract(float(i) * 0.618);
            vec3 sdir = T * cos(a) * rr + B * sin(a) * rr + N * (0.2 + 0.8 * fract(float(i) * 0.37));
            vec3 q = Proj(P + sdir * 0.42 * (0.35 + 0.65 * float(i + 1) / 12.0));
            if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) continue;
            float sd = Lin(texture(depthTex, q.xy).r), qd = Lin(q.z);
            if (sd < qd - 0.02) occ += clamp(0.6 / max(qd - sd, 0.001), 0.0, 1.0);
        }
        float ao = 1.0 - clamp(occ / 12.0, 0.0, 1.0) * 0.72;
        float sh = 1.0;
        if (dot(N, sunL) > 0.05)                              // contact shadow: march toward the sun
            for (int i = 1; i <= 12; i++) {
                vec3 q = Proj(P + N * 0.015 + sunL * (0.035 * float(i) + 0.01 * rnd));
                if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) break;
                float sd = Lin(texture(depthTex, q.xy).r), qd = Lin(q.z);
                if (sd < qd - 0.025 && sd > qd - 0.5) { sh = 0.62; break; }
            }
        float sharp = clamp(1.0 - coc * 2.5, 0.0, 1.0);    // only where the image is in focus (DOF-blurred pixels mix other depths)
        c *= mix(1.0, ao * sh, sharp);
        float alpha = texture(texture0, uv).a;               // the stream is the only surface drawn ~85% opaque
        if (alpha < 0.95 && alpha > 0.7 && P.z < -10.6 && P.z > -14.4) {
            vec3 V = normalize(P - camPos), R = reflect(V, vec3(0.0, 1.0, 0.0));
            vec2 ripple = vec2(sin(ptime * 1.7 + P.x * 7.0 + P.z * 3.0), cos(ptime * 1.3 + P.x * 5.0)) * 0.004;
            vec3 refl = mix(skyC, skyC * 0.75, clamp(R.y * 2.0, 0.0, 1.0));
            vec3 Q = P; float st = 0.2;
            for (int i = 0; i < 36; i++) {                   // screen-space ray march of the mirrored view ray
                Q += R * st; st *= 1.1;
                vec3 q = Proj(Q);
                if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0) break;
                float sd = Lin(texture(depthTex, q.xy).r), qd = Lin(q.z);
                if (sd < qd && qd - sd < 1.0 + st * 2.0) { refl = texture(texture0, clamp(q.xy + ripple, 0.0, 1.0)).rgb; break; }
            }
            float fres = 0.3 + 0.55 * pow(1.0 - max(dot(-V, vec3(0.0, 1.0, 0.0)), 0.0), 3.0);
            c = mix(c, refl * vec3(0.82, 0.9, 0.95), fres);
        }
    }
    // bloom
    vec3 bloom = vec3(0.0); float bt = 0.0;
    for (int i = 0; i < 48; i++) {
        float a = float(i) * 2.39996, r = sqrt(float(i) + 0.5);
        float w = 1.0 / (1.0 + r * 0.45);
        bloom += Bright(uv + vec2(cos(a), sin(a)) * r * texel * 4.5) * w; bt += w;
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
    if (frostAmt > 0.0) {                                  // frost creeping in from the screen edges
        float fd = distance(uv, vec2(0.5));
        float fn = 0.5 + 0.5 * sin(uv.x * 95.0 + sin(uv.y * 63.0) * 3.0) * cos(uv.y * 87.0 - uv.x * 41.0);
        c = mix(c, vec3(0.84, 0.93, 1.0), frostAmt * smoothstep(0.36, 0.72, fd + fn * 0.09) * 0.8);
    }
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
    fxaa = LoadShaderFromMemory(nullptr, FXAA_FS);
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
        // fire puff: soft round falloff broken up by noise (flames, smoke)
        Image noise = GenImagePerlinNoise(64, 64, 17, 31, 5.0f);
        Color* np = LoadImageColors(noise);
        Image fi = GenImageColor(64, 64, BLANK);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                float dx = (x - 31.5f) / 31.5f, dy = (y - 31.5f) / 31.5f, d = std::sqrt(dx * dx + dy * dy);
                float a = std::clamp((1.0f - d) * 1.5f, 0.0f, 1.0f);
                a = a * a * (0.45f + 0.75f * np[y * 64 + x].r / 255.0f);
                ImageDrawPixel(&fi, x, y, { 255, 255, 255, (unsigned char)std::clamp(a * 255.0f, 0.0f, 255.0f) });
            }
        UnloadImageColors(np); UnloadImage(noise);
        fireTex = LoadTextureFromImage(fi);
        UnloadImage(fi);
        SetTextureFilter(fireTex, TEXTURE_FILTER_BILINEAR);
    }
    {   // lava: tileable noise -> black crust / glowing orange / yellow-hot veins (scrolled every frame)
        const int N = 128;
        auto Hs = [](int x, int y, int s) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffff) / 65535.0f; };
        auto VN = [&](float x, float y, int per, int s) {   // periodic value noise
            int xi = (int)std::floor(x), yi = (int)std::floor(y); float fx = x - xi, fy = y - yi;
            fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
            auto G = [&](int a, int b) { return Hs(((a % per) + per) % per, ((b % per) + per) % per, s); };
            return (G(xi, yi) * (1 - fx) + G(xi + 1, yi) * fx) * (1 - fy) + (G(xi, yi + 1) * (1 - fx) + G(xi + 1, yi + 1) * fx) * fy;
        };
        Image lavaImg = GenImageColor(N, N, BLACK);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                float u = x / (float)N, v = y / (float)N, n = 0, a = 0.5f;
                for (int o = 0; o < 4; ++o) { int per = 4 << o; n += a * VN(u * per, v * per, per, 11 + o); a *= 0.5f; }
                n /= 0.9375f;
                float vein = 1.0f - std::fabs(VN(u * 6, v * 6, 6, 41) - 0.5f) * 2.0f;          // ridged: bright cracks
                float hot = std::clamp((n - 0.42f) * 3.0f, 0.0f, 1.0f) * 0.75f + std::pow(vein, 6.0f) * 0.6f;
                hot = std::clamp(hot, 0.0f, 1.0f);
                Color c = hot < 0.25f ? Color{ (unsigned char)(30 + 160 * hot), (unsigned char)(10 + 20 * hot), 8, 255 }
                        : hot < 0.7f ? Color{ (unsigned char)(70 + 185 * (hot - 0.25f) / 0.45f), (unsigned char)(15 + 95 * (hot - 0.25f) / 0.45f), 10, 255 }
                        : Color{ 255, (unsigned char)(110 + 120 * (hot - 0.7f) / 0.3f), (unsigned char)(10 + 110 * (hot - 0.7f) / 0.3f), 255 };
                ImageDrawPixel(&lavaImg, x, y, c);
            }
        lavaTex = LoadTextureFromImage(lavaImg);
        UnloadImage(lavaImg);
        GenTextureMipmaps(&lavaTex);
        SetTextureFilter(lavaTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(lavaTex, TEXTURE_WRAP_REPEAT);
        // single leaf (white, tinted per leaf): pointed oval, midrib, side veins, darker rim, stem
        Image li = GenImageColor(64, 64, BLANK);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                float u = (x - 32) / 29.0f, v = (y - 32) / 29.0f;
                float wdt = 0.48f * std::pow(std::max(0.0f, 1 - u * u), 0.75f) * (1 + 0.08f * std::sin(u * 14));
                if (u < -0.82f && u > -1.05f && std::fabs(v) < 0.045f) { ImageDrawPixel(&li, x, y, { 150, 130, 100, 255 }); continue; }
                if (std::fabs(v) >= wdt || u < -0.9f) continue;
                float sh = 0.82f + 0.18f * (1 - std::fabs(v) / wdt);
                if (std::fabs(v) < 0.03f) sh *= 0.72f;
                else if (std::fabs(std::fmod(u * 3.5f + std::fabs(v) * 2.6f + 10, 1.0f) - 0.5f) < 0.05f) sh *= 0.84f;
                if (std::fabs(v) > wdt - 0.05f) sh *= 0.8f;
                unsigned char cv = (unsigned char)(255 * sh);
                ImageDrawPixel(&li, x, y, { cv, cv, cv, 255 });
            }
        {                                                     // ice crystal: 6-sided prism with a pointed tip
            MB cm;
            const int n = 6;
            for (int i = 0; i < n; ++i) {
                float a0 = 6.2832f * i / n, a1 = 6.2832f * (i + 1) / n;
                Vector3 b0 = { std::cos(a0), 0, std::sin(a0) }, b1 = { std::cos(a1), 0, std::sin(a1) };
                Vector3 m0 = { b0.x * 0.82f, 0.72f, b0.z * 0.82f }, m1 = { b1.x * 0.82f, 0.72f, b1.z * 0.82f };
                cm.Quad(b0, b1, m1, m0, i % 2 ? Color{ 235, 245, 255, 255 } : Color{ 205, 225, 245, 255 });
                cm.Tri(m0, m1, { 0, 1, 0 }, i % 2 ? Color{ 255, 255, 255, 255 } : Color{ 220, 235, 250, 255 });
            }
            crystalM = LoadModelFromMesh(cm.Build());
        }
        {                                                     // rune circle: rings, a hexagram and glyph strokes
            Image ri = GenImageColor(256, 256, BLANK);
            Color wc = { 255, 255, 255, 255 };
            for (int t = 0; t < 4; ++t) { ImageDrawCircleLines(&ri, 128, 128, 123 - t, wc); ImageDrawCircleLines(&ri, 128, 128, 113 - t, wc); ImageDrawCircleLines(&ri, 128, 128, 73 - t, wc); }
            for (int k = 0; k < 6; ++k) {
                float a0 = 6.2832f * k / 6, a1 = 6.2832f * (k + 2) / 6;
                for (int t = -2; t <= 2; ++t)
                    ImageDrawLine(&ri, 128 + (int)(std::cos(a0) * 111) + t, 128 + (int)(std::sin(a0) * 111), 128 + (int)(std::cos(a1) * 111) + t, 128 + (int)(std::sin(a1) * 111), wc);
            }
            for (int k = 0; k < 28; ++k) {                    // glyphs in the outer band
                float a = 6.2832f * k / 28;
                for (int q = 0; q < 3; ++q) {
                    float r0 = 98 + 10 * H(k, q, 1), r1 = 98 + 10 * H(k, q, 2), da = 0.06f * (H(k, q, 3) - 0.5f);
                    for (int t = 0; t < 2; ++t)
                        ImageDrawLine(&ri, 128 + (int)(std::cos(a) * r0) + t, 128 + (int)(std::sin(a) * r0), 128 + (int)(std::cos(a + da) * r1) + t, 128 + (int)(std::sin(a + da) * r1), wc);
                }
            }
            runeTex = LoadTextureFromImage(ri);
            UnloadImage(ri);
            GenTextureMipmaps(&runeTex);
            SetTextureFilter(runeTex, TEXTURE_FILTER_TRILINEAR);
        }
        leafOneTex = LoadTextureFromImage(li);
        UnloadImage(li);
        GenTextureMipmaps(&leafOneTex);
        SetTextureFilter(leafOneTex, TEXTURE_FILTER_TRILINEAR);
    }
    BuildWolfModel();
    LoadHero();
    LoadCreatures();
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
    mushrooms.clear(); pits.clear(); platformGlows.clear(); caveCrystals.clear(); caveCeil.clear(); lavaSpans.clear();
    for (auto& m : crumbleModels) if (m.meshCount) { m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; UnloadModel(m); }
    crumbleModels.clear(); crumbleCenter.clear();
    chunkX0.clear();
    if (built) UnloadModel(far);
    built = false;
}

void Renderer::Unload() {
    FreeLevel();
    UnloadSprites();
    for (auto& m : pm) UnloadModel(m);
    UnloadTexture(glowTex); UnloadTexture(fireTex); UnloadTexture(leafOneTex); UnloadTexture(runeTex); UnloadModel(crystalM);
    for (auto& m : wm) UnloadModel(m);
    UnloadModel(capeModel);
    for (auto& m : heroM) UnloadModel(m);
    for (Rig* r : { &wolfRig, &hawkRig }) if (r->ok) { UnloadModel(r->m); r->ok = false; }
    for (auto& m : goblinH.m) UnloadModel(m);
    UnloadTexture(leafTex); UnloadTexture(barkTex); UnloadTexture(groundTex); UnloadShader(groundSh);
    UnloadShader(foliageSh); UnloadShader(foliageDepth);
    UnloadModel(cube); UnloadModel(sphere); UnloadModel(ring);
    UnloadShader(lit); UnloadShader(depthSh); UnloadShader(post); UnloadShader(fxaa);
    if (fxW) { UnloadRenderTexture(fxRT); fxW = fxH = 0; }
    if (sceneW) UnloadScene();
    rlUnloadFramebuffer(shadow.id);
    rlUnloadTexture(shadow.depth.id);
}

Vector3 Renderer::W(float px, float py, float z) const {
    return { px / world::TILE, levelRows - py / world::TILE, z };
}

// ================================================================== level geometry

namespace { void BuildPlatformRun(MB& mb, TreeMB& tm, const Palette& pal, int xa, int xb, float top, float groundA, float groundB, float rowBottom, int seed, std::vector<Vector3>& glowsOut,
                              const std::function<float(float, float)>& groundUnder);
            void BuildClimbTree(MB& mb, TreeMB& tm, const Palette& pal, const world::Level& L, const world::ClimbTree& t, std::vector<MB>& crumbOut);
            void BuildMushroom(MB& mb, Vector3 p, float s, int kind, int seed);
            void BuildRock(MB& mb, TreeMB& tm, const Palette& pal, Vector3 p, float s, int seed);
            void BuildRemains(MB& mb, Vector3 p, float dir, int seed);
            void Spike(MB& mb, Vector3 base, Vector3 dir, float len, float r, Color c, int seed);
            void BuildCaveLedge(MB& mb, float xa, float xb, float top, int seed, const std::function<float(float, float)>& groundUnder, std::vector<Renderer::CaveCrystal>& crystals);
            void CrystalCluster(std::vector<Renderer::CaveCrystal>& out, Vector3 p, float s, int seed, bool light);
            void BuildBridge(MB& mb, float xa, float xb, float top, bool cave, int seed, std::vector<Vector3>& glowsOut);
            extern const Color CAVE_ROCK, CAVE_ROCK_DARK, CAVE_MOSS; }

static float xs_seed(int x, int side) { return x * 1.37f + side * 4.1f; }

void Renderer::Build(const Game& g) {
    FreeLevel();
    const world::Level& L = g.lvl;
    levelRows = L.h;
    builtSeed = L.seed;
    builtDepth = L.depth;
    region = world::Region(L.depth);
    const bool cave = region == 1;
    const Palette pal = MakePalette(L.depth);
    const int h = L.h;
    for (const auto& lv : L.lava) lavaSpans.push_back({ (float)lv.x0, (float)(lv.x1 + 1), (float)(h - lv.row) - 0.3f });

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

    if (cave) {                                                       // cave ceiling: ~6.5 tiles above the highest floor or ledge nearby
        std::vector<float> hi(L.w, 0.0f);
        for (int x = 0; x < L.w; ++x) {
            float m = L.surf[x] >= 0 ? (float)(h - L.surf[x]) : backH[x];
            for (int y = 0; y < h; ++y) if (L.At(x, y) == world::Platform) { m = std::max(m, (float)(h - y)); break; }
            hi[x] = m;
        }
        caveCeil.assign(L.w, 0.0f);
        for (int x = 0; x < L.w; ++x) {
            float m = 0;
            for (int k = -7; k <= 7; ++k) m = std::max(m, hi[std::clamp(x + k, 0, L.w - 1)]);
            caveCeil[x] = m + 6.5f + 1.2f * std::sin(x * 0.21f) + 0.6f * std::sin(x * 0.53f + 1);
        }
        for (int it = 0; it < 3; ++it)                                   // smooth
            for (int x = 1; x + 1 < L.w; ++x) caveCeil[x] = std::max(caveCeil[x], (caveCeil[x - 1] + caveCeil[x] + caveCeil[x + 1]) / 3);
    }
    auto D = [&](float x, float y) { return ZF + (FBM(x * 0.85f, y * 0.85f, 11) - 0.5f) * 0.55f + 0.08f; };
    auto Top = [&](int x) { return (x >= 0 && x < L.w && L.surf[x] >= 0) ? (float)(h - L.surf[x]) : -10.0f; };
    // ground under a vertical prop of radius r at x: the lowest surface it covers, or the ravine floor over a pit
    // (trunks always reach the ground: no floating trees)
    std::function<float(float, float)> GroundUnder = [&](float x, float r) {
        float gmin = 1e9f;
        for (int c = (int)std::floor(x - r); c <= (int)std::floor(x + r); ++c) gmin = std::min(gmin, Top(c));
        return gmin < -5 ? -9.6f : gmin;
    };
    // natural edges: where a column drops to a lower neighbour, the edge outline wanders (mostly eroded back, sometimes
    // overhanging) and pit walls lean inward as they go down, so pits read as rocky ravines instead of boxes
    auto EdgeE = [&](float xs, float z) { return (FBM(z * 0.85f + xs * 3.7f, xs * 1.9f + 5, 29) - 0.6f) * 0.85f; };
    auto EdgeShift = [&](int x, int side, float y, float z) -> float {   // signed x offset of the wall/edge at (y, z)
        int nx = side ? x + 1 : x - 1;
        if (nx < 0 || nx >= L.w) return 0.0f;
        float top = Top(x), lo = Top(nx);
        if (lo >= top) return 0.0f;
        bool pit = lo < -5;
        float fade = pit ? 1.0f : std::clamp((y - lo) * 2.0f, 0.0f, 1.0f);
        float inward = pit ? std::min(0.55f, (top - y) * 0.09f) + 0.25f * (FBM(y * 0.7f, z * 0.5f + xs_seed(x, side), 27) - 0.5f) * std::min(1.0f, (top - y)) : 0.0f;
        return (side ? 1.0f : -1.0f) * (EdgeE(side ? x + 1.0f : (float)x, z) * fade + inward);
    };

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
                    if (cave) return WithA(Shade(Mix(Color{ 120, 126, 142, 255 }, Color{ 70, 120, 116, 255 }, moss * 0.5f), ao * 0.8f), 255);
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
                            if (i == 2 && q % 3 != 0) P4[q].x += EdgeShift(x, 1, qy[q], P4[q].z);      // right edge vertices (qx == xb)
                            if (i == 0 && q % 3 == 0) P4[q].x += EdgeShift(x, 0, qy[q], P4[q].z);      // left edge vertices (qx == xa)
                            N4[q] = FrontN(qx[q], qy[q]);
                            M4[q] = { 0, RockM(qx[q], qy[q]) };
                            C4[q] = CliffTint(qx[q], qy[q]);
                        }
                        GQuad(gm, P4, N4, M4, C4);
                    }
                }
                // ---- side walls where the neighbour is lower (steps and pit edges)
                const float zs[5] = { ZB, -3.0f, -2.0f, -1.0f, 0.0f };   // same z stations as the top surface, so the eroded edge lines up
                for (int side = 0; side < 2; ++side) {
                    int nx = side ? x + 1 : x - 1;
                    if (nx < 0 || nx >= L.w) continue;
                    float lo = Top(nx);
                    if (lo >= top) continue;
                    float xs = side ? x1 : x0, dir = side ? 1.0f : -1.0f;
                    const bool pitWall = lo < -5;
                    int rows = (int)std::ceil((top - lo) * (pitWall ? 2.5f : 3.0f));
                    auto P = [&](float y, int k) {
                        if (k == 5) { float z = D(xs, y); return Vector3{ xs + EdgeShift(x, side, y, z), y, z }; }
                        float off = (FBM(y * 1.2f, zs[k] * 1.2f + xs, 23) - 0.5f) * (pitWall ? 0.5f : 0.55f) * std::min(1.0f, (top - y) * 3);
                        if (!pitWall) {                               // steps slump into a rough slope instead of a sheer box wall
                            float d = top - y, hh = top - lo;
                            off += (0.12f + 0.22f * FBM(zs[k] * 0.6f + xs * 2.3f, 1.7f, 71)) * d * std::min(1.0f, d / std::max(0.01f, hh) * 1.3f);
                        }
                        return Vector3{ xs + EdgeShift(x, side, y, zs[k]) + dir * off, y, zs[k] };
                    };
                    for (int j = 0; j < rows; ++j) {
                        float ya = lo + (top - lo) * j / rows, yb = lo + (top - lo) * (j + 1) / rows;
                        for (int k = 0; k < 5; ++k) {
                            Vector3 P4[4];
                            if (side) { P4[0] = P(ya, k + 1); P4[1] = P(ya, k); P4[2] = P(yb, k); P4[3] = P(yb, k + 1); }
                            else { P4[0] = P(ya, k); P4[1] = P(ya, k + 1); P4[2] = P(yb, k + 1); P4[3] = P(yb, k); }
                            Vector3 nn = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(P4[1], P4[0]), Vector3Subtract(P4[2], P4[0])));
                            Vector3 N4[4] = { nn, nn, nn, nn };
                            Vector2 M4[4]; Color C4[4];
                            for (int q = 0; q < 4; ++q) {
                                float dark = pitWall ? (cave ? std::clamp(1.0f - (top - P4[q].y) * 0.14f, 0.1f, 1.0f) : std::clamp(1.0f - (top - P4[q].y) * 0.075f, 0.28f, 1.0f)) : 1.0f;   // light dies off down the ravine
                                M4[q] = { 0, pitWall ? std::min(1.0f, 0.5f + RockM(P4[q].z * 0.7f + xs, P4[q].y)) : RockM(P4[q].z * 0.7f + xs, P4[q].y) };
                                C4[q] = Shade(CliffTint(P4[q].z + xs, P4[q].y), 0.92f * dark);
                            }
                            GQuad(gm, P4, N4, M4, C4);
                        }
                    }
                    if (!pitWall) {                                      // steps: grass curling over the lip, a few stones at the foot
                        for (int i = 0; i < 3; ++i) {
                            float z = ZB + 0.2f + (ZF - ZB - 0.4f) * H(x * 2 + side, i, 180);
                            GrassTuft(tm.leaf, { xs + EdgeShift(x, side, top, z) - dir * 0.06f, top - 0.03f, z }, 0.22f + 0.2f * H(x, i, 181), 0.45f, 7, Shade(pal.grass[1], 1.15f), dir * 0.5f);
                            if (H(x * 2 + side, i, 182) < 0.4f) {
                                float zr = ZB + 0.3f + (ZF - ZB - 0.6f) * H(x * 2 + side, i, 183);
                                mb.Blob({ xs + dir * (0.25f + 0.25f * (top - lo)), lo + 0.06f, zr }, { 0.14f + 0.16f * H(x, i, 184), 0.1f + 0.08f * H(x, i, 185), 0.16f }, Shade(Mix(pal.rock, pal.rockDark, 0.4f), 0.9f), 255, x * 41 + i, 3, 6);
                            }
                        }
                    }
                    if (pitWall && cave) {                               // chasm walls: jutting spikes, crystals glinting in the dark below
                        for (int i = 0; i < 6; ++i) {
                            float z = ZB + 0.3f + (ZF - ZB - 0.6f) * H(x * 2 + side, i, 140);
                            float ry = top - 0.6f - 5.0f * H(x * 2 + side, i, 144);
                            float sh = std::clamp(1.0f - (top - ry) * 0.075f, 0.3f, 1.0f);
                            if (H(x * 2 + side, i, 145) < 0.5f)
                                Spike(mb, { xs + EdgeShift(x, side, ry, z) - dir * 0.05f, ry, z }, Vector3Normalize({ dir, -0.35f + 0.5f * H(x, i, 146), 0.15f }),
                                      0.35f + 0.5f * H(x, i, 147), 0.1f + 0.08f * H(x, i, 148), Shade(CAVE_ROCK, sh), x * 37 + i);
                            else if (H(x * 2 + side, i, 149) < 0.45f)
                                CrystalCluster(caveCrystals, { xs + EdgeShift(x, side, ry, z) + dir * 0.05f, ry, z }, 0.35f + 0.35f * H(x, i, 150), x * 53 + i * 7 + side,
                                               H(x * 2 + side, i, 151) < 0.4f);
                        }
                        Spike(mb, { xs + EdgeShift(x, side, top, 0.2f) - dir * 0.04f, top - 0.05f, 0.2f }, { 0, -1, 0 }, 0.5f + 0.7f * H(x, side, 152), 0.12f, CAVE_ROCK_DARK, x * 41 + side);
                    } else if (pitWall) {                                // roots and creepers hanging into the ravine, rocks jutting out
                        for (int i = 0; i < 5; ++i) {
                            float z = ZB + 0.3f + (ZF - ZB - 0.6f) * H(x * 2 + side, i, 140);
                            if (H(x * 2 + side, i, 141) < 0.6f)
                                Blade2(mb, { xs + EdgeShift(x, side, top, z) - dir * 0.02f, top - 0.04f, z }, -(0.5f + 1.6f * H(x * 2 + side, i, 142)), dir * 0.08f, 0.03f + 0.03f * H(x, i, 143),
                                       Shade(pal.trunk, 0.75f), i % 2 ? Shade(pal.grass[2], 0.7f) : Shade(pal.trunk, 0.5f));
                            float ry = top - 1.0f - 4.0f * H(x * 2 + side, i, 144);
                            if (H(x * 2 + side, i, 145) < 0.45f)
                                mb.Blob({ xs + EdgeShift(x, side, ry, z) + dir * 0.1f, ry, z }, { 0.22f + 0.25f * H(x, i, 146), 0.18f + 0.15f * H(x, i, 147), 0.3f },
                                        Shade(Mix(pal.rock, pal.rockDark, 0.5f), std::clamp(1.0f - (top - ry) * 0.075f, 0.3f, 1.0f)), 255, x * 31 + i, 3, 6);
                        }
                        for (int i = 0; i < 3; ++i) {                     // grass leaning over the lip
                            float z = ZB + 0.2f + (ZF - ZB - 0.4f) * H(x * 2 + side, i, 148);
                            GrassTuft(tm.leaf, { xs + EdgeShift(x, side, top, z) - dir * 0.08f, top - 0.03f, z }, 0.25f + 0.2f * H(x, i, 149), 0.45f, 7, Shade(pal.grass[1], 1.2f), dir * 0.6f);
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
                        for (int q = 0; q < 4; ++q) {
                            if (i == 2 && (q == 1 || q == 2)) P4[q].x += EdgeShift(x, 1, top, P4[q].z);
                            if (i == 0 && (q == 0 || q == 3)) P4[q].x += EdgeShift(x, 0, top, P4[q].z);
                        }
                        Vector3 N4[4] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 } };
                        Vector2 M4[4]; Color C4[4];
                        for (int q = 0; q < 4; ++q) {
                            if (cave) {                                   // cave floor: gravelly rock, damp patches of teal moss
                                float n = FBM(P4[q].x * 0.5f, P4[q].z * 0.5f, 51), moss = std::clamp((FBM(P4[q].x * 0.35f, P4[q].z * 0.35f, 58) - 0.62f) * 4.0f, 0.0f, 1.0f);
                                M4[q] = { 0.35f * SoilM(P4[q].x, P4[q].z), 0.75f + 0.25f * n };
                                C4[q] = WithA(Mix(Shade(Color{ 128, 132, 146, 255 }, 0.8f + 0.25f * n), Color{ 70, 120, 112, 255 }, moss * 0.7f), 255);
                            } else { M4[q] = { SoilM(P4[q].x, P4[q].z), 0 }; C4[q] = TopTint(P4[q].x, P4[q].z); }
                        }
                        GQuad(gm, P4, N4, M4, C4);
                    }
                }
                // ---- overhanging turf lip + hanging roots
                if (cave && L.IsLava(x)) {}                              // lava trench: nothing pokes through the flow
                else if (cave) {                                         // caves: pebbles, cave moss, crystals and stalagmites instead of grass
                    for (int i = 0; i < 6; ++i) {
                        float bx = x0 + H(x, i, 6), bz = ZB + 0.2f + (ZF - ZB - 0.4f) * H(x, i, 7);
                        mb.Blob({ bx, top + 0.02f, bz }, { 0.06f + 0.08f * H(x, i, 8), 0.04f + 0.04f * H(x, i, 9), 0.06f + 0.07f * H(x, i, 10) }, Shade(CAVE_ROCK, 0.7f + 0.4f * H(x, i, 11)), 255, x * 17 + i, 3, 5);
                    }
                    for (int i = 0; i < 3; ++i)
                        if (H(x, i, 12) < 0.35f) GrassTuft(tm.leaf, { x0 + H(x, i, 13), top, -3.5f + 2.6f * H(x, i, 14) }, 0.12f + 0.1f * H(x, i, 15), 0.3f, 7, Color{ 80, 150, 140, 255 }, H(x, i, 16) * 3);
                    if (H(x, 80) < 0.09f) CrystalCluster(caveCrystals, { x0 + 0.5f, top, -3.3f + 2.4f * H(x, 81) }, 0.6f + 0.6f * H(x, 82), x * 13, H(x, 83) < 0.6f);
                    if (H(x, 84) < 0.08f) Spike(mb, { x0 + 0.5f, top - 0.1f, -3.4f + 1.6f * H(x, 85) }, { 0, 1, 0 }, 0.8f + 1.6f * H(x, 86), 0.22f + 0.2f * H(x, 87), Shade(CAVE_ROCK, 0.9f), x * 29);
                    if (H(x, 88) < 0.06f) BuildRock(mb, tm, pal, { x0 + 0.5f, top, -2.9f + 1.8f * H(x, 89) }, 0.35f + 0.5f * H(x, 90), x * 7);
                    if (H(x, 91) < 0.08f)                                // glowing cave mushrooms
                        for (int i = 0; i < 3 + (int)(H(x, 92) * 4); ++i)
                            mushrooms.push_back({ { x0 + 0.3f + 0.4f * H(x, 93) + (H(x, i, 94) - 0.5f) * 0.5f, top, -2.8f + 2.6f * H(x, 95) + (H(x, i, 96) - 0.5f) * 0.4f }, 0.08f + 0.12f * H(x, i, 97),
                                                  H(x, 98) < 0.5f ? Color{ 90, 220, 230, 255 } : Color{ 170, 110, 255, 255 }, true });
                } else {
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
                for (int i = 0; i < 18; ++i) {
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
                if (!cave && H(x, 80) < 0.13f) Fern(mb, { x0 + 0.5f, top, -3.4f + 2.4f * H(x, 81) }, 0.6f + 0.5f * H(x, 82), pal.leaf[x % 3], x * 13);
                if (H(x, 83) < 0.07f) BuildRock(mb, tm, pal, { x0 + 0.5f, top, -2.9f + 1.8f * H(x, 84) }, 0.35f + 0.5f * H(x, 85), x * 7);
                if (H(x, 86) < 0.11f) {                                 // mushrooms: fly agarics, boletes, slender clusters, chanterelles, glowing caps
                    float roll = H(x, 87);
                    Vector3 mp = { x0 + 0.2f + 0.6f * H(x, 91), top, -3.3f + 3.6f * H(x, 92) };
                    bool glow = (L.depth >= 3 && roll < 0.5f) || roll < 0.18f;
                    if (glow)
                        for (int i = 0; i < 2 + (int)(H(x, 88) * 4); ++i)
                            mushrooms.push_back({ { mp.x + (H(x, i, 93) - 0.5f) * 0.5f, top, mp.z + (H(x, i, 94) - 0.5f) * 0.4f }, 0.1f + 0.14f * H(x, i, 95),
                                                  H(x, 96) < 0.6f ? Color{ 90, 220, 230, 255 } : Color{ 170, 110, 255, 255 }, true });
                    else BuildMushroom(mb, mp, 0.45f + 0.5f * H(x, 89), roll < 0.4f ? 0 : roll < 0.58f ? 1 : roll < 0.8f ? 2 : 3, x * 19);
                }
                if (H(x, 97) < 0.022f)                                  // giant colourful toadstools further back
                    BuildMushroom(mb, { x0 + 0.5f, top, -3.4f + 0.8f * H(x, 98) }, 0.8f + 0.6f * H(x, 99), 4, x * 23);
                if (H(x, 93) < 0.025f && Top(x + 1) == top && Top(x + 2) == top) {   // fallen mossy log
                    Matrix m = MatrixMultiply(MatrixMultiply(MatrixRotateZ(-PI / 2), MatrixRotateY(0.25f * (H(x, 94) - 0.5f))), MatrixTranslate(x0 + 0.2f, top + 0.2f, -2.7f));
                    PrismM(mb, m, 0.2f, 0.18f, 2.2f, 8, pal.trunk);
                    mb.Blob({ x0 + 1.2f, top + 0.36f, -2.7f }, { 0.7f, 0.08f, 0.16f }, Shade(pal.grass[2], 0.85f), 220, x * 3, 3, 6);
                } else if (H(x, 95) < 0.03f) {
                    mb.Prism({ x0 + 0.5f, top, -3.0f }, 0.28f, 0.25f, 0.35f, 9, pal.trunk);
                    mb.Cone({ x0 + 0.5f, top + 0.35f, -3.0f }, 0.25f, 0.015f, 9, Color{ 196, 160, 112, 255 }, 255, x);
                }
                }   // forest dressing
                // underground continuation below the level
                mb.Quad({ x0 + EdgeShift(x, 0, -10, ZF), -10, ZF }, { x1 + EdgeShift(x, 1, -10, ZF), -10, ZF }, { x1 + EdgeShift(x, 1, 0.02f, ZF), 0.02f, ZF },
                        { x0 + EdgeShift(x, 0, 0.02f, ZF), 0.02f, ZF }, Shade(pal.rockDark, 0.7f));
            } else {
                mb.Quad({ x0, -9.6f, ZF }, { x1, -9.6f, ZF }, { x1, -9.6f, ZB }, { x0, -9.6f, ZB }, Shade(pal.rockDark, 0.22f));
                for (int i = 0; i < 2; ++i)                               // rubble on the ravine floor
                    mb.Blob({ x0 + H(x, i, 150), -9.5f, ZB + 0.5f + 4.0f * H(x, i, 151) }, { 0.5f, 0.35f, 0.5f }, Shade(pal.rockDark, 0.3f), 255, x * 13 + i, 3, 6);
                {                                                         // rocky back wall of the ravine (instead of a flat plane)
                    const float yTop = std::max(Top(x - 1), Top(x + 1)) + 0.2f;
                    auto BZ = [&](float xx, float yy) { return ZB + 0.25f + 0.75f * FBM(xx * 0.9f, yy * 0.9f, 33); };
                    const int rowsB = (int)std::ceil((yTop + 10) * 2);
                    for (int j = 0; j < rowsB; ++j) {
                        float ya = -10 + (yTop + 10) * j / rowsB, yb = -10 + (yTop + 10) * (j + 1) / rowsB;
                        for (int i = 0; i < 3; ++i) {
                            float xa = x0 + i / 3.0f, xb = x0 + (i + 1) / 3.0f;
                            const float qx[4] = { xa, xb, xb, xa }, qy[4] = { ya, ya, yb, yb };
                            Vector3 P4[4], N4[4]; Vector2 M4[4]; Color C4[4];
                            for (int q = 0; q < 4; ++q) {
                                P4[q] = { qx[q], qy[q], BZ(qx[q], qy[q]) };
                                const float e = 0.05f;
                                N4[q] = Vector3Normalize({ -(BZ(qx[q] + e, qy[q]) - BZ(qx[q] - e, qy[q])) / (2 * e), -(BZ(qx[q], qy[q] + e) - BZ(qx[q], qy[q] - e)) / (2 * e), 1 });
                                M4[q] = { 0, 0.85f };
                                C4[q] = Shade(Color{ 160, 156, 150, 255 }, std::clamp(1.0f - (yTop - qy[q]) * 0.075f, 0.25f, 1.0f));
                            }
                            GQuad(gm, P4, N4, M4, C4);
                        }
                    }
                }
                if (!pits.empty() && pits.back().x1 == x0) pits.back().x1 = x1;
                else pits.push_back({ x0, x1, std::max(Top(x - 1), Top(x + 1)) });
            }

            // ---- background terrace with a stream running through it
            const float bh = backH[x], nb = x + 1 < L.w ? backH[x + 1] : bh;
            {
                // below the walkable floor the terrace face is hidden: a plain quad. Where the terrace rises above a dip
                // it becomes an eroded earthen bank that slumps forward onto the floor, instead of a flat box wall.
                const bool bank = L.surf[x] >= 0 && std::max(bh, nb) > top + 0.05f;
                const float base = bank ? top - 0.05f : -10.0f;
                const float hA = bank ? std::max(bh, top) : bh, hB = bank ? std::max(nb, top) : nb;
                {
                    Vector3 P4[4] = { { x0, -10, ZB }, { x1, -10, ZB }, { x1, bank ? base : hB, ZB }, { x0, bank ? base : hA, ZB } };
                    Vector3 N4[4] = { { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 }, { 0, 0, 1 } };
                    Vector2 M4[4] = { { 0, 0.6f }, { 0, 0.6f }, { 0, 0.2f }, { 0, 0.2f } };
                    Color c = { 140, 140, 140, 255 };
                    Color C4[4] = { c, c, c, c };
                    GQuad(gm, P4, N4, M4, C4);
                }
                if (bank) {
                    auto BankP = [&](float xq, float t) {
                        float hq = hA + (hB - hA) * (xq - x0);
                        float hgt = std::max(0.0f, hq - base);
                        float y = base + hgt * t;
                        float slump = 0.45f + 0.35f * FBM(xq * 0.35f, 3.1f, 61);             // how far the foot spreads forward
                        float bell = std::sin(t * 3.14159f);
                        float n = ((FBM(xq * 1.3f, y * 1.3f, 63) - 0.5f) * 0.8f + (FBM(xq * 0.55f, 9.0f, 64) - 0.5f) * 1.2f) * std::min(1.0f, hgt) * bell;   // lumps + gullies
                        float z = ZB + std::pow(1.0f - t, 1.4f) * hgt * slump + n;
                        if (t > 0.75f) {                              // ragged turf lip: mounds above the terrace edge, never below it
                            float bump = std::max(0.0f, FBM(xq * 1.7f, 2.0f, 66) - 0.42f) * 0.9f * (t - 0.75f) * 4.0f;
                            y += bump; z += bump * 0.3f;
                        }
                        float dx = (FBM(y * 1.1f + 4, xq * 0.7f, 65) - 0.5f) * 0.25f * std::sin(t * 3.14159f);
                        return Vector3{ xq + dx, y + (t > 0 && t < 1 ? (FBM(xq * 2.1f, t * 3, 67) - 0.5f) * 0.12f : 0.0f), z };
                    };
                    const int rows = std::max(3, (int)std::ceil((std::max(hA, hB) - base) * 3));
                    for (int i = 0; i < 3; ++i) {
                        float xa = x0 + i / 3.0f, xb = x0 + (i + 1) / 3.0f;
                        for (int j = 0; j < rows; ++j) {
                            float ta = (float)j / rows, tb = (float)(j + 1) / rows;
                            Vector3 P4[4] = { BankP(xa, ta), BankP(xb, ta), BankP(xb, tb), BankP(xa, tb) };
                            Vector3 nn = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(P4[1], P4[0]), Vector3Subtract(P4[3], P4[0])));
                            Vector3 N4[4] = { nn, nn, nn, nn };
                            Vector2 M4[4]; Color C4[4];
                            const float tq[4] = { ta, ta, tb, tb };
                            for (int q = 0; q < 4; ++q) {
                                float grassy = std::clamp((nn.y - 0.45f) * 2.5f, 0.0f, 1.0f) * 0.8f + (tq[q] > 0.85f ? 0.3f : 0.0f);   // flatter slopes grow grass
                                float rock = std::clamp((FBM(P4[q].x * 0.9f, P4[q].y * 0.9f, 69) - 0.55f) * 3.0f, 0.0f, 1.0f) * (1 - grassy);
                                M4[q] = { 0, rock };
                                float moss = std::clamp((FBM(P4[q].x * 0.8f + P4[q].z, P4[q].y * 0.8f, 41) - 0.58f) * 4.0f, 0.0f, 1.0f);
                                Color soil = Shade(Mix(Color{ 170, 170, 170, 255 }, Color{ 105, 150, 70, 255 }, moss * 0.8f), 0.8f + 0.25f * VN(P4[q].x * 2, P4[q].y * 2, 43));
                                C4[q] = Shade(Mix(soil, Color{ 120, 170, 70, 255 }, std::min(1.0f, grassy)), 0.8f + 0.2f * tq[q]);
                            }
                            GQuad(gm, P4, N4, M4, C4);
                        }
                    }
                    for (int i = 0; i < 2; ++i) {                     // ferns and shrubs rooted in the bank
                        float xq = x0 + H(x, i, 186), tq = 0.25f + 0.55f * H(x, i, 187);
                        Vector3 sp = BankP(xq, tq);
                        if (!cave && H(x, i, 188) < 0.45f) Fern(mb, { sp.x, sp.y - 0.05f, sp.z + 0.05f }, 0.5f + 0.4f * H(x, i, 189), pal.leaf[(x + i) % 3], x * 23 + i);
                        else if (H(x, i, 188) < 0.7f) BushCards(tm.leaf, pal, { sp.x, sp.y - 0.1f, sp.z }, 0.5f + 0.4f * H(x, i, 190), x * 29 + i);
                    }
                    for (int i = 0; i < 6; ++i) {                     // grass over the lip, stones and tufts at the foot
                        float xq = x0 + H(x, i, 170);
                        Vector3 lip = BankP(xq, 0.97f);
                        if (!cave) GrassTuft(tm.leaf, { lip.x, lip.y - 0.02f, lip.z + 0.05f }, 0.25f + 0.2f * H(x, i, 171), 0.45f, 7, Shade(pal.grass[1], 1.15f), 0);
                        Vector3 foot = BankP(xq, 0.08f);
                        if (H(x, i, 172) < 0.35f)
                            mb.Blob({ foot.x, top + 0.05f, foot.z + 0.1f }, { 0.16f + 0.2f * H(x, i, 173), 0.12f + 0.1f * H(x, i, 174), 0.18f }, Shade(Mix(pal.rock, pal.rockDark, 0.4f), 0.9f), 255, x * 37 + i, 3, 6);
                        else if (H(x, i, 175) < 0.6f && !cave)
                            GrassTuft(tm.leaf, { foot.x, top, foot.z + 0.15f }, 0.3f + 0.2f * H(x, i, 176), 0.5f, 7, pal.grass[i % 3], 0);
                    }
                }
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
                    if (cave) { M4[q] = { bank ? 0.4f : 0.2f * patch, 0.9f }; C4[q] = Shade(bank ? Color{ 96, 100, 114, 255 } : Color{ 112, 116, 130, 255 }, 0.75f + 0.3f * FBM(P4[q].x * 0.2f, P4[q].z * 0.2f, 63)); }
                }
                GQuad(gm, P4, N4, M4, C4);
            }
            Color wcol = { 210, 230, 240, 235 };
            wm.Quad({ x0, bh - 0.35f, -10.9f }, { x1, nb - 0.35f, -10.9f }, { x1, nb - 0.35f, -14.1f }, { x0, bh - 0.35f, -14.1f }, wcol, 235);
            if (cave) {                                                   // underground river banks: rocks, stalagmites, crystals
                for (int i = 0; i < 4; ++i) {
                    float bz = H(x, i, 30) < 0.6f ? ZB - 0.5f - 5.5f * H(x, i, 31) : -15.2f - 12.0f * H(x, i, 31);
                    float bx = x0 + H(x, i, 32), by = bh + (nb - bh) * (bx - x0);
                    float r = H(x, i, 33);
                    if (r < 0.35f) Spike(mb, { bx, by - 0.1f, bz }, { 0, 1, 0 }, 0.8f + 2.5f * H(x, i, 34), 0.25f + 0.3f * H(x, i, 35), Shade(CAVE_ROCK, 0.7f + 0.3f * H(x, i, 36)), x * 41 + i);
                    else if (r < 0.5f && bz > -12.0f) CrystalCluster(caveCrystals, { bx, by, bz }, 0.7f + 0.8f * H(x, i, 37), x * 43 + i, H(x, i, 38) < 0.4f);
                    else if (r < 0.75f) mb.Blob({ bx, by, bz }, { 0.3f + 0.4f * H(x, i, 39), 0.2f + 0.3f * H(x, i, 40), 0.3f + 0.3f * H(x, i, 41) }, Shade(CAVE_ROCK_DARK, 0.9f + 0.3f * H(x, i, 42)), 255, x * 47 + i, 3, 6);
                }
            } else {
            for (int i = 0; i < 16; ++i) {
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
            if (!cave && H(x, 42) < 0.1f) Fern(mb, { x0 + 0.5f, bh, ZB - 0.8f - 3.5f * H(x, 43) }, 0.7f + 0.6f * H(x, 44), pal.leaf[(x + 1) % 3], x * 17);
            }   // forest banks
        }

        // ---- platforms: each run of platform tiles becomes a tree branch, a treehouse ledge or a shelf fungus
        for (int y = 0; y < h; ++y)
            for (int x = c0; x < c1; ++x) {
                if (L.At(x, y) != world::Platform || L.At(x - 1, y) == world::Platform) continue;
                int xe = x;
                while (L.At(xe + 1, y) == world::Platform) ++xe;
                bool climb = false;
                for (const auto& t : L.climbs) if (x >= t.cx - 7 && x <= t.cx + 7 && y >= t.topRow && y < t.groundRow) climb = true;
                for (const auto& b : L.bridges) if (y == b.row && x >= b.x0 && x <= b.x1) climb = true;   // bridges are built below
                if (climb) continue;
                if (cave) BuildCaveLedge(mb, (float)x, (float)(xe + 1), (float)(h - y), x * 131 + y, GroundUnder, caveCrystals);
                else BuildPlatformRun(mb, tm, pal, x, xe + 1, (float)(h - y), Top(x), Top(xe), (float)(h - y - 1), x * 131 + y, platformGlows, GroundUnder);
            }
        // ---- plank bridges over the wide chasms
        for (const auto& b : L.bridges)
            if (b.x0 >= c0 && b.x0 < c1) BuildBridge(mb, (float)b.x0, (float)(b.x1 + 1), (float)(h - b.row), cave, b.x0 * 7 + b.row, platformGlows);
        // ---- climbing trees (giant trunk, zig-zag branches; rotten branches become their own models)
        for (const auto& t : L.climbs) {
            if (t.cx < c0 || t.cx >= c1) continue;
            std::vector<MB> crumb(L.crumbles.size());
            BuildClimbTree(mb, tm, pal, L, t, crumb);
            if (crumbleModels.size() < L.crumbles.size()) { crumbleModels.resize(L.crumbles.size(), Model{}); crumbleCenter.resize(L.crumbles.size(), Vector3{}); }
            for (size_t k = 0; k < L.crumbles.size(); ++k) {
                if (crumb[k].Empty()) continue;
                Model cm = LoadModelFromMesh(crumb[k].Build());
                cm.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = barkTex;
                cm.materials[0].shader = lit;
                crumbleModels[k] = cm;
                const auto& c = L.crumbles[k];
                crumbleCenter[k] = { (c.x0 + c.x1 + 1) * 0.5f, (float)(h - c.row) - 0.2f, -0.5f };
            }
        }
        // ---- decor on the strip (from the level generator)
        for (const auto& d : L.decor) {
            int col = (int)(d.x / world::TILE);
            if (col < c0 || col >= c1) continue;
            Vector3 b = W(d.x, d.y, 0);
            int seed = (int)(d.x * 3 + d.y);
            if (cave) {                                                   // trees -> great stalagmites, bushes -> crystal clusters
                if (d.kind == 0) Spike(mb, { b.x, b.y - 0.2f, -2.9f - 0.8f * H(seed, 40) }, { 0, 1, 0 }, 2.0f + 1.6f * d.scale, 0.45f + 0.25f * d.scale, Shade(CAVE_ROCK, 0.85f + 0.2f * H(seed, 44)), seed);
                else if (d.kind == 1) CrystalCluster(caveCrystals, { b.x, b.y, -1.8f - 1.2f * H(seed, 42) }, 0.6f + 0.5f * d.scale, seed, true);
                else BuildRock(mb, tm, pal, { b.x, b.y, -1.6f - 1.5f * H(seed, 43) - (d.scale > 1.5f ? 0.8f : 0.0f) }, d.scale, seed);
                continue;
            }
            if (d.kind == 0) Tree(tm, pal, { b.x, b.y, -2.9f - 0.8f * H(seed, 40) }, 3.4f + 1.8f * d.scale, seed);
            else if (d.kind == 1) BushCards(tm.leaf, pal, { b.x, b.y, H(seed, 41) < 0.35f ? 0.72f : -1.8f - 1.2f * H(seed, 42) }, d.scale, seed);
            else BuildRock(mb, tm, pal, { b.x, b.y, -1.6f - 1.5f * H(seed, 43) - (d.scale > 1.5f ? 0.8f : 0.0f) }, d.scale, seed);
        }
        // ---- the fallen adventurer (one per depth): slumped at the back of the strip, half hidden by a bush and ferns
        if (g.remainsOk && (int)(g.remains.x / world::TILE) >= c0 && (int)(g.remains.x / world::TILE) < c1) {
            Vector3 b = W(g.remains.x, g.remains.y, -1.15f);
            const int sd = (int)g.remains.x * 7 + 3;
            BuildRemains(mb, b, g.remainsFacing, sd);
            if (cave) {                                                   // half hidden behind boulders
                BuildRock(mb, tm, pal, { b.x - 0.5f * g.remainsFacing, b.y, 0.15f }, 0.6f, sd + 1);
                BuildRock(mb, tm, pal, { b.x + 0.9f * g.remainsFacing, b.y, -0.3f }, 0.45f, sd + 2);
            } else {
            BushCards(tm.leaf, pal, { b.x - 0.45f * g.remainsFacing, b.y, 0.15f }, 0.85f, sd + 1);
            BushCards(tm.leaf, pal, { b.x + 0.85f * g.remainsFacing, b.y, -0.25f }, 0.8f, sd + 2);
            if (!cave) {
                Fern(mb, { b.x + 0.2f, b.y, -0.35f }, 0.8f, pal.leaf[1], sd + 3);
                Fern(mb, { b.x - 0.9f, b.y, -0.55f }, 0.7f, pal.leaf[2], sd + 4);
            }
            }
        }
        if (cave) {                                                       // ---- cave interior: columns, stalagmites, ceiling with stalactites
            for (int i = 0; i < 26; ++i) {                                // stalagmites and great columns behind the river
                int seed = ci * 1000 + i;
                float x = c0 + H(seed, 50) * (c1 - c0), z = -15.5f - 22.0f * H(seed, 51);
                int col = std::clamp((int)x, 0, L.w - 1);
                float ceil = caveCeil.empty() ? backH[col] + 9 : caveCeil[col];
                if (H(seed, 52) < 0.25f) {                                  // column floor to ceiling
                    std::vector<Vector3> pts; std::vector<float> rad;
                    for (int k = 0; k <= 8; ++k) { float u = k / 8.0f; pts.push_back({ x + 0.3f * std::sin(u * 4 + seed), backH[col] - 1 + (ceil + 2 - backH[col] + 1) * u, z }); rad.push_back((0.7f + 0.5f * H(seed, 53)) * (0.65f + 0.6f * std::fabs(u - 0.5f) * 2)); }
                    Tube(mb, pts, rad, 9, Shade(CAVE_ROCK_DARK, 0.9f + 0.3f * H(seed, 54)), 0.0f);
                } else Spike(mb, { x, backH[col] - 0.5f, z }, { 0, 1, 0 }, 1.5f + 4.5f * H(seed, 55), 0.4f + 0.6f * H(seed, 56), Shade(CAVE_ROCK_DARK, 0.8f + 0.4f * H(seed, 57)), seed);
                if (H(seed, 58) < 0.3f && z > -26) CrystalCluster(caveCrystals, { x + 0.8f, backH[col], z + 0.5f }, 1.0f + 0.8f * H(seed, 59), seed + 7, false);
            }
            for (int x = c0; x < c1; ++x) {                                 // ceiling: rough rock overhead from the camera side to the back wall
                const float x0 = (float)x, x1 = x0 + 1;
                const float cA = caveCeil[x], cB = caveCeil[std::min(L.w - 1, x + 1)];
                const float zs[7] = { 7.0f, 2.0f, -3.0f, -9.0f, -18.0f, -30.0f, -48.0f };
                for (int k = 0; k < 6; ++k) {
                    auto Y = [&](float xx, float cc, float zz) { return cc + 0.8f * FBM(xx * 0.6f, zz * 0.3f, 71) - 0.4f + std::max(0.0f, -zz - 20) * 0.08f; };
                    Vector3 a = { x0, Y(x0, cA, zs[k]), zs[k] }, b2 = { x1, Y(x1, cB, zs[k]), zs[k] }, c = { x1, Y(x1, cB, zs[k + 1]), zs[k + 1] }, d = { x0, Y(x0, cA, zs[k + 1]), zs[k + 1] };
                    Color cc = Shade(CAVE_ROCK_DARK, 0.6f + 0.3f * FBM(x0 * 0.4f, zs[k] * 0.2f, 72));
                    mb.Quad(a, b2, c, d, cc);
                }
                for (int i = 0; i < 3; ++i)                                  // stalactites hanging from it
                    if (H(x, i, 73) < 0.55f) {
                        float z = 5.5f - 30.0f * std::pow(H(x, i, 74), 1.3f);
                        Spike(mb, { x0 + H(x, i, 75), cA + 0.3f, z }, { 0, -1, 0 }, 0.8f + 2.6f * H(x, i, 76) * H(x, i, 77), 0.18f + 0.3f * H(x, i, 78), Shade(CAVE_ROCK_DARK, 0.7f + 0.3f * H(x, i, 79)), x * 59 + i);
                    }
            }
        } else {
        // ---- background forest (kept clear of the stream)
        for (int i = 0; i < 48; ++i) {
            int seed = ci * 1000 + i;
            float x = c0 + H(seed, 50) * (c1 - c0);
            float z = ZB - 2.5f - 34.0f * std::pow(H(seed, 51), 0.9f);
            if (z < -9.6f && z > -15.6f) z -= 7.0f;
            int col = std::clamp((int)x, 0, L.w - 1);
            Tree(tm, pal, { x, backH[col], z }, 3.8f + 3.6f * H(seed, 52) + std::fabs(z) * 0.07f, seed);
        }
        for (int i = 0; i < 30; ++i) {
            int seed = ci * 1000 + 500 + i;
            float x = c0 + H(seed, 53) * (c1 - c0);
            int col = std::clamp((int)x, 0, L.w - 1);
            BushCards(tm.leaf, pal, { x, backH[col], ZB - 0.6f - 4.0f * H(seed, 54) }, 0.9f + 0.8f * H(seed, 55), seed);
        }
        }   // forest background
        // ---- foreground framing foliage (close to the camera, blurred by depth of field)
        if (cave) for (float fx = (float)c0; fx < c1; fx += 2.0f + 2.0f * H((int)(fx * 10), 60)) {   // caves: dark boulders in the foreground
            int col = std::clamp((int)fx, 0, L.w - 1), seed = (int)(fx * 100);
            float base = (L.surf[col] >= 0 ? Top(col) : backH[col] - 1.0f) - 1.9f;
            if (H(seed, 61) < 0.6f) mb.Blob({ fx, base + 0.4f, 3.4f + 1.6f * H(seed, 62) }, { 0.9f + 0.8f * H(seed, 63), 0.7f + 0.8f * H(seed, 64), 0.6f }, Shade(CAVE_ROCK_DARK, 0.45f), 255, seed, 4, 8);
        }
        else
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

    // ---- far scenery: ridge of forest silhouettes + mountains (caves: the rough back wall of the cavern)
    MB fm;
    if (cave) {
        const float wU = (float)L.w;
        for (float x = -60; x < wU + 60; x += 1.5f)
            for (float y = -12; y < 46; y += 1.5f) {
                auto Z = [&](float xx, float yy) { return -48.0f + 5.0f * FBM(xx * 0.12f, yy * 0.12f, 81) + 2.0f * FBM(xx * 0.5f, yy * 0.5f, 82); };
                Vector3 a = { x, y, Z(x, y) }, b2 = { x + 1.5f, y, Z(x + 1.5f, y) }, c = { x + 1.5f, y + 1.5f, Z(x + 1.5f, y + 1.5f) }, d = { x, y + 1.5f, Z(x, y + 1.5f) };
                float n = FBM(x * 0.2f, y * 0.2f, 83);
                Color cc = Shade(Mix(Color{ 40, 48, 64, 255 }, Color{ 30, 66, 74, 255 }, n), 0.5f + 0.4f * n);
                fm.Quad(a, b2, c, d, cc);
            }
        far = LoadModelFromMesh(fm.Build());
        built = true;
        return;
    }
    const float wUnits = (float)L.w;
    for (float x = -60; x < wUnits + 60; x += 2.2f) {
        int s = (int)(x * 10) + 7777;
        float base = 6.0f + 3.0f * std::sin(x * 0.05f);
        fm.Cone({ x + H(s, 1) * 2, base - 1, -75 - 10 * H(s, 2) }, 2.2f + H(s, 3) * 1.5f, 9 + 8 * H(s, 4), 7, pal.conifer[s % 3], 255, s);
    }
    fm.Quad({ -80, -10, -72 }, { wUnits + 80, -10, -72 }, { wUnits + 80, 7.0f, -72 }, { -80, 7.0f, -72 }, Shade(pal.conifer[2], 0.8f));
    {   // mountain range: ridged heightfield with forested foothills, rock faces and snow above the snow line
        auto Ridge = [&](float x, float z) {
            float n = 0, amp = 1, f = 0.018f, sum = 0;
            for (int o = 0; o < 4; ++o) {                   // ridged multifractal: sharp crests, eroded gullies
                float v = 1.0f - std::fabs(2.0f * VN(x * f, z * f, 91 + o) - 1.0f);
                n += v * v * amp; sum += amp; amp *= 0.5f; f *= 2.1f;
            }
            return n / sum;
        };
        auto Hgt = [&](float x, float z) {
            float band = std::clamp((-z - 120) / 25.0f, 0.0f, 1.0f) * std::clamp((235 + z) / 30.0f, 0.0f, 1.0f);   // rises from the foothills, fades at the back
            float big = 0.55f + 0.45f * VN(x * 0.007f, 3.0f, 97);
            return -6 + band * (14 + 62 * big * std::pow(Ridge(x, z), 1.6f));
        };
        const float x0 = -120, x1 = wUnits + 120, z0 = -122, z1 = -232, dx = 2.5f, dz = 3.0f;
        const int nx = (int)((x1 - x0) / dx), nz = (int)((z0 - z1) / dz);
        float hMax = 0;                                       // snow line relative to this range's real summits
        for (int j = 0; j <= nz; ++j) for (int i = 0; i <= nx; ++i) hMax = std::max(hMax, Hgt(x0 + i * dx, z0 - j * dz));
        const float snowBase = -6 + (hMax + 6) * 0.5f;
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                float xa = x0 + i * dx, xb = xa + dx, za = z0 - j * dz, zb = za - dz;
                Vector3 P[4] = { { xa, Hgt(xa, za), za }, { xb, Hgt(xb, za), za }, { xb, Hgt(xb, zb), zb }, { xa, Hgt(xa, zb), zb } };
                Color C[4];
                for (int q = 0; q < 4; ++q) {
                    float y = P[q].y, slope = std::fabs(Hgt(P[q].x + 1, P[q].z) - y) + std::fabs(Hgt(P[q].x, P[q].z - 1) - y);
                    float snowLine = snowBase + 6 * (VN(P[q].x * 0.05f, P[q].z * 0.05f, 95) - 0.5f);
                    float snow = std::clamp((y - snowLine) / 4.0f, 0.0f, 1.0f) * std::clamp(1.6f - slope * 0.06f, 0.0f, 1.0f);   // snow caps; the steepest faces stay bare rock
                    snow = std::max(snow, std::clamp((y - snowLine - (hMax - snowBase) * 0.4f) / 3.0f, 0.0f, 1.0f) * 0.95f);   // summits always white
                    float forest = std::clamp((snowBase * 0.45f - y) / 8.0f, 0.0f, 1.0f);
                    Color rock = Mix(Color{ 46, 50, 62, 255 }, Color{ 78, 74, 72, 255 }, VN(P[q].x * 0.2f, P[q].z * 0.2f + y * 0.1f, 96));
                    rock = Shade(rock, 0.85f + 0.3f * std::clamp(1.0f - slope * 0.15f, 0.0f, 1.0f));
                    Color base = Mix(rock, Color{ 30, 48, 38, 255 }, forest);
                    C[q] = Mix(base, Color{ 250, 252, 255, 255 }, snow);
                }
                auto TopCol = [&](int a, int b, int c) {      // the highest corner decides: crisp snow caps instead of washed-out grey
                    int t = P[a].y >= P[b].y && P[a].y >= P[c].y ? a : (P[b].y >= P[c].y ? b : c);
                    return Mix(C[t], Mix(Mix(C[a], C[b], 0.5f), C[c], 0.33f), 0.35f);
                };
                fm.Tri(P[0], P[2], P[1], TopCol(0, 2, 1));
                fm.Tri(P[0], P[3], P[2], TopCol(0, 3, 2));
            }
    }
    far = LoadModelFromMesh(fm.Build());
    built = true;
}

void Renderer::ApplyShader(Shader s) {
    cube.materials[0].shader = s;
    sphere.materials[0].shader = s;
    ring.materials[0].shader = s;
    if (crystalM.meshCount) crystalM.materials[0].shader = s;
    for (auto& m : pm) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : wm) if (m.meshCount) m.materials[0].shader = s;
    if (capeModel.meshCount) capeModel.materials[0].shader = s;
    for (auto& m : heroM) for (int i = 0; i < m.materialCount; ++i) m.materials[i].shader = s;
    for (Rig* r : { &wolfRig, &hawkRig }) if (r->ok) for (int i = 0; i < r->m.materialCount; ++i) r->m.materials[i].shader = s;
    for (auto& m : goblinH.m) for (int i = 0; i < m.materialCount; ++i) m.materials[i].shader = s;
    if (built) far.materials[0].shader = s;
    for (auto& m : chunks) m.materials[0].shader = s;
    for (auto& m : waterChunks) m.materials[0].shader = s;
    for (auto& m : fgChunks) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : barkChunks) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : crumbleModels) if (m.meshCount) m.materials[0].shader = s;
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
    if (heroOk && useHero) DrawHero(g);
    else DrawPlayerHD(g);
}

void Renderer::DrawWolf(const Game& g, const Enemy& e) {
    if (e.flying) { DrawBird(g, e); return; }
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
    // Whispering Forest: depth step 0 day, 1 dusk, 2 night. Crystal Caves: dark, cold crystal light, no sky.
    const Key caveKey = { { 6, 10, 18, 255 }, { 14, 24, 34, 255 }, { 120, 200, 255, 255 }, { 0.22f, 0.30f, 0.42f }, { 0.20f, 0.26f, 0.36f }, { 0.07f, 0.08f, 0.10f }, { 0.25f, -0.95f, -0.2f } };
    const Key ruinKey = { { 10, 7, 6, 255 }, { 32, 22, 16, 255 }, { 255, 170, 90, 255 }, { 0.34f, 0.24f, 0.16f }, { 0.24f, 0.19f, 0.16f }, { 0.10f, 0.07f, 0.05f }, { 0.30f, -0.92f, -0.25f } };
    region = world::Region(d);
    const int step = world::RegionStep(d);
    float t = region == 0 ? (step == 0 ? 0.0f : step == 1 ? 2.0f : 3.0f) : 3.0f;
    int k0 = std::min(2, (int)t);
    float f = t - k0;
    const Key &A = region == 1 ? caveKey : region == 2 ? ruinKey : keys[k0], &B = region == 1 ? caveKey : region == 2 ? ruinKey : keys[k0 + 1];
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
        if (region == 1) CaveLights(g);
        { int ug = region != 0 ? 1 : 0; SetShaderValue(groundSh, GetShaderLocation(groundSh, "underground"), &ug, SHADER_UNIFORM_INT); }
        if (g.remainsOk && !g.remainsFound)                   // the wisp's cold light just picks out the bones
            lights.push_back({ W(g.remains.x, g.remains.y - 26, -0.7f), 3.2f, { 0.6f, 0.8f, 1.0f }, 0.55f + 0.2f * std::sin(g.time * 1.7f) });
        lights.push_back({ W(g.campfire.x, g.campfire.y - 20, 0.2f), 7.0f, { 1.0f, 0.6f, 0.25f },
                           2.2f + 0.35f * std::sin(g.time * 17) + 0.2f * std::sin(g.time * 29) });   // flickering campfire
        Vector3 pp = W(g.pl.box.x + g.pl.box.w / 2, g.pl.box.y);
        lights.push_back({ Vector3Add(pp, { 0.3f, 0.4f, 1.2f }), 6.0f, { 1.0f, 0.75f, 0.45f }, 0.25f + 0.9f * night });
        for (const auto& b : g.bolts) {                       // flickering firelight that travels with the bolt
            float fl = 0.8f + 0.2f * std::sin(g.time * 41 + b.pos.x) + 0.12f * std::sin(g.time * 67), rs = RankS(b.shard ? 0 : b.rank);
            if (lights.size() < 12) lights.push_back({ W(b.pos.x, b.pos.y, 0.5f), 4.0f + 2.5f * rs, { 1.0f, 0.45f + 0.1f * rs, 0.12f + 0.08f * rs }, 3.4f * fl * rs });
        }
        for (const auto& e : g.enemies)
            if (e.burnT > 0 && lights.size() < 12) lights.push_back({ W(e.box.x + e.box.w / 2, e.box.y, 0.5f), 3.5f, { 1.0f, 0.45f, 0.12f }, 1.6f + 0.4f * std::sin(g.time * 30 + e.box.x) });
        for (size_t i = 0; i < g.lvl.climbs.size() && i < g.cacheOpen.size(); ++i)
            if (!g.cacheOpen[i] && lights.size() < 14) { Vector2 c{ g.lvl.climbs[i].cache.x, g.lvl.climbs[i].cache.y }; if (std::fabs(c.x / world::TILE - g.cam.x / world::TILE) < 24) lights.push_back({ W(c.x, c.y - 20, 0.6f), 4.0f, { 1.0f, 0.82f, 0.4f }, 1.8f }); }
        for (const auto& f : g.fx) {
            if (lights.size() >= 14) break;
            float k = 1.0f - f.t / f.life;
            const float rs = RankS(f.rank);
            if (f.kind == FX_EXPLODE) lights.push_back({ W(f.a.x, f.a.y, 0.6f), 5.0f + 4.0f * rs, { 1.0f, 0.55f, 0.2f }, 6.0f * k * k * (0.5f + 0.5f * rs) });
            else if (f.kind == SP_FROST) lights.push_back({ W(f.a.x, f.a.y - 20, 0.6f), 7.0f + 4.0f * rs, { 0.5f, 0.82f, 1.0f }, 4.5f * k * (0.6f + 0.4f * rs) });
            else if (f.kind == SP_LIGHTNING && !f.pts.empty()) lights.push_back({ W(f.pts.back().x, f.pts.back().y, 0.5f), 5.0f + 3.0f * rs, { 0.85f, 0.9f, 1.0f }, 3.0f * k * rs });
            else if (f.kind == FX_FIREFIELD) lights.push_back({ W(f.a.x, f.a.y - 12, 0.4f), 5.0f, { 1.0f, 0.5f, 0.15f }, (1.6f + 0.4f * std::sin(g.time * 23 + f.a.x)) * std::min(1.0f, k * 4) });
        }
        for (const auto& sc : g.scrolls)
            if (lights.size() < 14) { Color c = SPELLS[sc.spell].col; lights.push_back({ W(sc.pos.x, sc.pos.y - 10, 0.4f), 3.5f, { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f }, 1.3f }); }
        int n = 0;
        for (const auto& o : g.orbs) {
            if (n++ >= 6) break;
            lights.push_back({ W(o.pos.x, o.pos.y, 0.2f), 2.6f, o.heal ? Vector3{ 0.4f, 1.0f, 0.5f } : Vector3{ 0.75f, 0.5f, 1.0f }, 1.2f });
        }
    }
    Vector4 lp[16], lc[16];
    int nl = (int)std::min<size_t>(16, lights.size());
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
    if (region != 0) { sunScreen = { 0.78f, 0.8f }; return; }        // underground: no sky, sun or clouds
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
    if (!shadowPass) {                                       // far scenery: gentle aerial haze instead of the full gameplay fog
        float fn = 40.0f, ff = 520.0f;
        SetShaderValue(lit, locFogNear, &fn, SHADER_UNIFORM_FLOAT); SetShaderValue(lit, locFogFar, &ff, SHADER_UNIFORM_FLOAT);
    }
    Part(far, MatrixIdentity(), WHITE, shadowPass ? 0.0f : region != 0 ? 0.25f : 0.8f);    // self-light: far scenery is mostly in shade; snow should still read white
    if (!shadowPass) {
        float fn = 16.0f, ff = night > 0.5f ? 110.0f : 175.0f;
        SetShaderValue(lit, locFogNear, &fn, SHADER_UNIFORM_FLOAT); SetShaderValue(lit, locFogFar, &ff, SHADER_UNIFORM_FLOAT);
    }
    float cx = cam.target.x;
    for (size_t i = 0; i < chunks.size(); ++i)
        if (chunkX0[i] + world::CHUNK_W > cx - 45 && chunkX0[i] < cx + 45) {
            Part(chunks[i], MatrixIdentity(), WHITE);
            groundChunks[i].transform = MatrixIdentity();
            DrawModel(groundChunks[i], { 0, 0, 0 }, 1.0f, WHITE);
            if (barkChunks[i].meshCount) Part(barkChunks[i], MatrixIdentity(), WHITE);
        }
    for (size_t i = 0; i < crumbleModels.size(); ++i) {           // rotten branches: tremble when stood on, snap and fall, then regrow
        if (!crumbleModels[i].meshCount || std::fabs(crumbleCenter[i].x - cx) > 30) continue;
        float tr = i < g.crumbleT.size() ? g.crumbleT[i] : 0, gone = i < g.crumbleGone.size() ? g.crumbleGone[i] : 0;
        Vector3 c = crumbleCenter[i];
        Matrix m = MatrixIdentity();
        if (gone > 0) {
            float ft = 4.0f - gone;
            if (ft > 1.4f && gone > 0.6f) continue;                  // fallen out of sight; regrows during the last 0.6 s
            if (gone <= 0.6f) { float k = 1.0f - gone / 0.6f; m = MatrixMultiply(MatrixMultiply(MatrixTranslate(-c.x, -c.y, -c.z), MatrixScale(k, k, k)), MatrixTranslate(c.x, c.y, c.z)); }
            else m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(-c.x, -c.y, -c.z), MatrixRotateZ(ft * 1.6f * (H((int)i, 3) < 0.5f ? 1 : -1))), MatrixRotateX(ft * 0.7f)),
                                    MatrixTranslate(c.x, c.y - 4.5f * ft * ft, c.z));
        } else if (tr > 0) m = MatrixTranslate(std::sin(g.time * 70) * 0.035f * (0.3f + tr / 0.55f), -0.04f * tr / 0.55f, 0);
        Part(crumbleModels[i], m, WHITE);
    }
    rlDisableBackfaceCulling();
    for (size_t i = 0; i < leafChunks.size(); ++i)
        if (leafChunks[i].meshCount && chunkX0[i] + world::CHUNK_W > cx - 45 && chunkX0[i] < cx + 45) {
            leafChunks[i].transform = MatrixIdentity();
            DrawModel(leafChunks[i], { 0, 0, 0 }, 1.0f, WHITE);
        }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    if (!caveCrystals.empty()) DrawCaveCrystals(g);
    for (const auto& m : mushrooms) {
        if (std::fabs(m.p.x - cx) > 22) continue;
        float s = m.s;
        Part(sphere, Box({ s * 0.26f, s * 1.9f, s * 0.26f }, { m.p.x, m.p.y + s * 0.45f, m.p.z }), { 214, 226, 230, 255 }, night > 0.2f ? 0.25f * night : 0.0f);
        float em = (m.glow && night > 0.2f) ? 0.5f + 1.1f * night : 0.25f;
        Part(sphere, Box({ s * 1.5f, s * 0.7f, s * 1.5f }, { m.p.x, m.p.y + s * 0.95f, m.p.z }), m.cap, em);
        Part(sphere, Box({ s * 1.3f, s * 0.25f, s * 1.3f }, { m.p.x, m.p.y + s * 0.82f, m.p.z }), Shade(m.cap, 1.4f), em * 1.3f);
        if (!shadowPass && night > 0.2f) glows.push_back({ { m.p.x, m.p.y + s, m.p.z }, s * 2.4f, { m.cap.r, m.cap.g, m.cap.b, (unsigned char)(55 * night) } });
    }
    if (!shadowPass) {
        Color wt = region == 1 ? Color{ 40, 90, 110, 255 } : Mix(skyHor, skyTop, 0.35f);
        wt.a = 215;
        for (size_t i = 0; i < chunks.size(); ++i) {
            if (chunkX0[i] + world::CHUNK_W <= cx - 45 || chunkX0[i] >= cx + 45) continue;
            Part(waterChunks[i], MatrixIdentity(), wt, 0.95f);
            if (fgChunks[i].meshCount) Part(fgChunks[i], MatrixIdentity(), WHITE);
        }
    }
    if (!shadowPass) DrawLava(g);
    if (g.state == State::Title) return;
    for (const auto& e : g.enemies) {
        auto it = canim.find(e.uid);
        if (useHero && e.kind == 0 && it != canim.end() && it->second.cur >= 0 && (e.flying ? hawkRig.ok : wolfRig.ok)) {
            if (e.flying) DrawHawkRig(g, e, it->second); else DrawWolfRig(g, e, it->second);
        } else if (useHero && e.kind == 1 && goblinH.ok && it != canim.end() && it->second.cur >= 0) DrawGoblinRig(g, e, it->second);
        else if (useHero && e.kind == 3 && goblinH.ok && it != canim.end() && it->second.cur >= 0) DrawLizardRig(g, e, it->second);
        else if (useHero && e.kind == 2 && spiderRig.ok && it != canim.end() && it->second.cur >= 0) DrawSpiderRig(g, e, it->second);
        else DrawWolf(g, e);
    }
    if (useHero) DrawCorpses(g);
    DrawRocks(g);
    DrawPlayer(g);
    DrawArrows(g);
}

float Renderer::GroundAt(const Game& g, float x, float z) const {      // top of the walkable ground under (x, z), or far below
    if (z < ZB - 0.1f || z > ZF + 0.4f) return -100.0f;
    int col = (int)std::floor(x);
    if (col < 0 || col >= g.lvl.w || g.lvl.surf[col] < 0) return -100.0f;
    return (float)(levelRows - g.lvl.surf[col]);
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
        if (g.remainsOk) {                                    // the satchel by the outstretched hand: glints until searched, then lies open
            const float d = g.remainsFacing;
            Vector3 b = W(g.remains.x, g.remains.y, -1.15f);
            Vector3 sat = { b.x + d * 0.1f, b.y + 0.07f, b.z + 0.72f };
            if (!g.remainsFound) {
                // a faint will-o'-the-wisp lingers over the bones: drifts slowly, breathes in and out, sheds a few motes
                float t = g.time * 0.6f;
                Vector3 wisp = { b.x + 0.35f * std::sin(t) + 0.12f * std::sin(t * 2.7f), b.y + 0.85f + 0.18f * std::sin(t * 1.3f), b.z + 0.25f + 0.2f * std::cos(t * 0.8f) };
                float breathe = 0.55f + 0.45f * std::sin(g.time * 1.7f);
                glows.push_back({ wisp, 0.16f + 0.06f * breathe, { 190, 230, 255, (unsigned char)(70 + 60 * breathe) } });
                glows.push_back({ wisp, 0.5f, { 120, 180, 255, (unsigned char)(14 + 12 * breathe) } });
                if (!shadowPass && FR(0, 1) < frameDt * 3) SpawnFlame(Vector3Add(wisp, { FR(-0.1f, 0.1f), FR(-0.05f, 0.05f), FR(-0.1f, 0.1f) }), { FR(-0.1f, 0.1f), FR(-0.15f, 0.05f), 0 }, FR(1.2f, 1.8f), 0.035f, 7, { 200, 235, 255, 255 });
                Part(sphere, Box({ 0.24f, 0.15f, 0.17f }, sat), { 104, 70, 40, 255 });
                Part(sphere, Box({ 0.2f, 0.05f, 0.15f }, { sat.x, sat.y + 0.07f, sat.z }), { 86, 56, 32, 255 });          // flap
                Part(sphere, Box({ 0.035f, 0.035f, 0.02f }, { sat.x, sat.y + 0.04f, sat.z + 0.085f }), { 200, 170, 80, 255 }, 0.4f);   // brass buckle
                float tw = std::pow(std::max(0.0f, std::sin(g.time * 2.3f)), 10.0f);
                glows.push_back({ { sat.x, sat.y + 0.12f, sat.z }, 0.25f + 0.25f * tw, { 255, 214, 120, (unsigned char)(40 + 120 * tw) } });
                if (!shadowPass && FR(0, 1) < frameDt * 2) SpawnFlame({ sat.x + FR(-0.15f, 0.15f), sat.y + 0.1f, sat.z }, { 0, FR(0.2f, 0.4f), 0 }, FR(0.8f, 1.2f), 0.04f, 7, { 255, 220, 140, 255 });
            } else {
                Part(sphere, Box({ 0.26f, 0.06f, 0.2f }, { sat.x, sat.y - 0.04f, sat.z }), { 90, 60, 34, 255 });             // emptied, flattened
                Part(sphere, Box({ 0.18f, 0.03f, 0.12f }, { sat.x + d * 0.18f, sat.y - 0.05f, sat.z + 0.1f }), { 80, 52, 30, 255 });   // flap thrown open
            }
        }
        {   // campfire at the start of the depth (rest & save): stone ring, crossed logs, flames, smoke and embers
            Vector3 cf = W(g.campfire.x, g.campfire.y, -0.35f);
            for (int i = 0; i < 9; ++i) {
                float a = i * 6.2832f / 9;
                Part(sphere, Box({ 0.17f + 0.04f * H(i, 71), 0.12f, 0.15f }, { cf.x + std::cos(a) * 0.38f, cf.y + 0.04f, cf.z + std::sin(a) * 0.3f }), { 118, 112, 104, 255 });
            }
            for (int i = 0; i < 4; ++i) {
                float a = i * 0.785f + 0.3f;
                Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.62f, 0.08f, 0.08f), MatrixRotateZ(0.32f)), MatrixRotateY(a)), MatrixTranslate(cf.x, cf.y + 0.1f, cf.z));
                Part(cube, m, { 92, 60, 36, 255 });
            }
            Part(sphere, Box({ 0.3f, 0.06f, 0.24f }, { cf.x, cf.y + 0.05f, cf.z }), { 255, 120, 40, 255 }, 1.8f);    // glowing embers bed
            const float fdt = std::min(frameDt, 1.0f / 30);
            for (int i = 0, n = 1 + (int)(fdt * 60); i < n; ++i)
                SpawnFlame({ cf.x + FR(-0.15f, 0.15f), cf.y + 0.12f, cf.z + FR(-0.1f, 0.1f) }, { FR(-0.1f, 0.1f), FR(0.7f, 1.3f), FR(-0.05f, 0.05f) }, FR(0.35f, 0.6f), FR(0.25f, 0.42f), 0);
            if (FR(0, 1) < fdt * 6) SpawnFlame({ cf.x, cf.y + 0.7f, cf.z }, { FR(-0.1f, 0.1f), FR(0.4f, 0.7f), 0 }, FR(1.6f, 2.4f), FR(0.3f, 0.5f), 1);
            if (FR(0, 1) < fdt * 8) SpawnFlame({ cf.x + FR(-0.2f, 0.2f), cf.y + 0.3f, cf.z }, { FR(-0.3f, 0.3f), FR(1.0f, 1.8f), FR(-0.1f, 0.1f) }, FR(0.8f, 1.4f), 0.04f, 3);
            glows.push_back({ Vector3Add(cf, { 0, 0.45f, 0 }), 1.3f, { 255, 150, 60, (unsigned char)(60 + 20 * std::sin(g.time * 13)) } });
        }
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
        // ---------------- magic
        auto Seg = [&](Vector3 a, Vector3 b2, float th, Color c, float em) {
            Vector3 d = Vector3Subtract(b2, a);
            float len = Vector3Length(d);
            if (len < 1e-4f) return;
            Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 1, 0, 0 }, Vector3Scale(d, 1 / len)));
            Part(cube, MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(len, th, th), MatrixTranslate(len / 2, 0, 0)), rot), MatrixTranslate(a.x, a.y, a.z)), c, em);
        };
        // fire particles: spawn from bolts, explosions, burning wolves and the casting hand, then simulate
        const float fdt = std::min(frameDt, 1.0f / 30);
        auto Cap = [&](Vector3 a, Vector3 b2, float th, Color c, float em) {     // rounded capsule-like segment (stretched sphere)
            Vector3 d = Vector3Subtract(b2, a);
            float len = Vector3Length(d);
            if (len < 1e-4f) return;
            Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 1, 0, 0 }, Vector3Scale(d, 1 / len)));
            Vector3 m = Vector3Lerp(a, b2, 0.5f);
            Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(len * 1.7f + th, th * 2, th * 2), rot), MatrixTranslate(m.x, m.y, m.z)), c, em);   // overlapping: reads as one smooth root
        };
        for (const auto& b : g.bolts) {                       // rank 1: a small ember-orange bolt .. rank 5: a white-hot comet with a long trail
            Vector3 p = W(b.pos.x, b.pos.y, 0.25f);
            const float rs = RankS(b.shard ? 0 : b.rank), rk = b.shard ? 0.0f : (b.rank - 1) / 4.0f;
            float dir = b.vel.x < 0 ? -1.0f : 1.0f;
            const float travel = std::fabs(b.vel.x) / world::TILE * fdt;      // fill the whole distance moved this frame
            int n = (int)((3 + travel * 26) * rs);
            for (int i = 0; i < n; ++i) {
                float back = FR(0, travel + 0.1f);
                SpawnFlame({ p.x - dir * back + FR(-0.05f, 0.05f), p.y + FR(-0.06f, 0.06f), p.z + FR(-0.06f, 0.06f) },
                           { -dir * FR(0.8f, 2.0f) * (0.7f + 0.5f * rk), FR(0.2f, 0.9f), FR(-0.25f, 0.25f) }, FR(0.16f, 0.34f) * (0.7f + 0.8f * rk), FR(0.38f, 0.62f) * rs, 0);
            }
            if (FR(0, 1) < fdt * 22 * rs) SpawnFlame({ p.x - dir * 0.2f, p.y + 0.05f, p.z }, { -dir * 0.4f, FR(0.5f, 0.9f), FR(-0.1f, 0.1f) }, FR(0.7f, 1.1f), FR(0.25f, 0.4f) * rs, 1);
            if (FR(0, 1) < fdt * 30 * rs) SpawnFlame(p, { -dir * FR(1, 3), FR(0.5f, 2.0f), FR(-1, 1) }, FR(0.3f, 0.6f), 0.06f, 2);
            Color heart = Mix(Color{ 255, 190, 110, 255 }, Color{ 250, 250, 255, 255 }, rk);   // hotter = whiter
            Part(sphere, Box({ 0.17f * rs, 0.17f * rs, 0.17f * rs }, p), heart, 2.5f + 1.5f * rk);
            glows.push_back({ p, 1.1f * rs, { 255, (unsigned char)(90 + 40 * rk), (unsigned char)(25 + 30 * rk), (unsigned char)(60 + 40 * rk) } });
            glows.push_back({ p, 0.45f * rs, { 255, 230, 160, 150 } });
            if (rk >= 0.99f) glows.push_back({ p, 0.3f, { 200, 220, 255, 170 } });               // rank 5: a blue-white core
        }
        for (const auto& e : g.enemies) {                     // rank-5 status effects: crackling stun, bleeding thorns
            if (!e.alive) continue;
            Vector3 ec = W(e.box.x + e.box.w / 2, e.box.y + e.box.h * 0.4f, 0.3f);
            if (e.stunT > 0) {
                if (FR(0, 1) < fdt * 30) SpawnFlame(Vector3Add(ec, { FR(-0.3f, 0.3f), FR(-0.2f, 0.3f), FR(-0.2f, 0.2f) }), { FR(-1.5f, 1.5f), FR(0, 2.0f), FR(-1, 1) }, FR(0.15f, 0.3f), 0.04f, 2, { 220, 235, 255, 255 });
                glows.push_back({ ec, 0.4f, { 200, 220, 255, (unsigned char)(25 + 20 * std::sin(g.time * 40)) } });
            }
            if (e.bleedT > 0 && FR(0, 1) < fdt * 8) SpawnFlame(ec, { FR(-0.5f, 0.5f), FR(0.2f, 0.8f), FR(-0.3f, 0.3f) }, FR(0.5f, 0.8f), 0.04f, 6, { 150, 20, 20, 255 });
        }
        for (const auto& f : g.fx)
            if (f.id > lastFxId) {
                if (f.kind == FX_EXPLODE) {                           // explosion: fireball, sparks, rolling smoke (scaled by rank)
                    Vector3 p = W(f.a.x, f.a.y, 0.3f);
                    const float rs = RankS(f.rank);
                    auto N = [&](int base) { return std::max(1, (int)(base * rs)); };
                    for (int i = 0; i < N(22); ++i) {
                        Vector3 d = Vector3Normalize({ FR(-1, 1), FR(-0.6f, 1), FR(-1, 1) });
                        float sp = FR(1.5f, 4.5f) * rs;
                        SpawnFlame(Vector3Add(p, Vector3Scale(d, 0.15f)), Vector3Scale(d, sp), FR(0.3f, 0.6f) * (0.6f + 0.4f * rs), FR(0.35f, 0.65f) * rs, 0);
                    }
                    if (f.rank >= 4)                                  // rising mushroom column
                        for (int i = 0; i < 10 * (f.rank - 3); ++i) SpawnFlame(Vector3Add(p, { FR(-0.2f, 0.2f), FR(0, 0.3f), FR(-0.2f, 0.2f) }), { FR(-0.4f, 0.4f), FR(2.5f, 4.0f), FR(-0.2f, 0.2f) }, FR(0.5f, 0.8f), FR(0.5f, 0.8f), 0);
                    for (int i = 0; i < N(26); ++i) SpawnFlame(p, { FR(-5, 5) * rs, FR(1, 6) * rs, FR(-3, 3) }, FR(0.4f, 0.9f), FR(0.05f, 0.08f), 2);
                    for (int i = 0; i < N(14); ++i) SpawnFlame(Vector3Add(p, { FR(-0.3f, 0.3f), FR(0, 0.3f), FR(-0.3f, 0.3f) }), { FR(-0.6f, 0.6f), FR(0.6f, 1.4f) * rs, FR(-0.4f, 0.4f) }, FR(1.0f, 1.7f), FR(0.5f, 0.8f) * rs, 1);
                    for (int i = 0; i < N(10); ++i) SpawnFlame(Vector3Add(p, { FR(-0.4f, 0.4f), FR(0.1f, 0.5f), FR(-0.3f, 0.3f) }), { FR(-0.3f, 0.3f), FR(0.25f, 0.6f), FR(-0.2f, 0.2f) }, FR(2.6f, 4.0f), FR(0.7f, 1.1f) * rs, 1);   // lingering smoke
                    for (int i = 0; i < N(22); ++i) SpawnFlame(p, { FR(-3.5f, 3.5f) * rs, FR(1.5f, 5.0f) * rs, FR(-2, 2) }, FR(1.4f, 2.6f), FR(0.05f, 0.09f), 3);                         // bouncing embers
                    float gy = GroundAt(g, p.x, 0.0f);
                    bool nearGround = gy > -50 && p.y - gy < 1.6f;
                    for (int i = 0; i < N(16); ++i) {                                  // debris: dirt clods, grass, bark
                        Color dc = i % 3 == 0 ? Color{ 96, 132, 52, 255 } : i % 3 == 1 ? Color{ 92, 66, 44, 255 } : Color{ 120, 96, 70, 255 };
                        SpawnFlame(Vector3Add(p, { FR(-0.2f, 0.2f), FR(-0.1f, 0.2f), FR(-0.2f, 0.2f) }), { FR(-3.5f, 3.5f), FR(2.0f, 6.0f), FR(-2.0f, 2.0f) }, FR(1.6f, 2.6f), FR(0.05f, 0.12f), 4, dc);
                    }
                    if (nearGround && f.rank > 0) {
                        for (int i = 0; i < N(18); ++i) {                              // dust ring along the ground
                            float a = 6.2832f * i / 18;
                            SpawnFlame({ p.x + std::cos(a) * 0.3f, gy + 0.15f, p.z + std::sin(a) * 0.3f }, { std::cos(a) * FR(2.5f, 3.5f), 0.25f, std::sin(a) * FR(1.5f, 2.5f) }, FR(0.7f, 1.1f), FR(0.35f, 0.5f), 5, { 150, 128, 100, 255 });
                        }
                        scorches.push_back({ { p.x, gy + 0.012f, std::clamp(p.z, ZB + 0.6f, ZF - 0.2f) }, FR(0.8f, 1.1f) * (0.5f + 0.5f * rs), 0 });
                        if (scorches.size() > 24) scorches.erase(scorches.begin());
                    }
                    heat.push_back({ p, rs, 0 });
                }
                if (f.kind == FX_FIREFIELD) {                         // burning ground: a wide scorch under the flames
                    Vector3 q = W(f.a.x, f.a.y, -0.5f);
                    float gy = GroundAt(g, q.x, q.z);
                    if (gy > -50) { scorches.push_back({ { q.x, gy + 0.013f, q.z }, f.b.x / world::TILE * 1.3f, 0 }); if (scorches.size() > 24) scorches.erase(scorches.begin()); }
                }
                if (f.kind == FX_ICEFIELD) {                          // frozen ground: wide frost decals
                    Vector3 c = W(f.a.x, f.a.y, 0);
                    float R = f.b.x / world::TILE;
                    for (int i = 0; i < 10; ++i) frosts.push_back({ { c.x + FR(-R, R) * 0.9f, 0, std::clamp(c.z + FR(-1.4f, 0.6f), ZB + 0.3f, ZF - 0.1f) }, FR(0.7f, 1.1f), -2.5f });
                    for (auto& fr : frosts) if (fr.p.y == 0) { float gy = GroundAt(g, fr.p.x, fr.p.z); fr.p.y = gy > -50 ? gy + 0.016f : -999; }
                    frosts.erase(std::remove_if(frosts.begin(), frosts.end(), [](const Scorch& fr) { return fr.p.y < -500; }), frosts.end());
                }
                if (f.kind == SP_FROST) {                             // ice crystals erupt in a ring, cold shockwave, frost on the ground, blizzard
                    Vector3 c = W(f.a.x, f.a.y, 0);
                    float R = f.b.x / world::TILE;
                    const float rs = RankS(f.rank), hs = f.rank >= 6 ? 0.6f : 0.55f + 0.1f * (f.rank - 1);   // crystal height: short at rank 1, tall at rank 5
                    const int nc = f.rank >= 6 ? 22 : 10 + 4 * f.rank;
                    for (int i = 0; i < nc; ++i) {
                        float a = 6.2832f * i / nc + FR(-0.1f, 0.1f), rad = R * (0.45f + 0.55f * std::sqrt(FR(0, 1)));
                        float x = c.x + std::cos(a) * rad, z = std::clamp(c.z + std::sin(a) * rad * 0.55f, ZB + 0.3f, ZF - 0.05f);
                        float gy = GroundAt(g, x, z);
                        if (gy < -50 || std::fabs(gy - c.y) > 1.5f) continue;
                        float big = rad / R;
                        crystals.push_back({ { x, gy - 0.05f, z }, (0.35f + 0.75f * big) * FR(0.7f, 1.2f) * hs, FR(0.07f, 0.15f) * (0.7f + big * 0.5f) * (0.7f + 0.3f * rs),
                                             std::sin(a) * FR(0.2f, 0.5f), -std::cos(a) * FR(0.3f, 0.6f), FR(0, 6.28f), FR(-0.05f, 0.04f), FR(1.1f, 1.6f) });
                    }
                    for (int i = 0; i < (f.rank >= 6 ? 0 : f.rank); ++i)   // tall spikes close around the caster: one per rank
                        crystals.push_back({ { c.x + FR(-0.7f, 0.7f), c.y - 0.05f, std::clamp(c.z + FR(-0.6f, -0.2f), ZB + 0.3f, ZF) }, FR(0.6f, 1.0f), FR(0.1f, 0.16f), FR(-0.3f, 0.3f), FR(-0.3f, 0.3f), FR(0, 6.28f), FR(-0.08f, 0.0f), FR(1.2f, 1.6f) });
                    const int nm = (int)(36 * rs);
                    for (int i = 0; i < nm; ++i) {                    // rolling cold mist shockwave
                        float a = 6.2832f * i / nm;
                        SpawnFlame({ c.x + std::cos(a) * 0.3f, c.y + FR(0.05f, 0.3f), c.z + std::sin(a) * 0.2f }, { std::cos(a) * FR(4.5f, 6.5f), FR(0.1f, 0.5f), std::sin(a) * FR(2.0f, 3.0f) },
                                   FR(0.6f, 0.95f), FR(0.3f, 0.5f), 5, { 180, 210, 245, 255 });
                    }
                    for (int i = 0; i < (int)(36 * rs); ++i)          // glittering ice dust
                        SpawnFlame({ c.x + FR(-R, R), c.y + FR(0.1f, 1.2f), c.z + FR(-1.2f, 0.6f) }, { FR(-0.6f, 0.6f), FR(0.4f, 1.4f), FR(-0.3f, 0.3f) }, FR(0.8f, 1.6f), FR(0.05f, 0.09f), 7, { 210, 240, 255, 255 });
                    for (int i = 0; i < (int)(14 * rs); ++i)          // frost spreading over the grass
                        frosts.push_back({ { c.x + FR(-R, R) * 0.9f, 0, std::clamp(c.z + FR(-1.4f, 0.6f), ZB + 0.3f, ZF - 0.1f) }, FR(0.5f, 0.9f), 0 });
                    for (auto& fr : frosts) if (fr.age == 0 && fr.p.y == 0) { float gy = GroundAt(g, fr.p.x, fr.p.z); fr.p.y = gy > -50 ? gy + 0.015f : -999; }
                    frosts.erase(std::remove_if(frosts.begin(), frosts.end(), [](const Scorch& fr) { return fr.p.y < -500; }), frosts.end());
                    if (f.rank >= 2) novas.push_back({ c, R, f.rank >= 6 ? 0.0f : 3.5f - 0.7f * (f.rank - 1) * 0.9f });   // blizzard from rank 2; longer with rank (age head start)
                    frostFlash = std::max(frostFlash, 0.35f + 0.1f * std::min(f.rank, 5));
                }
                if (f.kind == SP_ROOT) {                              // the ground tears open: dirt, dust, green motes
                    for (int i = 0; i < (int)(18 * RankS(f.rank)); ++i) {
                        float x = f.a.x + (f.b.x - f.a.x) * FR(0, 1);
                        Vector3 q = W(x, f.a.y, FR(-0.8f, 0.6f));
                        SpawnFlame(q, { FR(-1.2f, 1.2f), FR(1.5f, 4.0f), FR(-0.8f, 0.8f) }, FR(1.2f, 2.0f), FR(0.05f, 0.11f), 4, i % 3 ? Color{ 92, 66, 44, 255 } : Color{ 96, 132, 52, 255 });
                        if (i % 2) SpawnFlame(q, { FR(-0.6f, 0.6f), FR(0.2f, 0.6f), FR(-0.3f, 0.3f) }, FR(0.7f, 1.2f), FR(0.3f, 0.5f), 5, { 120, 100, 72, 255 });
                        SpawnFlame(Vector3Add(q, { 0, 0.2f, 0 }), { FR(-0.2f, 0.2f), FR(0.4f, 1.0f), FR(-0.2f, 0.2f) }, FR(1.0f, 1.8f), FR(0.06f, 0.1f), 7, { 150, 240, 110, 255 });
                    }
                    for (int i = 0; i < 4; ++i)                       // torn earth along the line
                        scorches.push_back({ W(f.a.x + (f.b.x - f.a.x) * (i + 0.5f) / 4, f.a.y, FR(-0.6f, 0.2f)), FR(0.5f, 0.7f), 18.0f });
                }
                lastFxId = std::max(lastFxId, f.id);
            }
        for (const auto& ev : g.events) {                     // gameplay events -> hit tufts, death dust, landing and roll dust, wood chips
            if (ev.id <= lastEventId) continue;
            lastEventId = ev.id;
            Vector3 p = W(ev.pos.x, ev.pos.y, 0.1f);
            float d = ev.dir >= 0 ? 1.0f : -1.0f;
            Color fur = ev.col.a ? ev.col : Color{ 128, 116, 104, 255 };
            switch (ev.type) {
            case EV_HIT: case EV_CRIT: {
                bool crit = ev.type == EV_CRIT;
                for (int i = 0; i < (crit ? 12 : 7); ++i)       // fur tufts
                    SpawnFlame(Vector3Add(p, { FR(-0.15f, 0.15f), FR(-0.1f, 0.15f), FR(-0.15f, 0.15f) }), { d * FR(0.8f, 2.8f), FR(0.8f, 2.6f), FR(-1, 1) }, FR(0.6f, 1.1f), FR(0.06f, 0.1f), 6, Shade(fur, FR(0.8f, 1.2f)));
                for (int i = 0; i < (crit ? 5 : 2); ++i)        // a few dark droplets
                    SpawnFlame(p, { d * FR(1, 3), FR(1, 2.5f), FR(-0.8f, 0.8f) }, FR(0.6f, 1.0f), FR(0.035f, 0.05f), 6, { 110, 14, 16, 255 });
                for (int i = 0; i < (crit ? 14 : 4); ++i)       // blade sparks
                    SpawnFlame(p, { d * FR(1.5f, 5.0f), FR(0.5f, 3.5f), FR(-1.5f, 1.5f) }, FR(0.15f, 0.35f), FR(0.03f, 0.05f), 2);
                if (crit) glows.push_back({ p, 0.8f, { 255, 230, 160, 140 } });
                break;
            }
            case EV_DEATH: {
                float sc = std::max(1.0f, ev.dir);
                for (int i = 0; i < 34; ++i)                    // the body dissolves into motes that drift up
                    SpawnFlame(Vector3Add(p, { FR(-0.5f, 0.5f) * sc, FR(-0.3f, 0.2f) * sc, FR(-0.25f, 0.25f) }), { FR(-0.3f, 0.3f), FR(0.3f, 1.1f), FR(-0.2f, 0.2f) }, FR(1.0f, 2.2f), FR(0.07f, 0.13f), 7,
                               i % 4 == 0 ? Color{ 255, 240, 210, 255 } : Shade(fur, 1.3f));
                for (int i = 0; i < 8; ++i)
                    SpawnFlame({ p.x + FR(-0.5f, 0.5f), p.y - 0.25f, p.z + FR(-0.3f, 0.3f) }, { FR(-1, 1), FR(0.1f, 0.4f), FR(-0.5f, 0.5f) }, FR(0.8f, 1.3f), FR(0.3f, 0.5f), 5, { 140, 126, 108, 255 });
                break;
            }
            case EV_LAND: case EV_JUMP: case EV_ROLL: {
                int n = ev.type == EV_LAND ? (int)std::clamp(ev.dir / 70.0f, 4.0f, 14.0f) : ev.type == EV_ROLL ? 7 : 3;
                for (int i = 0; i < n; ++i) {
                    float sx = ev.type == EV_ROLL ? -d * FR(0.6f, 1.8f) : (i % 2 ? 1.0f : -1.0f) * FR(0.8f, 2.2f);
                    SpawnFlame({ p.x + FR(-0.15f, 0.15f), p.y + 0.06f, p.z + FR(-0.2f, 0.2f) }, { sx, FR(0.15f, 0.5f), FR(-0.6f, 0.6f) }, FR(0.5f, 0.9f), FR(0.2f, 0.34f), 5, { 156, 136, 104, 255 });
                }
                if (ev.type == EV_LAND)
                    for (int i = 0; i < 4; ++i) SpawnFlame(p, { FR(-1.5f, 1.5f), FR(1.0f, 2.2f), FR(-0.8f, 0.8f) }, FR(0.8f, 1.2f), FR(0.03f, 0.05f), 4, { 96, 134, 54, 255 });   // grass bits
                break;
            }
            case EV_BREAK:
                for (int i = 0; i < 9; ++i)
                    SpawnFlame(Vector3Add(p, { FR(-0.4f, 0.4f), 0, FR(-0.3f, 0.3f) }), { FR(-1.5f, 1.5f), FR(0.5f, 2.5f), FR(-0.8f, 0.8f) }, FR(1.5f, 2.2f), FR(0.05f, 0.12f), 4, i % 2 ? Color{ 92, 78, 66, 255 } : Color{ 130, 104, 76, 255 });
                for (int i = 0; i < 3; ++i) SpawnFlame(p, { FR(-0.5f, 0.5f), FR(0.1f, 0.4f), 0 }, FR(0.8f, 1.2f), 0.35f, 5, { 120, 100, 80, 255 });
                break;
            }
        }
        if (g.pl.exhaustT > 0 && FR(0, 1) < fdt * 5)          // panting breath
            SpawnFlame(W(g.pl.box.x + g.pl.box.w / 2 + g.pl.facing * 9.0f, g.pl.box.y + 8, 0.3f), { g.pl.facing * FR(0.3f, 0.6f), FR(0.1f, 0.3f), 0 }, FR(0.6f, 0.9f), FR(0.08f, 0.12f), 5, { 235, 240, 245, 255 });
        if (g.pl.sprinting && g.pl.onGround && FR(0, 1) < fdt * 25)   // kicked-up dust while sprinting
            SpawnFlame(W(g.pl.box.x + g.pl.box.w / 2 - g.pl.facing * 8.0f, g.pl.box.y + g.pl.box.h, FR(-0.2f, 0.2f)), { -g.pl.facing * FR(0.8f, 1.6f), FR(0.2f, 0.6f), FR(-0.3f, 0.3f) }, FR(0.4f, 0.7f), FR(0.18f, 0.3f), 5, { 160, 140, 108, 255 });
        {                                                     // footstep dust while running
            float ph = runPhase / PI;
            if (g.pl.onGround && std::fabs(g.pl.vel.x) > 80 && std::floor(ph) != std::floor(lastStepPhase)) {
                Vector3 f = W(g.pl.box.x + g.pl.box.w / 2 - g.pl.facing * 4.0f, g.pl.box.y + g.pl.box.h, 0.05f);
                for (int i = 0; i < 2; ++i)
                    SpawnFlame({ f.x + FR(-0.1f, 0.1f), f.y + 0.05f, f.z + FR(-0.1f, 0.1f) }, { -g.pl.facing * FR(0.3f, 0.8f), FR(0.1f, 0.35f), FR(-0.3f, 0.3f) }, FR(0.45f, 0.7f), FR(0.14f, 0.22f), 5, { 160, 140, 108, 255 });
            }
            lastStepPhase = ph;
        }
        for (const auto& e : g.enemies)
            if (e.burnT > 0) {
                int n = 1 + (int)(fdt * 120);
                for (int i = 0; i < n; ++i)
                    SpawnFlame(W(e.box.x + FR(0.1f, 0.9f) * e.box.w, e.box.y + FR(0.2f, 0.7f) * e.box.h, FR(-0.25f, 0.25f)), { FR(-0.2f, 0.2f), FR(1.0f, 1.8f), FR(-0.1f, 0.1f) },
                               FR(0.22f, 0.4f), FR(0.26f, 0.42f), 0);
                if (FR(0, 1) < fdt * 6) SpawnFlame(W(e.box.x + e.box.w / 2, e.box.y, 0), { FR(-0.2f, 0.2f), FR(0.6f, 1.0f), 0 }, FR(1.0f, 1.5f), 0.3f, 1);
            }
        if (g.pl.castT > 0 && g.pl.castSpell == SP_FIRE)
            for (int i = 0; i < 2; ++i)
                SpawnFlame(W(g.pl.box.x + g.pl.box.w / 2 + g.pl.facing * 16.0f, g.pl.box.y + 14, 0.3f), { FR(-0.3f, 0.3f), FR(0.6f, 1.2f), FR(-0.2f, 0.2f) }, FR(0.15f, 0.3f), FR(0.2f, 0.3f), 0);
        const float wnd = Wind(g.time);
        for (auto& q : fire) {
            q.age += fdt;
            float prevY = q.p.y;
            q.p = Vector3Add(q.p, Vector3Scale(q.v, fdt));
            q.rot += q.spin * fdt;
            switch (q.type) {
            case 0: q.v = Vector3Scale(q.v, 1.0f - 3.5f * fdt); q.v.y += 2.2f * fdt; break;                    // flame: drag + buoyancy
            case 1: q.v = Vector3Scale(q.v, 1.0f - 1.2f * fdt); q.v.y += 0.5f * fdt; q.v.x += wnd * 0.35f * fdt; break;   // smoke drifts with the wind
            case 2: q.v.y -= 7.0f * fdt; break;
            case 5: q.v = Vector3Scale(q.v, 1.0f - 2.6f * fdt); q.v.y += 0.12f * fdt; q.v.x += wnd * 0.4f * fdt; break;
            case 7: q.v = Vector3Scale(q.v, 1.0f - 0.8f * fdt); q.v.y += 0.25f * fdt; q.v.x += wnd * 0.25f * fdt; break;
            case 8: q.v.x += (std::sin(q.age * 2.7f + q.rot) * 0.5f + wnd * 0.3f - q.v.x) * fdt * 2; { float gy = GroundAt(g, q.p.x, q.p.z); if (q.p.y < gy + 0.02f) { q.p.y = gy + 0.02f; q.v = { 0, 0, 0 }; } } break;   // snowflake: sways, settles
            default: {                                                                                           // 3 ember, 4 debris, 6 droplet: fall and hit the ground
                q.v.y -= (q.type == 3 ? 4.0f : q.type == 6 ? 7.0f : 9.8f) * fdt;
                if (q.type != 4) q.v = Vector3Scale(q.v, 1.0f - 0.6f * fdt);
                float gy = GroundAt(g, q.p.x, q.p.z);
                if (q.p.y < gy && prevY >= gy - 0.05f) {
                    q.p.y = gy + 0.005f;
                    if (q.type == 6) { q.v = { 0, 0, 0 }; q.spin = 0; }                                         // droplets and fur settle
                    else { q.v.y = -q.v.y * (q.type == 3 ? 0.45f : 0.3f); q.v.x *= 0.6f; q.v.z *= 0.6f; q.spin *= 0.6f; }
                }
            }
            }
        }
        fire.erase(std::remove_if(fire.begin(), fire.end(), [](const FireP& q) { return q.age >= q.life; }), fire.end());
        if (fire.size() > 4000) fire.erase(fire.begin(), fire.begin() + (fire.size() - 4000));
        for (const auto& q : fire)                                 // debris chunks are real lit geometry
            if (q.type == 4) {
                float fade = std::min(1.0f, (q.life - q.age) * 3);
                Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(q.size * fade, q.size * 0.7f * fade, q.size * fade), MatrixRotateXYZ({ q.rot, q.rot * 0.7f, q.rot * 1.3f })), MatrixTranslate(q.p.x, q.p.y, q.p.z));
                Part(cube, m, q.c);
            }
        for (auto& h2 : heat) h2.age += fdt;
        heat.erase(std::remove_if(heat.begin(), heat.end(), [](const Scorch& h2) { return h2.age > 1.1f; }), heat.end());
        for (auto& sc : scorches) sc.age += fdt;
        scorches.erase(std::remove_if(scorches.begin(), scorches.end(), [](const Scorch& sc) { return sc.age > 30; }), scorches.end());
        for (const auto& f : g.fx) {
            float k = std::clamp(f.t / f.life, 0.0f, 1.0f), fade = 1 - k;
            const float rs = RankS(f.rank);
            if (f.kind == FX_EXPLODE) {                       // fire explosion
                Vector3 p = W(f.a.x, f.a.y, 0.3f);
                glows.push_back({ p, 2.4f * (0.4f + k) * rs, { 255, 130, 40, (unsigned char)(120 * fade * fade) } });
                float sr = (0.3f + 2.6f * std::sqrt(k)) * rs;                        // shockwave ring
                Part(ring, MatrixMultiply(MatrixMultiply(MatrixScale(sr, sr * 0.45f, 0.3f), MatrixRotateX(PI / 2)), MatrixTranslate(p.x, p.y - 0.1f, p.z)), { 255, 220, 170, (unsigned char)(150 * fade) }, 1.6f * fade);
                if (k < 0.2f) glows.push_back({ p, 0.8f, { 255, 200, 130, (unsigned char)(110 * (1 - k * 5)) } });
            } else if (f.kind == FX_FIREFIELD) {               // burning ground: low flames dancing along the patch, dying out at the end
                Vector3 c = W(f.a.x, f.a.y, -0.3f);
                float hw = f.b.x / world::TILE, life = std::min(1.0f, (f.life - f.t) * 1.5f);
                for (int i = 0, n = (int)(fdt * 70 * life) + 1; i < n; ++i) {
                    float x = c.x + FR(-hw, hw), z = c.z + FR(-0.9f, 0.7f), gy = GroundAt(g, x, z);
                    if (gy < -50) continue;
                    SpawnFlame({ x, gy + 0.05f, z }, { FR(-0.1f, 0.1f), FR(0.6f, 1.2f), 0 }, FR(0.3f, 0.55f), FR(0.18f, 0.34f) * life, 0);
                }
                if (FR(0, 1) < fdt * 10) SpawnFlame({ c.x + FR(-hw, hw), c.y + 0.4f, c.z }, { 0, FR(0.4f, 0.7f), 0 }, FR(1.5f, 2.2f), FR(0.3f, 0.5f), 1);
                glows.push_back({ Vector3Add(c, { 0, 0.25f, 0 }), hw * 1.2f, { 255, 120, 40, (unsigned char)(45 * life) } });
            } else if (f.kind == FX_ICEFIELD) {               // frozen ground: pale glow, glittering ice
                Vector3 c = W(f.a.x, f.a.y, -0.3f);
                float R = f.b.x / world::TILE, life = std::min(1.0f, (f.life - f.t) * 1.2f);
                Matrix ringM = MatrixMultiply(MatrixMultiply(MatrixScale(R, R * 0.4f, 0.25f), MatrixRotateX(PI / 2)), MatrixTranslate(c.x, c.y + 0.03f, c.z));
                Part(ring, ringM, { 190, 230, 255, (unsigned char)(90 * life) }, 0.9f * life);
                if (FR(0, 1) < fdt * 25 * life) SpawnFlame({ c.x + FR(-R, R), c.y + FR(0.05f, 0.4f), c.z + FR(-1.0f, 0.6f) }, { 0, FR(0.1f, 0.4f), 0 }, FR(0.6f, 1.1f), FR(0.04f, 0.07f), 7, { 220, 245, 255, 255 });
                glows.push_back({ Vector3Add(c, { 0, 0.2f, 0 }), R * 0.9f, { 120, 200, 255, (unsigned char)(30 * life) } });
            } else if (f.kind == SP_FROST) {                  // expanding ice ring + crystal shards
                Vector3 c = W(f.a.x, f.a.y, 0);
                float r = f.b.x / world::TILE * (0.25f + 0.75f * std::sqrt(k));
                Matrix ringM = MatrixMultiply(MatrixMultiply(MatrixScale(r, r * 0.4f, 0.6f), MatrixRotateX(PI / 2)), MatrixTranslate(c.x, c.y + 0.06f, c.z));
                Part(ring, ringM, { 200, 235, 255, (unsigned char)(200 * fade) }, 2.2f * fade * std::min(1.0f, rs));
                glows.push_back({ Vector3Add(c, { 0, 0.5f, 0 }), r * 0.8f, { 100, 180, 255, (unsigned char)(32 * fade) } });
                if (k < 0.2f) glows.push_back({ Vector3Add(c, { 0, 0.6f, 0 }), 1.1f, { 200, 230, 255, (unsigned char)(110 * (1 - k * 5)) } });
            } else if (f.kind == SP_LIGHTNING) {              // jagged bolts between hand and each target, re-jittered every frame
                // rank 1: one thin, faint arc .. rank 5: thick crackling bolts that throw off side branches and sparks
                const float core = 0.012f + 0.01f * f.rank, halo = 0.045f + 0.012f * f.rank, jag = 0.45f + 0.08f * f.rank;
                for (size_t i = 0; i + 1 < f.pts.size(); ++i) {
                    Vector3 a = W(f.pts[i].x, f.pts[i].y, 0.3f), b2 = W(f.pts[i + 1].x, f.pts[i + 1].y, 0.3f);
                    const int N = 5 + f.rank;
                    Vector3 prev = a;
                    for (int s2 = 1; s2 <= N; ++s2) {
                        float u = (float)s2 / N, seed = (float)((int)(g.time * 30) * 13 + i * 7 + s2);
                        Vector3 q = Vector3Lerp(a, b2, u);
                        if (s2 < N) { q.y += (H((int)seed, 41) - 0.5f) * jag; q.z += (H((int)seed, 42) - 0.5f) * 0.4f; q.x += (H((int)seed, 43) - 0.5f) * 0.15f; }
                        Seg(prev, q, core, { 240, 245, 255, (unsigned char)(150 + 21 * f.rank) }, 1.6f + 0.15f * f.rank);
                        Seg(prev, q, halo, { 255, 236, 110, (unsigned char)((28 + 7 * f.rank) * fade) }, 0.9f);
                        if (f.rank >= 3 && s2 < N && H((int)seed, 44) < 0.15f * (f.rank - 2)) {   // side branch
                            Vector3 tip = { q.x + (H((int)seed, 45) - 0.5f) * 0.9f, q.y + (H((int)seed, 46) - 0.5f) * 0.9f, q.z + (H((int)seed, 47) - 0.5f) * 0.4f };
                            Vector3 mid = Vector3Add(Vector3Lerp(q, tip, 0.5f), { 0, (H((int)seed, 48) - 0.5f) * 0.25f, 0 });
                            Seg(q, mid, core * 0.6f, { 230, 240, 255, 220 }, 2.0f); Seg(mid, tip, core * 0.4f, { 230, 240, 255, 180 }, 1.6f);
                        }
                        prev = q;
                    }
                    glows.push_back({ b2, 0.42f + 0.05f * f.rank, { 255, 240, 140, (unsigned char)((30 + 7 * f.rank) * fade) } });
                    if (f.rank >= 4 && FR(0, 1) < fdt * 40) SpawnFlame(b2, { FR(-2.5f, 2.5f), FR(0.5f, 3.0f), FR(-1.5f, 1.5f) }, FR(0.2f, 0.4f), 0.05f, 2, { 220, 235, 255, 255 });
                }
                if (!f.pts.empty()) glows.push_back({ W(f.pts[0].x, f.pts[0].y, 0.3f), 0.3f + 0.05f * f.rank, { 255, 240, 160, (unsigned char)(80 * fade) } });
            } else if (f.kind == SP_ROOT) {                   // gnarled roots burst from the ground, curl, then sink back
                float grow = std::min(1.0f, k * 4.5f), sink = k > 0.6f ? (k - 0.6f) / 0.4f : 0;
                // rank 1: a few thin vines .. rank 5: a dense thicket of thick, thorned, leafy roots and a rune circle
                const float spacing = 24.0f - 2.6f * f.rank, thick = 0.55f + 0.14f * f.rank, tall = 0.6f + 0.13f * f.rank;
                int n = (int)((f.b.x - f.a.x) / spacing);
                if (f.rank >= 2) {                               // glowing rune circle under the snare
                    Vector3 mc = W((f.a.x + f.b.x) / 2, f.a.y, -0.3f);
                    float rr = (f.b.x - f.a.x) / world::TILE * 0.5f, al = std::min(1.0f, k * 6) * (1 - sink);
                    Part(ring, MatrixMultiply(MatrixMultiply(MatrixScale(rr, rr * 0.35f, 0.2f), MatrixRotateX(PI / 2)), MatrixTranslate(mc.x, mc.y + 0.04f, mc.z)), { 120, 240, 90, (unsigned char)(140 * al) }, 1.2f * al);
                    if (f.rank >= 4) Part(ring, MatrixMultiply(MatrixMultiply(MatrixScale(rr * 0.7f, rr * 0.25f, 0.2f), MatrixRotateX(PI / 2)), MatrixTranslate(mc.x, mc.y + 0.05f, mc.z)), { 200, 255, 150, (unsigned char)(120 * al) }, 1.4f * al);
                }
                for (int i = 0; i < n; ++i) {
                    float px = f.a.x + (i + 0.5f) * spacing + (H(i, 51) - 0.5f) * 8;
                    Vector3 base = W(px, f.a.y + 3, (H(i, 52) - 0.5f) * 1.4f);
                    float h = (0.8f + 0.9f * H(i, 53)) * grow * (1 - sink) * tall, lean = (H(i, 54) - 0.5f) * 1.2f, curl = 1.2f + 1.5f * H(i, 55);
                    Vector3 prev = base;
                    const int SEG = 12;
                    for (int s2 = 1; s2 <= SEG; ++s2) {
                        float u = (float)s2 / SEG;
                        Vector3 q = { base.x + lean * h * u * u + 0.12f * std::sin(u * curl * 3 + i), base.y + h * u, base.z + 0.15f * std::cos(u * curl * 2 + i) };
                        float th = 0.16f * (1.0f - 0.8f * u) * (0.6f + 0.4f * grow) * thick;
                        Color rc = Mix(Color{ 66, 48, 32, 255 }, Color{ 92, 112, 48, 255 }, u * u * u);
                        Cap(prev, q, th, rc, 0);
                        if (f.rank >= 3 && (s2 == 4 || s2 == 8 || (f.rank >= 5 && (s2 == 2 || s2 == 6 || s2 == 10))))   // thorns from rank 3
                            Cap(q, { q.x + 0.1f * (i % 2 ? 1 : -1), q.y + 0.04f, q.z + 0.05f }, 0.03f * thick, f.rank >= 5 ? Color{ 120, 30, 30, 255 } : Color{ 60, 44, 30, 255 }, 0);
                        prev = q;
                    }
                    if (H(i, 56) < 0.15f * f.rank) Part(sphere, Box({ 0.12f, 0.03f, 0.08f }, { prev.x + 0.05f, prev.y, prev.z }), { 110, 170, 60, 255 });   // leaves: more with rank
                    Part(sphere, Box({ 0.4f, 0.12f, 0.35f }, { base.x, base.y - 0.03f, base.z }), { 84, 62, 42, 255 });                        // heaved soil
                }
                glows.push_back({ W((f.a.x + f.b.x) / 2, f.a.y - 10, 0), 0.8f + 0.3f * f.rank, { 120, 230, 90, (unsigned char)((20 + 10 * f.rank) * fade) } });
            }
        }
        // ---- Frost Nova: crystals grow (with overshoot), glint, then shatter into falling shards
        for (auto& cr : crystals) {
            cr.age += fdt;
            if (cr.age >= cr.life) {
                Vector3 mid = { cr.p.x, cr.p.y + cr.h * 0.5f, cr.p.z };
                for (int i = 0; i < 5; ++i) SpawnFlame(Vector3Add(mid, { FR(-0.1f, 0.1f), FR(-0.2f, 0.3f), FR(-0.1f, 0.1f) }), { FR(-1.5f, 1.5f), FR(0.5f, 2.5f), FR(-0.8f, 0.8f) }, FR(0.7f, 1.2f), FR(0.04f, 0.09f), 4, { 200, 230, 255, 255 });
                for (int i = 0; i < 3; ++i) SpawnFlame(mid, { FR(-0.5f, 0.5f), FR(0.2f, 0.8f), FR(-0.3f, 0.3f) }, FR(0.5f, 0.9f), 0.06f, 7, { 230, 245, 255, 255 });
                continue;
            }
            float u = std::min(1.0f, cr.age / 0.16f), grow = 1 + 2.70158f * std::pow(u - 1, 3) + 1.70158f * std::pow(u - 1, 2);   // ease-out-back
            float melt = cr.age > cr.life - 0.15f ? (cr.life - cr.age) / 0.15f : 1.0f;
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(cr.w * melt, cr.h * grow, cr.w * melt), MatrixRotateY(cr.ry)), MatrixRotateXYZ({ cr.tx, 0, cr.tz })), MatrixTranslate(cr.p.x, cr.p.y, cr.p.z));
            Part(crystalM, m, { 110, 180, 250, 170 }, 0.6f);
            Matrix core = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(cr.w * 0.4f * melt, cr.h * grow * 0.85f, cr.w * 0.4f * melt), MatrixRotateY(cr.ry)), MatrixRotateXYZ({ cr.tx, 0, cr.tz })), MatrixTranslate(cr.p.x, cr.p.y, cr.p.z));
            Part(crystalM, core, { 170, 225, 255, 255 }, 1.3f);
            glows.push_back({ { cr.p.x, cr.p.y + cr.h * 0.4f * grow, cr.p.z }, cr.w * 2.2f + cr.h * 0.15f, { 90, 170, 255, (unsigned char)(18 * melt) } });   // cold inner light
            Vector3 tip = Vector3Transform({ 0, 1, 0 }, m);
            float glint = std::pow(std::max(0.0f, std::sin(g.time * 3 + cr.ry * 5)), 12.0f);
            glows.push_back({ tip, 0.1f + 0.2f * glint, { 230, 245, 255, (unsigned char)(80 + 170 * glint) } });
        }
        crystals.erase(std::remove_if(crystals.begin(), crystals.end(), [](const Crystal& cr) { return cr.age >= cr.life; }), crystals.end());
        for (auto& nv : novas) {                              // blizzard: snow falls over the area for a few seconds
            nv.age += fdt;
            if (nv.age < 3.5f) {
                int n = (int)(fdt * 70 * (1 - nv.age / 3.5f)) + (FR(0, 1) < 0.5f ? 1 : 0);
                for (int i = 0; i < n; ++i)
                    SpawnFlame({ nv.p.x + FR(-nv.r - 1.5f, nv.r + 1.5f), nv.p.y + FR(3.0f, 5.0f), FR(ZB, ZF + 1.0f) }, { FR(-0.2f, 0.2f), FR(-0.9f, -0.5f), FR(-0.1f, 0.1f) }, FR(3.0f, 4.5f), FR(0.04f, 0.08f), 8, { 245, 250, 255, 255 });
            }
        }
        novas.erase(std::remove_if(novas.begin(), novas.end(), [](const Scorch& nv) { return nv.age > 3.6f; }), novas.end());
        for (auto& fr : frosts) fr.age += fdt;
        frosts.erase(std::remove_if(frosts.begin(), frosts.end(), [](const Scorch& fr) { return fr.age > 7.0f; }), frosts.end());
        frostFlash = std::max(0.0f, frostFlash - fdt * 0.8f);
        if (g.pl.castSpell == SP_FROST && g.pl.castT > 0.28f) {  // gathering frost overhead: orbiting sparkles, a bright charge, inward-spiralling dust
            float k = (0.5f - g.pl.castT) / 0.22f;
            Vector3 hp = W(g.pl.box.x + g.pl.box.w / 2, g.pl.box.y - 8, 0.25f);
            glows.push_back({ hp, 0.25f + 0.45f * k, { 160, 220, 255, (unsigned char)(120 + 120 * k) } });
            glows.push_back({ hp, 0.12f + 0.15f * k, { 240, 250, 255, 255 } });
            for (int i = 0; i < 6; ++i) {
                float a = g.time * 9 + i * 1.047f, rr = 0.55f * (1 - k * 0.6f);
                glows.push_back({ { hp.x + std::cos(a) * rr, hp.y + std::sin(a) * rr * 0.6f, hp.z + std::sin(a) * 0.2f }, 0.07f, { 200, 235, 255, 220 } });
            }
            if (FR(0, 1) < fdt * 60) { float a = FR(0, 6.28f); Vector3 q = { hp.x + std::cos(a) * 0.8f, hp.y + std::sin(a) * 0.6f, hp.z }; SpawnFlame(q, Vector3Scale(Vector3Subtract(hp, q), 3.0f), 0.3f, 0.05f, 7, { 210, 240, 255, 255 }); }
        }
        for (const auto& e : g.enemies) {                     // status effects on wolves
            Vector3 ctr = W(e.box.x + e.box.w / 2, e.box.y + e.box.h / 2, 0);
            float w = e.box.w / world::TILE, h = e.box.h / world::TILE;
            if (e.freezeT > 0) {                              // encased in a block of ice with crystals
                float pulse = e.freezeT < 0.4f ? 0.5f + 0.5f * std::sin(g.time * 40) : 1.0f;
                Part(cube, Box({ w * 1.35f, h * 1.45f, 0.75f }, Vector3Add(ctr, { 0, 0.04f, 0 })), { 175, 225, 255, (unsigned char)(120 * pulse) }, 0.6f);
                for (int i = 0; i < 5; ++i) {
                    Vector3 b0 = { ctr.x + (H(i, 61) - 0.5f) * w * 1.2f, ctr.y + h * 0.6f, ctr.z + (H(i, 62) - 0.5f) * 0.5f };
                    Seg(b0, { b0.x + (H(i, 63) - 0.5f) * 0.2f, b0.y + 0.18f + 0.2f * H(i, 64), b0.z }, 0.06f, { 215, 245, 255, 230 }, 1.2f);
                }
                glows.push_back({ ctr, 0.8f, { 120, 200, 255, 60 } });
                if (FR(0, 1) < fdt * 2.5f) SpawnFlame(W(e.facing > 0 ? e.box.x + e.box.w : e.box.x, e.box.y + e.box.h * 0.35f, 0.1f), { e.facing * FR(0.2f, 0.4f), FR(0.15f, 0.3f), 0 }, FR(0.8f, 1.2f), FR(0.1f, 0.16f), 5, { 235, 245, 255, 255 });   // frosty breath
            } else if (e.slowT > 0) {
                glows.push_back({ Vector3Add(ctr, { 0, -h * 0.4f, 0 }), 0.45f, { 120, 200, 255, 50 } });
            }
            if (e.rootT > 0) {                                // roots coil up the legs and body; a green rune ring glows underneath
                float ft = e.box.y + e.box.h, grow = std::min(1.0f, e.rootT * 2);
                for (int i = 0; i < 6; ++i) {
                    float px = e.box.x + (i + 0.5f) * e.box.w / 6;
                    Vector3 prev = W(px, ft + 3, (i % 2 ? 0.3f : -0.3f));
                    float hh = h * (1.1f + 0.6f * H(i, 72)) * grow;
                    float groundY = prev.y;
                    for (int s2 = 1; s2 <= 10; ++s2) {
                        float u = s2 / 10.0f, a = i * 1.3f + u * 5.0f;
                        Vector3 q = { W(px, 0, 0).x + 0.09f * std::sin(a), groundY + hh * u, 0.34f * std::cos(a) };
                        Cap(prev, q, 0.09f * (1.0f - 0.6f * u), Mix(Color{ 70, 50, 34, 255 }, Color{ 92, 118, 50, 255 }, u * u), 0);
                        prev = q;
                    }
                }
                Vector3 fp = W(e.box.x + e.box.w / 2, ft, 0);
                float pulse = 0.6f + 0.4f * std::sin(g.time * 6);
                Part(ring, MatrixMultiply(MatrixMultiply(MatrixScale(w * 0.9f, w * 0.4f, 0.4f), MatrixRotateX(PI / 2)), MatrixTranslate(fp.x, fp.y + 0.04f, fp.z)), { 120, 240, 90, (unsigned char)(160 * pulse) }, 1.5f);
                glows.push_back({ Vector3Add(fp, { 0, 0.2f, 0 }), w * 0.9f, { 110, 230, 80, (unsigned char)(50 * pulse) } });
                if (FR(0, 1) < fdt * 10) SpawnFlame(Vector3Add(fp, { FR(-w / 2, w / 2), 0.1f, FR(-0.3f, 0.3f) }), { 0, FR(0.4f, 0.9f), 0 }, FR(0.8f, 1.3f), FR(0.05f, 0.08f), 7, { 150, 240, 110, 255 });
            }
            if (e.burnT > 0) glows.push_back({ ctr, 0.9f, { 255, 120, 30, 55 } });
        }
        for (const auto& sc : g.scrolls) {                    // spell scroll: parchment roll with wooden ends, spinning, in a coloured halo
            Color c = SPELLS[sc.spell].col;
            float bob = sc.vel.y == 0 ? 0.08f * std::sin(g.time * 2.5f + sc.pos.x) : 0;
            Vector3 p = Vector3Add(W(sc.pos.x, sc.pos.y, 0.2f), { 0, 0.15f + bob, 0 });
            Matrix spin = MatrixMultiply(MatrixRotateZ(0.25f), MatrixRotateY(g.time * 1.6f));
            auto At = [&](Vector3 sz, Vector3 off) { return MatrixMultiply(MatrixMultiply(MatrixScale(sz.x, sz.y, sz.z), MatrixTranslate(off.x, off.y, off.z)), MatrixMultiply(spin, MatrixTranslate(p.x, p.y, p.z))); };
            Part(sphere, At({ 0.42f, 0.13f, 0.13f }, { 0, 0, 0 }), { 236, 220, 180, 255 }, 0.3f);
            Part(sphere, At({ 0.06f, 0.17f, 0.17f }, { -0.22f, 0, 0 }), { 96, 62, 36, 255 }, 0);
            Part(sphere, At({ 0.06f, 0.17f, 0.17f }, { 0.22f, 0, 0 }), { 96, 62, 36, 255 }, 0);
            Part(cube, At({ 0.05f, 0.14f, 0.14f }, { 0, 0, 0 }), c, 1.5f);
            glows.push_back({ p, 0.75f, { c.r, c.g, c.b, 90 } });
            for (int i = 0; i < 3; ++i) {                     // sparkles rising
                float u = std::fmod(g.time * 0.7f + i / 3.0f, 1.0f);
                glows.push_back({ Vector3Add(p, { std::sin(i * 2.1f + g.time) * 0.25f, -0.2f + u * 0.9f, 0.1f }), 0.12f, { c.r, c.g, c.b, (unsigned char)(120 * (1 - u)) } });
            }
        }
        for (size_t i = 0; i < g.lvl.climbs.size() && i < g.cacheOpen.size(); ++i) {   // treetop treasure: golden acorn in the nest + beacon
            if (g.cacheOpen[i]) continue;
            Vector3 c = W(g.lvl.climbs[i].cache.x, g.lvl.climbs[i].cache.y, -0.45f);
            if (std::fabs(c.x - cam.target.x) > 26) continue;
            float bob = 0.06f * std::sin(g.time * 2.2f);
            Vector3 a = { c.x, c.y + 0.42f + bob, c.z };
            Matrix spin = MatrixRotateY(g.time * 1.3f);
            Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(0.26f, 0.32f, 0.26f), spin), MatrixTranslate(a.x, a.y, a.z)), { 255, 196, 70, 255 }, 1.3f);
            Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(0.3f, 0.13f, 0.3f), spin), MatrixTranslate(a.x, a.y + 0.14f, a.z)), { 120, 82, 44, 255 }, 0.0f);
            Part(cube, MatrixMultiply(MatrixMultiply(MatrixScale(0.03f, 0.1f, 0.03f), spin), MatrixTranslate(a.x, a.y + 0.25f, a.z)), { 90, 60, 34, 255 }, 0.0f);
            glows.push_back({ a, 0.8f, { 255, 210, 90, 110 } });
            for (int k = 1; k <= 7; ++k)                                       // soft light column you can see from the ground
                glows.push_back({ { a.x, a.y + k * 0.75f, a.z }, 0.5f + 0.05f * k, { 255, 220, 120, (unsigned char)(48 - 5 * k) } });
            if (FR(0, 1) < fdt * 6) glows.push_back({ { a.x + FR(-0.4f, 0.4f), a.y + FR(0, 1.0f), a.z }, 0.1f, { 255, 240, 160, 160 } });
        }
        for (size_t i = 0; i < g.aimArc.size(); i += 2) {    // bow trajectory preview: dotted arc, gold at full charge
            float u = (float)i / std::max<size_t>(1, g.aimArc.size());
            bool full = g.pl.charge >= 0.98f;
            Color c = full ? Color{ 255, 210, 90, (unsigned char)(255 * (1 - u * 0.7f)) } : Color{ 230, 240, 255, (unsigned char)(220 * (1 - u * 0.7f)) };
            glows.push_back({ W(g.aimArc[i].x, g.aimArc[i].y, 0.2f), full ? 0.12f : 0.09f, c });
        }
        if (g.pl.drawing && g.pl.charge > 0) {               // charge glow at the drawing hand
            Vector3 hp = W(g.pl.box.x + g.pl.box.w / 2 + g.pl.facing * 10.0f, g.pl.box.y + 12, 0.35f);
            float k = g.pl.charge;
            glows.push_back({ hp, 0.15f + 0.35f * k, { 255, (unsigned char)(220 - 30 * k), (unsigned char)(160 - 100 * k), (unsigned char)(60 + 140 * k) } });
            if (k >= 0.98f && FR(0, 1) < fdt * 30) SpawnFlame(hp, { FR(-0.6f, 0.6f), FR(0.2f, 1.0f), FR(-0.4f, 0.4f) }, FR(0.2f, 0.4f), 0.04f, 2);
        }
        for (const auto& a : g.arrows)                        // charged arrows leave a glowing streak
            if (!a.stuck && a.charge > 0.3f) glows.push_back({ W(a.pos.x, a.pos.y, 0.2f), 0.18f + 0.2f * a.charge, { 255, 220, 150, (unsigned char)(140 * a.charge) } });
        if (g.pl.castT > 0 && g.pl.castSpell >= 0) {          // casting flare at the hand
            Color c = SPELLS[g.pl.castSpell].col;
            float k = std::min(1.0f, g.pl.castT / 0.3f), rs = RankS(std::max(1, g.pl.spellRank[g.pl.castSpell]));
            Vector3 hp = W(g.pl.box.x + g.pl.box.w / 2 + g.pl.facing * 16.0f, g.pl.box.y + 14, 0.3f);
            glows.push_back({ hp, 0.55f * k * (0.7f + 0.3f * rs), { c.r, c.g, c.b, (unsigned char)(110 * k) } });
            if (rs > 1.0f) glows.push_back({ hp, 0.22f * k * rs, { 255, 255, 255, (unsigned char)(90 * k * (rs - 1)) } });   // empowered: white-hot centre
        }
    }
    if (night > 0.2f)                                     // shelf fungus glows faintly at night
        for (const auto& pg : platformGlows)
            if (std::fabs(pg.x - cam.target.x) < 20) glows.push_back({ pg, 0.5f, { 120, 230, 220, (unsigned char)(30 * night + 10 * std::sin(g.time * 2 + pg.x)) } });
    // ambient: fireflies at night / sunlit dust by day, pollen and seeds, ground mist, falling leaves
    Vector3 c = cam.target;
    const float wndA = Wind(g.time), ft = std::min(frameDt, 1.0f / 30);
    for (size_t i = 0; i < motes.size(); ++i) {
        Mote& m = motes[i];
        m.phase += ft;
        if (m.p.x < c.x - 14 || m.p.x > c.x + 14 || m.p.y < c.y - 8 || m.p.y > c.y + 9) {
            int s2 = (int)(m.phase * 1000);
            m.p = { c.x - 13 + 26 * H(s2, 1), c.y - 6 + 14 * H(s2, 2), -6 + 8 * H(s2, 3) };
        }
        m.p.x += (std::sin(m.phase * 0.7f + i) * 0.4f + std::sin(m.phase * 2.3f + i * 3) * 0.25f) * ft;
        m.p.y += std::cos(m.phase * 0.9f + i) * ft * 0.3f;
        if (region == 1) {                                    // caves: drifting glowing spores
            float b = 0.5f + 0.5f * std::sin(m.phase * 0.9f + i * 2.1f);
            glows.push_back({ m.p, 0.16f, { 120, 220, 255, (unsigned char)(15 + 60 * b) } });
            glows.push_back({ m.p, 0.04f, { 200, 245, 255, (unsigned char)(50 + 120 * b) } });
        } else if (night > 0.3f) {                            // fireflies: wander and blink
            float b = std::pow(std::max(0.0f, std::sin(m.phase * 1.7f + i * 2.1f)), 8.0f);
            glows.push_back({ m.p, 0.22f, { 200, 255, 110, (unsigned char)(20 + 170 * b) } });
            glows.push_back({ m.p, 0.05f, { 240, 255, 200, (unsigned char)(60 + 195 * b) } });
        } else glows.push_back({ m.p, 0.05f, { 255, 245, 215, (unsigned char)(25 + 25 * std::sin(m.phase * 3)) } });   // dust specks in the light
    }
    if (pollen.empty())
        for (int i = 0; i < 110; ++i) pollen.push_back({ { c.x - 15 + 30 * H(i, 301), c.y - 6 + 13 * H(i, 302), -6 + 9 * H(i, 303) }, { 0, 0, 0 }, H(i, 304) * 6.28f });
    for (size_t i = 0; i < pollen.size(); ++i) {              // pollen and dandelion seeds riding the breeze
        Amb& a = pollen[i];
        a.ph += ft;
        a.v.x += (wndA * 0.5f - a.v.x) * ft * 0.8f + std::sin(a.ph * 1.3f + i) * 0.15f * ft;
        a.v.y = 0.05f * std::sin(a.ph * 0.8f + i) - 0.03f;
        a.p = Vector3Add(a.p, Vector3Scale(a.v, ft));
        if (a.p.x > c.x + 16 || a.p.x < c.x - 16 || a.p.y < c.y - 7 || a.p.y > c.y + 8) {
            int s2 = (int)(a.ph * 777) + (int)i;
            a.p = { a.p.x > c.x + 16 ? c.x - 15.5f : a.p.x < c.x - 16 ? c.x + 15.5f : c.x - 15 + 30 * H(s2, 1), c.y - 6 + 13 * H(s2, 2), -6 + 9 * H(s2, 3) };
        }
    }
    if (mist.empty())
        for (int i = 0; i < 28; ++i) mist.push_back({ { c.x - 16 + 32 * H(i, 311), 0, -3.5f + 4.5f * H(i, 312) }, { 0, 0, 0 }, H(i, 313) * 6.28f });
    for (size_t i = 0; i < mist.size(); ++i) {                // low mist drifting over the ground
        Amb& a = mist[i];
        a.ph += ft;
        a.p.x += (0.15f + wndA * 0.25f) * ft;
        if (a.p.x > c.x + 17) a.p.x = c.x - 17;
        if (a.p.x < c.x - 17) a.p.x = c.x + 17;
        float gy = GroundAt(g, a.p.x, a.p.z);
        a.p.y = (gy > -50 ? gy : c.y - 3) + 0.35f + 0.25f * std::sin(a.ph * 0.4f + i);
    }
    // falling leaves: textured, fluttering and tumbling, pushed by gusts, settle on the ground and fade
    auto Respawn = [&](LeafP& l, int i, bool anywhere) {
        const Color lc[6] = { { 206, 120, 44, 255 }, { 226, 176, 60, 255 }, { 128, 156, 62, 255 }, { 176, 74, 38, 255 }, { 236, 206, 90, 255 }, { 150, 100, 52, 255 } };
        int s2 = (int)(g.time * 977) + i * 31;
        l.p = { c.x - 16 + 32 * H(s2, 1), anywhere ? c.y - 6 + 15 * H(s2, 2) : c.y + 8.5f + 2 * H(s2, 2), -6.5f + 9.5f * H(s2, 3) };
        l.v = { 0, -0.5f, 0 }; l.ang = { H(s2, 4) * 6.28f, H(s2, 5) * 6.28f, H(s2, 6) * 6.28f };
        l.spin = { 1.5f + 3.0f * H(s2, 7), 0.8f + 2.0f * H(s2, 8), 1.0f + 2.5f * H(s2, 9) };
        l.c = lc[(int)(H(s2, 10) * 6) % 6]; l.size = 0.09f + 0.07f * H(s2, 11); l.phase = H(s2, 12) * 6.28f; l.down = false; l.settle = 0;
    };
    if (fall.empty()) { fall.resize(150); for (int i = 0; i < 150; ++i) Respawn(fall[i], i, true); }
    for (size_t i = 0; i < fall.size(); ++i) {
        LeafP& l = fall[i];
        if (l.down) { l.settle += ft; if (l.settle > 8 || std::fabs(l.p.x - c.x) > 18) Respawn(l, (int)i, false); continue; }
        l.phase += ft;
        float flutter = std::sin(l.phase * 2.4f);                 // side-to-side pendulum glide with a sinking swoop
        l.v.x += ((wndA * 0.9f + flutter * 0.7f) - l.v.x) * ft * 2.5f;
        l.v.y += ((-0.45f - 0.35f * std::fabs(std::cos(l.phase * 2.4f))) - l.v.y) * ft * 3.0f;
        l.v.z = std::cos(l.phase * 1.3f + i) * 0.25f;
        l.p = Vector3Add(l.p, Vector3Scale(l.v, ft));
        l.ang = Vector3Add(l.ang, Vector3Scale(l.spin, ft * (0.6f + 0.6f * std::fabs(flutter) + wndA * 0.3f)));
        float gy = GroundAt(g, l.p.x, l.p.z);
        if (gy > -50 && l.p.y <= gy + 0.02f) { l.down = true; l.p.y = gy + 0.012f + 0.002f * (i % 5); l.ang = { PI / 2, l.ang.y, 0 }; }
        else if (l.p.y < c.y - 8 || std::fabs(l.p.x - c.x) > 18) Respawn(l, (int)i, false);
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
        for (int l = 0; l < 10; ++l) {                    // soft drifting fog puffs that thicken with depth
            float u = H((int)(pt.x0 * 10), l, 160);
            float y = pt.y - 1.4f - 4.5f * H((int)(pt.x0 * 10), l, 161) + 0.15f * std::sin(g.time * 0.6f + l);
            float x = pt.x0 + (pt.x1 - pt.x0) * u + 0.25f * std::sin(g.time * 0.3f + l * 1.7f);
            float z = ZB + 0.8f + (ZF - ZB - 1.0f) * H((int)(pt.x0 * 10), l, 162);
            unsigned char a = (unsigned char)(26 + 30 * std::min(1.0f, (pt.y - y) / 5.0f));
            Color mc = region == 1 ? Color{ 70, 130, 170, (unsigned char)(a * 1.3f) }          // cold chasm mist
                                   : Color{ (unsigned char)(fogCol.x * 230), (unsigned char)(fogCol.y * 230), (unsigned char)(fogCol.z * 230), a };
            DrawBillboard(cam, fireTex, { x, y, z }, 1.6f + 1.2f * H((int)(pt.x0 * 10), l, 163), mc);
        }
    }
    rlEnableDepthMask();

    // smoke (alpha blended, darkens what is behind it)
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    auto Flat = [&](Texture2D tex, Vector3 ctr, Vector3 ax, Vector3 ay, Color col) {   // textured quad spanned by two axes
        rlSetTexture(tex.id);
        rlBegin(RL_QUADS);
        rlColor4ub(col.r, col.g, col.b, col.a);
        rlTexCoord2f(0, 0); rlVertex3f(ctr.x - ax.x - ay.x, ctr.y - ax.y - ay.y, ctr.z - ax.z - ay.z);
        rlTexCoord2f(0, 1); rlVertex3f(ctr.x - ax.x + ay.x, ctr.y - ax.y + ay.y, ctr.z - ax.z + ay.z);
        rlTexCoord2f(1, 1); rlVertex3f(ctr.x + ax.x + ay.x, ctr.y + ax.y + ay.y, ctr.z + ax.z + ay.z);
        rlTexCoord2f(1, 0); rlVertex3f(ctr.x + ax.x - ay.x, ctr.y + ax.y - ay.y, ctr.z + ax.z - ay.z);
        rlEnd();
        rlSetTexture(0);
    };
    for (const auto& fr : frosts) {                      // frost on the grass, melting away
        unsigned char a = (unsigned char)(170 * std::min(1.0f, fr.age * 6) * std::min(1.0f, (7 - fr.age) / 3));
        Flat(fireTex, fr.p, { fr.r, 0, 0 }, { 0, 0, fr.r * 0.7f }, { 225, 240, 255, a });
    }
    for (const auto& sc : scorches) {                    // scorch marks on the ground, fading over 30 s
        unsigned char a = (unsigned char)(180 * std::min(1.0f, (30 - sc.age) / 8));
        Flat(fireTex, sc.p, { sc.r, 0, 0 }, { 0, 0, sc.r * 0.7f }, { 22, 16, 12, a });
    }
    const float dayK = 1.0f - night;
    for (const auto& m : mist) {
        unsigned char a = (unsigned char)(14 + 22 * night);
        DrawBillboard(cam, fireTex, m.p, 3.2f + 1.2f * std::sin(m.ph * 0.3f), { (unsigned char)(fogCol.x * 255), (unsigned char)(fogCol.y * 255), (unsigned char)(fogCol.z * 255), a });
    }
    if (region == 0) for (const auto& a : pollen)
        DrawBillboard(cam, glowTex, a.p, 0.07f + 0.03f * std::sin(a.ph * 4), { 255, 255, 240, (unsigned char)(60 + 120 * dayK) });
    for (const auto& q : g.parts) {                      // gameplay bursts as soft glowing puffs
        float life = std::clamp(q.life / q.maxLife, 0.0f, 1.0f);
        Vector3 p = W(q.pos.x, q.pos.y, (H((int)(q.maxLife * 1000), 3) - 0.5f) * 0.8f);
        Color col = q.col; col.a = (unsigned char)(230 * life);
        DrawBillboard(cam, glowTex, p, q.size / world::TILE * 4.0f * (0.6f + 0.4f * life), col);
    }
    for (const auto& q : fire) {
        float t = q.age / q.life;
        if (q.type == 1) {
            float sz = q.size * (0.6f + 1.8f * t);
            unsigned char a = (unsigned char)(170 * std::min(1.0f, t * 6) * std::pow(1 - t, 1.3f));
            unsigned char gcol = (unsigned char)(48 + 50 * t);                       // sooty near the fire, paler as it spreads
            DrawBillboard(cam, fireTex, q.p, sz, { gcol, (unsigned char)(gcol - 4), (unsigned char)(gcol - 8), a });
        } else if (q.type == 5) {
            Color c5 = q.c; c5.a = (unsigned char)(120 * std::min(1.0f, t * 6) * (1 - t));
            DrawBillboard(cam, fireTex, q.p, q.size * (1.0f + 1.3f * t), c5);
        } else if (q.type == 6) {
            Color c6 = q.c; c6.a = (unsigned char)(235 * (1 - t * t * t));
            DrawBillboard(cam, glowTex, q.p, q.size * 1.6f, c6);
        } else if (q.type == 8) {
            DrawBillboard(cam, glowTex, q.p, q.size * 1.8f, { 250, 252, 255, (unsigned char)(230 * std::min(1.0f, (q.life - q.age) * 2)) });
        } else if (q.type == 7) {
            Color c7 = q.c; c7.a = (unsigned char)(200 * std::min(1.0f, t * 5) * (1 - t));
            DrawBillboard(cam, glowTex, q.p, q.size * (1.4f - 0.6f * t), c7);
        }
    }
    if (region == 0) for (const auto& l : fall) {        // leaves: lit by how much they face the sun, glow when backlit
        Matrix r = MatrixRotateXYZ(l.ang);
        Vector3 ax = Vector3Transform({ l.size, 0, 0 }, r), ay = Vector3Transform({ 0, l.size * 0.55f, 0 }, r), n = Vector3Transform({ 0, 0, 1 }, r);
        float facing = Vector3DotProduct(n, Vector3Negate(sunDir));
        float lit = (0.5f + 0.5f * std::fabs(facing)) * (0.45f + 0.55f * dayK);
        Color col = Shade(l.c, lit * 1.1f);
        col.a = l.down ? (unsigned char)(255 * std::clamp((8 - l.settle) / 2, 0.0f, 1.0f)) : 255;
        Flat(leafOneTex, l.p, ax, ay, col);
    }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();

    // additive pass: fire, glows + slash trails (already queued in the batch)
    BeginBlendMode(BLEND_ADDITIVE);
    rlDrawRenderBatchActive();
    {                                                    // Frost Nova rune circle: grows under the caster during the wind-up, flashes on release
        rlDisableBackfaceCulling();
        auto Rune = [&](Vector3 c, float r, float rot, Color col) {
            const float zs = std::min(0.75f, 0.95f / std::max(r, 0.01f));     // flattened in depth so it stays on the walkway
            Flat(runeTex, { c.x, c.y + 0.03f, c.z - 0.1f }, { std::cos(rot) * r, 0, std::sin(rot) * r * zs }, { -std::sin(rot) * r, 0, std::cos(rot) * r * zs }, col);
        };
        if (g.pl.castSpell == SP_FROST && g.pl.castT > 0.28f) {
            float k = (0.5f - g.pl.castT) / 0.22f;
            Rune(W(g.pl.box.x + g.pl.box.w / 2, g.pl.box.y + g.pl.box.h, 0), 0.5f + 0.9f * k, g.time * 1.5f, { 140, 210, 255, (unsigned char)(120 + 100 * k) });
        }
        for (const auto& nv : novas)
            if (nv.age < 1.4f) { Color rc = { 150, 220, 255, (unsigned char)(255 * (1 - nv.age / 1.4f)) }; Rune(nv.p, nv.r * (1.0f + 0.12f * nv.age), g.time * 0.8f, rc); Rune(nv.p, nv.r * (1.0f + 0.12f * nv.age), g.time * 0.8f, rc); }
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
    for (const auto& q : fire) {                         // flame colour ramp: white-hot -> yellow -> orange -> deep red, fading
        if (q.type == 1) continue;
        float t = q.age / q.life;
        if (q.type == 2) { DrawBillboard(cam, glowTex, q.p, q.size * 2.2f, { 255, 220, 140, (unsigned char)(255 * (1 - t)) }); continue; }
        if (q.type == 3) {                               // embers flicker and cool from yellow to deep red
            float fl = 0.7f + 0.3f * std::sin(q.age * 40 + q.rot * 10);
            DrawBillboard(cam, glowTex, q.p, q.size * 2.0f, { 255, (unsigned char)(200 - 130 * t), (unsigned char)(80 - 60 * t), (unsigned char)(255 * (1 - t) * fl) });
            continue;
        }
        if (q.type > 3) continue;
        Color c;
        auto L3 = [](Color a, Color b, float u) { return Color{ (unsigned char)(a.r + (b.r - a.r) * u), (unsigned char)(a.g + (b.g - a.g) * u), (unsigned char)(a.b + (b.b - a.b) * u), 255 }; };
        if (t < 0.08f) c = L3({ 255, 236, 190, 255 }, { 255, 180, 70, 255 }, t / 0.08f);
        else if (t < 0.4f) c = L3({ 255, 180, 70, 255 }, { 255, 100, 22, 255 }, (t - 0.08f) / 0.32f);
        else c = L3({ 255, 100, 22, 255 }, { 120, 24, 6, 255 }, (t - 0.4f) / 0.6f);
        c.a = (unsigned char)(140 * std::pow(1 - t, 1.4f));
        float sz = q.size * (0.75f + 0.5f * std::sin(t * 3.1416f));
        DrawBillboard(cam, fireTex, q.p, sz, c);
    }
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
        Vector2 v = GetWorldToScreenEx(p, cam, GetRenderWidth(), GetRenderHeight());
        return Vector2{ (v.x - offX) / s, (v.y - offY) / s };
    };
    for (const auto& e : g.enemies) {                    // auto-aim target: corner brackets (gold = locked with Tab)
        if (e.uid != g.curTarget || !e.alive) continue;
        Vector2 a = ToHud(W(e.box.x - 4, e.box.y - 4, 0)), b = ToHud(W(e.box.x + e.box.w + 4, e.box.y + e.box.h + 4, 0));
        float x0 = std::min(a.x, b.x), x1 = std::max(a.x, b.x), y0 = std::min(a.y, b.y), y1 = std::max(a.y, b.y);
        float k = 4 + 1.5f * std::sin(g.time * 8);
        x0 -= k * 0.3f; x1 += k * 0.3f; y0 -= k * 0.3f; y1 += k * 0.3f;
        Color c = g.lockUid == e.uid ? Color{ 255, 210, 80, 230 } : Color{ 240, 240, 240, 170 };
        float L = 5;
        DrawLineEx({ x0, y0 }, { x0 + L, y0 }, 1.2f, c); DrawLineEx({ x0, y0 }, { x0, y0 + L }, 1.2f, c);
        DrawLineEx({ x1, y0 }, { x1 - L, y0 }, 1.2f, c); DrawLineEx({ x1, y0 }, { x1, y0 + L }, 1.2f, c);
        DrawLineEx({ x0, y1 }, { x0 + L, y1 }, 1.2f, c); DrawLineEx({ x0, y1 }, { x0, y1 - L }, 1.2f, c);
        DrawLineEx({ x1, y1 }, { x1 - L, y1 }, 1.2f, c); DrawLineEx({ x1, y1 }, { x1, y1 - L }, 1.2f, c);
    }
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
    // supersampling by graphics quality: Low 1x, High up to 2x within ~4K internally, Ultra 2x (up to ~6K)
    const int q = std::clamp(g.gfxQuality, 0, 2);
    float ss = q == 0 ? 1.0f : q == 1 ? std::clamp(3840.0f / std::max(sw, 1), 1.0f, 2.0f) : std::clamp(5760.0f / std::max(sw, 1), 1.0f, 2.0f);
    ssUsed = ss;
    if (sw != fxW || sh != fxH) {                                 // screen-size target for the FXAA pass
        if (fxW) UnloadRenderTexture(fxRT);
        fxRT = LoadRenderTexture(sw, sh); SetTextureFilter(fxRT.texture, TEXTURE_FILTER_BILINEAR);
        fxW = sw; fxH = sh;
    }
    int rw = (int)(sw * ss), rh = (int)(sh * ss);
    if (rw != sceneW || rh != sceneH) {
        if (sceneW) UnloadScene();
        LoadScene(rw, rh);
    }
    const Player& p = g.pl;
    if (p.onGround) runPhase += std::fabs(p.vel.x) * frameDt * 0.055f;
    if (g.state != State::Title) UpdateCape(g);
    if (IsKeyPressed(KEY_F4)) useHero = !useHero;
    if (heroOk && useHero && g.state != State::Title) UpdateHero(g);
    if (useHero) UpdateCreatures(g);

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
    Matrix camVP = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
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
        float rayStrength = region != 0 ? 0.0f : night > 0.5f ? 0.12f : 0.55f;
        Vector3 rc = V3(sunGlow);
        U("focus", &focus, SHADER_UNIFORM_FLOAT); U("nearP", &nearP, SHADER_UNIFORM_FLOAT); U("farP", &farP, SHADER_UNIFORM_FLOAT);
        U("blurPx", &blurPx, SHADER_UNIFORM_FLOAT); U("sunUV", &sunScreen, SHADER_UNIFORM_VEC2);
        U("rayCol", &rc, SHADER_UNIFORM_VEC3); U("rayStrength", &rayStrength, SHADER_UNIFORM_FLOAT);
        hazes.clear();
        auto AddHaze = [&](Vector3 p, float r, float str) {
            if (hazes.size() >= 6 || str <= 0.01f) return;
            Vector2 a = GetWorldToScreenEx(p, cam, sceneW, sceneH), b = GetWorldToScreenEx(Vector3Add(p, { r, 0, 0 }), cam, sceneW, sceneH);
            hazes.push_back({ a.x / sceneW, 1.0f - a.y / sceneH, std::max(0.01f, std::fabs(b.x - a.x) / sceneH), str });
        };
        if (g.state != State::Title) {
            for (const auto& h2 : heat) AddHaze(Vector3Add(h2.p, { 0, 0.6f, 0 }), 1.8f, 1.0f - h2.age);
            for (const auto& b : g.bolts) AddHaze(W(b.pos.x, b.pos.y - 6, 0.25f), 0.6f, 0.6f);
            for (const auto& e : g.enemies) if (e.burnT > 0) AddHaze(W(e.box.x + e.box.w / 2, e.box.y - 4, 0), 0.6f, 0.4f);
        }
        if (IsKeyPressed(KEY_F6)) rtFx = !rtFx;
        int rt = rtFx ? 1 : 0;
        U("rtOn", &rt, SHADER_UNIFORM_INT);
        float fa = frostFlash * frostFlash;
        U("frostAmt", &fa, SHADER_UNIFORM_FLOAT);
        SetShaderValueMatrix(post, GetShaderLocation(post, "VP"), camVP);
        SetShaderValueMatrix(post, GetShaderLocation(post, "invVP"), MatrixInvert(camVP));
        Vector3 sunL = Vector3Negate(sunDir), sc = V3(skyHor);
        U("camPos", &cam.position, SHADER_UNIFORM_VEC3); U("sunL", &sunL, SHADER_UNIFORM_VEC3); U("skyC", &sc, SHADER_UNIFORM_VEC3);
        int hn = (int)hazes.size(); float pt = g.time;
        U("hazeN", &hn, SHADER_UNIFORM_INT); U("ptime", &pt, SHADER_UNIFORM_FLOAT);
        if (hn) SetShaderValueV(post, GetShaderLocation(post, "haze"), hazes.data(), SHADER_UNIFORM_VEC4, hn);
        rlEnableShader(post.id);
        int dslot = 11;
        rlActiveTextureSlot(dslot);
        rlEnableTexture(scene.depth.id);
        rlSetUniform(GetShaderLocation(post, "depthTex"), &dslot, SHADER_UNIFORM_INT, 1);
        rlActiveTextureSlot(0);
    }
    BeginTextureMode(fxRT);                                       // post effects -> screen-size image
    BeginShaderMode(post);
    DrawTexturePro(scene.texture, { 0, 0, (float)sceneW, -(float)sceneH }, { 0, 0, (float)sw, (float)sh }, { 0, 0 }, 0, WHITE);
    EndShaderMode();
    EndTextureMode();
    rlActiveTextureSlot(11);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    {                                                             // FXAA -> screen
        Vector2 tx = { 1.0f / sw, 1.0f / sh };
        SetShaderValue(fxaa, GetShaderLocation(fxaa, "texel"), &tx, SHADER_UNIFORM_VEC2);
        BeginShaderMode(fxaa);
        DrawTexturePro(fxRT.texture, { 0, 0, (float)sw, -(float)sh }, { 0, 0, (float)sw, (float)sh }, { 0, 0 }, 0, WHITE);
        EndShaderMode();
    }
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
#include "Hero3D.inl"
#include "Creature3D.inl"
#include "Cave3D.inl"
