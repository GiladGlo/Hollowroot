// Ruins Deep roads: settled limestone, crypt flags, storm-worn ceremonial paving.
#include "R3DInternal.h"

namespace r3d {
namespace {
using Polygon = std::vector<Vector2>; // x/z footprint, clockwise viewed from above

Polygon Clip(const Polygon& in, float nx, float nz, float offset) {
    Polygon out;
    if (in.empty()) return out;
    Vector2 a = in.back();
    float da = a.x * nx + a.y * nz - offset;
    for (Vector2 b : in) {
        float db = b.x * nx + b.y * nz - offset;
        if ((da >= 0) != (db >= 0)) {
            float t = da / (da - db);
            out.push_back({ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t });
        }
        if (db >= 0) out.push_back(b);
        a = b;
        da = db;
    }
    return out;
}

Polygon Footprint(float xa, float xb, float za, float zb, int seed) {
    float w = xb - xa, d = zb - za;
    float c0 = 0.07f + 0.16f * H(seed, 10), c1 = 0.07f + 0.19f * H(seed, 11), c2 = 0.06f + 0.14f * H(seed, 12),
          c3 = 0.07f + 0.18f * H(seed, 13);
    return { { xa + c0 * w, za }, { xa, za + c0 * d }, { xa, zb - c1 * d }, { xa + c1 * w, zb },
             { xb - c2 * w, zb }, { xb, zb - c2 * d }, { xb, za + c3 * d }, { xb - c3 * w, za } };
}

// A shallow, dished slab with a chipped bevel and a buried foundation. Heights stay close to collision.
void Slab(MB& road, const Polygon& poly, float top, int seed, Color colour, bool curb = false, const Vector2* heightOrigin = nullptr) {
    if (poly.size() < 3) return;
    Vector2 center{};
    for (Vector2 p : poly) {
        center.x += p.x;
        center.y += p.y;
    }
    center.x /= poly.size();
    center.y /= poly.size();
    const float settle = curb ? 0.035f : 0.006f + 0.033f * (H(seed, 20) - 0.5f);
    const float tx = (H(seed, 21) - 0.5f) * 0.018f, tz = (H(seed, 22) - 0.5f) * 0.018f;
    const Vector2 origin = heightOrigin ? *heightOrigin : center;
    auto Y = [&](Vector2 p) { return top + settle + tx * (p.x - origin.x) + tz * (p.y - origin.y); };
    auto C = [&](Vector2 p, float dark) {
        float n = FBM(p.x * 2.2f, p.y * 2.2f, 411), stain = FBM(p.x * 1.1f, p.y * 1.1f, 419);
        Color c = Shade(colour, dark * (0.82f + 0.23f * n));
        return Mix(c, Color{ 103, 105, 78, 255 }, std::max(0.0f, 0.52f - stain) * 0.65f);
    };
    const Vector3 mid = { center.x, Y(center) - 0.004f, center.y };
    for (size_t i = 0; i < poly.size(); ++i) {
        Vector2 a = poly[i], b = poly[(i + 1) % poly.size()];
        float bevel = 0.022f + 0.014f * H(seed, (int)i, 23);
        auto In = [&](Vector2 p) {
            Vector2 d = { center.x - p.x, center.y - p.y };
            float l = std::max(0.001f, std::sqrt(d.x * d.x + d.y * d.y));
            float f = std::min(0.18f, bevel / l);
            return Vector2{ p.x + d.x * f, p.y + d.y * f };
        };
        Vector2 aa = In(a), bb = In(b);
        Vector3 ia = { aa.x, Y(aa), aa.y }, ib = { bb.x, Y(bb), bb.y }, oa = { a.x, Y(a) - 0.025f, a.y }, ob = { b.x, Y(b) - 0.025f, b.y };
        TriC(road, mid, ia, ib, C(center, 1.03f), C(aa, 0.98f), C(bb, 0.98f));
        QuadC(road, ia, oa, ob, ib, C(aa, 0.98f), C(a, 0.83f), C(b, 0.83f), C(bb, 0.98f));
        road.Quad(oa, { a.x, top - 0.12f, a.y }, { b.x, top - 0.12f, b.y }, ob, Shade(colour, 0.56f));
    }
}

void Groove(MB& dressing, Vector3 a, Vector3 b, float width, Color colour) {
    Vector3 d = Vector3Subtract(b, a);
    float l = std::sqrt(d.x * d.x + d.z * d.z);
    if (l < 0.001f) return;
    Vector3 side = { -d.z / l * width, 0, d.x / l * width };
    dressing.Quad(Vector3Add(a, side), Vector3Add(b, side), Vector3Subtract(b, side), Vector3Subtract(a, side), colour);
}

void Puddle(MB& wet, float x, float z, float top, float rx, float rz, int seed) {
    Vector3 mid = { x, top - 0.044f, z };
    constexpr int n = 14;
    auto P = [&](int i) {
        float a = i * 2 * PI / n, r = 0.82f + 0.17f * H(seed, (i + n) % n, 60);
        return Vector3{ x + std::cos(a) * rx * r, mid.y, z + std::sin(a) * rz * r };
    };
    for (int i = 0; i < n; ++i) wet.Tri(mid, P(i + 1), P(i), { 104, 115, 112, 255 });
}
}

void RuinRoad(MB& road, MB& dressing, MB& wet, MB& leaves, const world::Level& L, int c0, int c1) {
    const int step = world::RegionStep(L.depth), seed = (int)L.seed;
    const bool crypt = step == 1, storm = step == 2;
    const float bands[6] = { -2.83f, -2.14f, -1.43f, -0.71f, 0.035f, 0.72f };
    int start = c0;
    while (start < c1) {
        if (L.surf[start] < 0 || L.IsLava(start)) {
            ++start;
            continue;
        }
        const int row = L.surf[start];
        int end = start + 1;
        while (end < c1 && L.surf[end] == row && !L.IsLava(end)) ++end;
        const bool leftEdge = start == 0 || L.surf[start - 1] != row || L.IsLava(start - 1);
        const bool rightEdge = end == L.w || L.surf[end] != row || L.IsLava(end);
        float runA = start + (leftEdge ? 0.11f : 0), runB = end - (rightEdge ? 0.11f : 0), top = (float)(L.h - row);
        for (int lane = 0; lane < 5; ++lane) {
            const float pitch = crypt ? 1.55f : 1.36f;
            auto Boundary = [&](int i) { return i * pitch + (lane % 2) * pitch * 0.5f + (H(i, lane, seed) - 0.5f) * 0.66f; };
            for (int cell = (int)std::floor(runA / pitch) - 2; cell <= (int)std::ceil(runB / pitch) + 1; ++cell) {
                const int s = (int)((uint32_t)seed + (uint32_t)cell * 977u + (uint32_t)lane * 7919u);
                float xa = Boundary(cell) + 0.012f, xb = Boundary(cell + 1) - 0.012f;
                if (xb < runA || xa > runB) continue;
                float mx = (xa + xb) * 0.5f, za = bands[lane] + 0.055f * std::sin(mx * 0.7f + lane),
                      zb = bands[lane + 1] + 0.055f * std::sin(mx * 0.7f + lane + 1);
                float decay = FBM(mx * 0.22f, lane * 0.31f, (int)((uint32_t)seed + 208u)), damage = H(s, 31);
                bool edge = lane == 0 || lane == 4;
                // Most of the central road survives. Larger gaps cluster along abandoned shoulders.
                bool missing = edge && damage < 0.13f + std::max(0.0f, decay - 0.48f) * 0.85f;
                if (crypt) missing = edge && damage < 0.085f;
                if (lane == 1 || lane == 2) missing = missing || (damage < 0.022f && decay > 0.45f);
                Polygon poly = Clip(Clip(Footprint(xa, xb, za, zb, s), 1, 0, runA), -1, 0, -runB);
                if (poly.size() < 3) continue;
                Color base = crypt ? Color{ 137, 137, 127, 255 } : storm ? Color{ 123, 131, 135, 255 } : Color{ 163, 153, 134, 255 };
                const float tone = step == 0 ? 0.70f + 0.16f * decay + 0.07f * H(s, 32) : 0.80f + 0.25f * H(s, 32);
                base = Shade(base, tone);
                if (edge) base = Mix(base, crypt ? Color{ 91, 105, 92, 255 } : Color{ 122, 130, 89, 255 }, 0.08f + 0.12f * decay);
                const Vector2 origin = { mx, (za + zb) * 0.5f };
                const bool pooled = (crypt || storm) && !missing && (lane == 1 || lane == 2) && H(s, 59) < (storm ? 0.13f : 0.07f) &&
                                    mx > runA + 0.55f && mx < runB - 0.55f;
                const float bed = top - (pooled ? 0.065f : 0.0f);
                if (!missing) {
                    // A real fracture separates two independently settled fragments of the same stone.
                    if (damage > 0.57f && xb - xa > 0.65f) {
                        float angle = H(s, 33) * 2 * PI, nx = std::cos(angle), nz = std::sin(angle), line = mx * nx + (za + zb) * 0.5f * nz;
                        Slab(road, Clip(poly, nx, nz, line + 0.012f), bed, s, base, false, &origin);
                        Slab(road, Clip(poly, -nx, -nz, -line + 0.012f), bed - 0.014f, s + 1, Shade(base, 0.98f), false, &origin);
                    } else
                        Slab(road, poly, bed - (edge && damage > 0.35f && damage < 0.45f ? 0.028f : 0.0f), s, base, false, &origin);
                }
                if (pooled) Puddle(wet, mx, (za + zb) * 0.5f, top, std::min(0.37f, (xb - xa) * 0.30f), (zb - za) * 0.30f, s);
                // Recessed patches collect water; the liquid remains below the adjacent paving.
                if ((crypt || storm) && missing && mx > runA + 0.4f && mx < runB - 0.4f)
                    Puddle(wet, mx, (za + zb) * 0.5f, top, (xb - xa) * 0.39f, (zb - za) * 0.39f, s);
                // Grit and weeds belong to the joints, leaving the walking line clear.
                if (edge && mx >= runA && mx < runB) {
                    for (int k = 0; k < 3; ++k) {
                        float x = std::clamp(xa + 0.04f + 0.32f * H(s, k, 40), runA, runB), z = za + 0.02f + H(s, k, 41) * 0.1f;
                        dressing.Blob({ x, top - 0.037f, z }, { 0.022f + 0.025f * H(s, k, 42), 0.018f, 0.03f }, Shade(base, 0.66f), 255,
                                      s + k, 3, 5);
                    }
                    if (!crypt && H(s, 43) < 0.23f)
                        GrassTuft(leaves, { std::clamp(xa, runA, runB), top - 0.035f, za }, 0.12f + H(s, 44) * 0.09f, 0.18f, 7,
                                  { 103, 119, 65, 255 }, H(s, 45) * 2 * PI);
                    if (H(s, 46) < 0.4f)
                        dressing.Blob({ std::clamp(mx, runA, runB), top - 0.045f, za }, { 0.17f, 0.018f, 0.07f },
                                      crypt ? Color{ 58, 78, 60, 255 } : Color{ 85, 104, 51, 255 }, 255, s, 3, 7);
                }
                if (!missing && !pooled && mx > runA + 0.55f && mx < runB - 0.55f && xb - xa > 1.0f) {
                    // A few worn epitaphs, or the surviving border of a ceremonial pavement.
                    if (crypt && H(s, 47) < 0.15f)
                        for (int k = 0; k < 5; ++k) {
                            float gx = mx - 0.30f + k * 0.14f, gz = (za + zb) * 0.5f;
                            Groove(dressing, { gx, top + 0.014f, gz - 0.10f }, { gx + 0.045f, top + 0.014f, gz + 0.10f }, 0.005f,
                                   { 70, 75, 69, 255 });
                            Groove(dressing, { gx - 0.035f, top + 0.014f, gz }, { gx + 0.055f, top + 0.014f, gz }, 0.004f,
                                   { 70, 75, 69, 255 });
                        }
                    if (storm && lane == 1 && cell % 5 == 0) {
                        float z = (za + zb) * 0.5f;
                        Color inlay = { 89, 100, 99, 255 };
                        Groove(dressing, { mx - 0.32f, top + 0.014f, z }, { mx, top + 0.014f, z - 0.18f }, 0.010f, inlay);
                        Groove(dressing, { mx, top + 0.014f, z - 0.18f }, { mx + 0.32f, top + 0.014f, z }, 0.010f, inlay);
                        Groove(dressing, { mx + 0.32f, top + 0.014f, z }, { mx, top + 0.014f, z + 0.18f }, 0.010f, inlay);
                        Groove(dressing, { mx, top + 0.014f, z + 0.18f }, { mx - 0.32f, top + 0.014f, z }, 0.010f, inlay);
                    }
                }
            }
        }
        // Buried, broken curb stones anchor the road to the surrounding earth.
        for (int side = 0; side < 2; ++side)
            for (int cell = start - 1; cell <= end; ++cell) {
                int s = (int)((uint32_t)seed + (uint32_t)cell * 2729u + side * 971u);
                if (H(s, 51) < 0.34f) continue;
                float xa = std::max(runA, cell + 0.025f), xb = std::min(runB, cell + 0.97f);
                if (xb - xa < 0.15f) continue;
                float z = side ? 0.73f : -2.94f;
                Polygon poly = Footprint(xa, xb, z - 0.075f, z + 0.075f, s);
                Slab(road, poly, top - 0.015f, s,
                     crypt   ? Color{ 111, 119, 109, 255 }
                     : storm ? Color{ 113, 122, 126, 255 }
                             : Color{ 156, 146, 121, 255 },
                     true);
                if (!crypt && side == 0 && H(s, 52) < 0.09f) {
                    std::vector<Vector3> p = { { xa, top - 0.02f, z - 0.12f },
                                               { xa + 0.20f, top + 0.025f, z },
                                               { std::min(xb, xa + 0.45f), top + 0.018f, z + 0.10f } };
                    Tube(dressing, p, { 0.024f, 0.019f, 0.007f }, 5, { 92, 77, 53, 255 }, 0);
                }
            }
        start = end;
    }
}
} // namespace r3d

void Renderer::BuildRoadTextures() {
    constexpr int n = 512;
    for (int style = 0; style < 4; ++style) {
        Image colour = GenImageColor(n, n, WHITE), detail = GenImageColor(n, n, WHITE);
        auto* c = (Color*)colour.data;
        auto* d = (Color*)detail.data;
        std::vector<float> relief(n * n), rough(n * n);
        auto periodic = [](float x, float y, int period, int seed) {
            int ix = (int)std::floor(x), iy = (int)std::floor(y);
            float a = x - ix, b = y - iy;
            a = a * a * (3 - 2 * a);
            b = b * b * (3 - 2 * b);
            auto h = [&](int i, int j) { return r3d::H((i + period) % period, (j + period) % period, seed); };
            float v0 = h(ix, iy), v1 = h(ix + 1, iy), v2 = h(ix, iy + 1), v3 = h(ix + 1, iy + 1);
            return v0 + (v1 - v0) * a + (v2 - v0) * b + (v0 - v1 - v2 + v3) * a * b;
        };
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                float u = x / (float)n, v = y / (float)n, broad = periodic(u * 8, v * 8, 8, 813), fine = periodic(u * 64, v * 64, 64, 817),
                      grain = r3d::H(x, y, 819);
                float pitting = std::max(0.0f, (0.23f - grain)) * 0.45f;
                float vein = std::fabs(std::sin(2 * PI * (u * 2 - v * 3) + std::sin(v * 2 * PI * 2) * 0.55f));
                float fissure = std::max(0.0f, 1 - vein * 85) * (0.25f + 0.75f * broad);
                float wet = style == 0 ? 0 : std::clamp((periodic(u * 4, v * 4, 4, 827) - 0.40f) * 2.5f, 0.0f, 0.70f);
                float value = (0.85f + 0.10f * broad + 0.06f * fine + 0.035f * grain - fissure * 0.16f - pitting * 0.3f) *
                              (1 - wet * (style == 2 ? 0.25f : 0.17f));
                c[y * n + x] = r3d::Shade(WHITE, value);
                if (style == 1) c[y * n + x] = r3d::Mix(c[y * n + x], Color{ 172, 187, 169, 255 }, wet * 0.24f);
                relief[y * n + x] = 0.045f * broad + 0.035f * fine + 0.018f * grain - pitting - fissure * 0.10f;
                rough[y * n + x] = style == 0 ? 0.88f : style == 1 ? 0.86f - wet * 0.28f : style == 2 ? 0.66f - wet * 0.50f : 0.11f;
                if (style == 3) {
                    c[y * n + x] = { 88, 100, 101, 255 };
                    relief[y * n + x] = 0.002f * std::sin(u * 2 * PI * 6 + v * 2 * PI * 4);
                }
            }
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                auto h = [&](int a, int b) { return relief[((b + n) % n) * n + (a + n) % n]; };
                Vector3 normal = Vector3Normalize({ (h(x - 1, y) - h(x + 1, y)) * 2, (h(x, y - 1) - h(x, y + 1)) * 2, 1 });
                d[y * n + x] = { r3d::U8((normal.x * .5f + .5f) * 255), r3d::U8((normal.y * .5f + .5f) * 255),
                                 r3d::U8((normal.z * .5f + .5f) * 255), r3d::U8(rough[y * n + x] * 255) };
            }
        roadTextures[style][0] = LoadTextureFromImage(colour);
        roadTextures[style][1] = LoadTextureFromImage(detail);
        UnloadImage(colour);
        UnloadImage(detail);
        for (auto& t : roadTextures[style]) {
            GenTextureMipmaps(&t);
            SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_4X);
            SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
        }
    }
}
