// Fractured, weathered geology and mineral growths for the Crystal Golem.
#include "R3DInternal.h"
#include <array>

namespace {
struct Geology {
    int seed, type;
    std::vector<Vector4> planes;
    explicit Geology(int kind) : seed(831 + kind * 97), type(kind) {
        const Vector3 axes[] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
        for (int i = 0; i < 6; ++i) planes.push_back({ axes[i].x, axes[i].y, axes[i].z, 0.43f + 0.07f * r3d::H(seed, i) });
        for (int i = 0; i < 10; ++i) {
            Vector3 n = Vector3Normalize({ r3d::H(seed, i, 1) * 2 - 1, r3d::H(seed, i, 2) * 2 - 1, r3d::H(seed, i, 3) * 2 - 1 });
            planes.push_back({ n.x, n.y, n.z, 0.40f + 0.13f * r3d::H(seed, i, 4) });
        }
    }
    float Fault(float phi) const { return seed * 0.17f + phi * 0.65f + 0.13f * std::sin(phi * 10 + seed); }
    Vector3 Point(Vector3 direction) const {
        Vector3 d = Vector3Normalize(direction);
        auto field = [&](float radius) {
            Vector3 p = Vector3Scale(d, radius);
            float value = radius - 0.59f;
            for (const auto& plane : planes) {
                float q = p.x * plane.x + p.y * plane.y + p.z * plane.z - plane.w;
                float h = std::max(0.028f - std::fabs(value - q), 0.0f) / 0.028f;
                value = std::max(value, q) + h * h * 0.007f;
            }
            return value;
        };
        float lo = 0, hi = 0.7f;
        for (int k = 0; k < 15; ++k) {
            float mid = (lo + hi) * 0.5f;
            if (field(mid) > 0)
                hi = mid;
            else
                lo = mid;
        }
        float radius = (lo + hi) * 0.5f;
        const float phi = std::asin(std::clamp(d.y, -1.0f, 1.0f)), theta = std::atan2(d.z, d.x);
        // Subtle bedding, granular erosion and a recessed mineral fault. Broad planes remain legible.
        const float grain = std::sin(d.x * 47 + seed) * std::sin(d.y * 39 - seed) * std::sin(d.z * 43 + seed * 0.3f);
        const float weather = std::sin(d.x * 13 + seed) * std::sin(d.y * 17 + d.z * 7);
        const float layer = std::sin((d.y + 0.18f * d.x) * 41 + seed);
        const float fault = std::sin(theta - Fault(phi));
        radius += 0.0035f * grain + 0.009f * weather + 0.0025f * layer - 0.009f * std::exp(-std::pow(fault / 0.025f, 2.0f));
        for (int chip = 0; chip < 6; ++chip) {
            Vector3 axis =
                Vector3Normalize({ r3d::H(seed, chip, 31) * 2 - 1, r3d::H(seed, chip, 32) * 2 - 1, r3d::H(seed, chip, 33) * 2 - 1 });
            float distance = std::max(0.0f, 1 - Vector3DotProduct(d, axis));
            radius -= 0.018f * std::exp(-distance / 0.004f);
        }
        Vector3 p = Vector3Scale(d, radius);
        if (type == 8) {
            // One recessed, monolithic face: eye hollows, a broken brow and a broad eroded nose.
            float front = std::pow(std::max(0.0f, d.x), 6.0f);
            float eyes = std::exp(-std::pow((p.y - 0.06f) / 0.085f, 2.0f)) *
                         (std::exp(-std::pow((p.z - 0.25f) / 0.10f, 2.0f)) + std::exp(-std::pow((p.z + 0.25f) / 0.10f, 2.0f)));
            float nose = std::exp(-std::pow((p.y + 0.05f) / 0.18f, 2.0f) - std::pow(p.z / 0.115f, 2.0f));
            float brow = std::exp(-std::pow((p.y - 0.19f) / 0.055f, 2.0f));
            p.x += front * (0.105f * nose + 0.04f * brow - 0.095f * eyes);
        } else if (type == 9) {
            // A continuous humped torso with a narrower waist and a carved side geode socket.
            float waist = 0.85f + 0.15f * std::clamp((p.y + 0.35f) * 2, 0.0f, 1.0f);
            p.z *= waist;
            p.x -= 0.09f * std::max(0.0f, p.y + 0.12f);
            float hollow = std::exp(-std::pow((p.x - 0.28f) / 0.21f, 2.0f) - std::pow((p.y - 0.04f) / 0.24f, 2.0f));
            p.z -= std::copysign(0.13f * hollow * std::pow(std::fabs(d.z), 3.0f), p.z);
        }
        return p;
    }
    Vector3 Normal(Vector3 d) const {
        Vector3 side = Vector3Normalize(Vector3CrossProduct(d, std::fabs(d.y) < 0.9f ? Vector3{ 0, 1, 0 } : Vector3{ 1, 0, 0 }));
        Vector3 up = Vector3CrossProduct(d, side);
        Vector3 a =
            Vector3Subtract(Point(Vector3Add(d, Vector3Scale(side, 0.001f))), Point(Vector3Subtract(d, Vector3Scale(side, 0.001f))));
        Vector3 b = Vector3Subtract(Point(Vector3Add(d, Vector3Scale(up, 0.001f))), Point(Vector3Subtract(d, Vector3Scale(up, 0.001f))));
        return Vector3Normalize(Vector3CrossProduct(a, b));
    }
};

Model GeologicalRock(const Geology& shape) {
    constexpr int rings = 36, sides = 72;
    struct Vertex {
        Vector3 p, n;
        Color c;
        Vector2 uv;
    };
    std::vector<Vertex> points;
    for (int i = 0; i <= rings; ++i)
        for (int j = 0; j <= sides; ++j) {
            float phi = -PI * 0.5f + PI * i / rings, theta = 2 * PI * j / sides;
            Vector3 d = { std::cos(phi) * std::cos(theta), std::sin(phi), std::cos(phi) * std::sin(theta) }, p = shape.Point(d),
                    n = shape.Normal(d);
            float variation = 0.91f + 0.09f * std::sin(p.x * 23 + p.z * 13 + shape.seed) * std::sin(p.y * 19 + shape.seed);
            Color colour = r3d::Shade(WHITE, variation);
            float lichen = std::max(0.0f, n.y - 0.45f) *
                           std::clamp(std::sin(p.x * 24 + shape.seed) + std::sin(p.z * 21 - shape.seed) - 0.8f, 0.0f, 1.0f);
            colour = r3d::Mix(colour, Color{ 152, 164, 120, 255 }, lichen * 0.40f);
            points.push_back({ p, n, colour, { j / (float)sides, i / (float)rings } });
        }
    r3d::MB mb;
    auto tri = [&](int a, int b, int c) {
        if (Vector3LengthSqr(Vector3CrossProduct(Vector3Subtract(points[b].p, points[a].p), Vector3Subtract(points[c].p, points[a].p))) <
            1e-14f)
            return;
        for (int k : { a, b, c }) {
            const auto& v = points[k];
            mb.p.insert(mb.p.end(), { v.p.x, v.p.y, v.p.z });
            mb.n.insert(mb.n.end(), { v.n.x, v.n.y, v.n.z });
            mb.c.insert(mb.c.end(), { v.c.r, v.c.g, v.c.b, 255 });
            mb.t.insert(mb.t.end(), { v.uv.x, v.uv.y });
        }
    };
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < sides; ++j) {
            int a = i * (sides + 1) + j, b = a + sides + 1;
            tri(a, b, b + 1);
            tri(a, b + 1, a + 1);
        }
    return LoadModelFromMesh(mb.Build());
}

Model Faults(const Geology& shape) {
    r3d::MB mb;
    for (int side = 0; side < 2; ++side)
        for (int k = 0; k < 48; ++k) {
            auto p = [&](float t, float w) {
                float phi = -0.85f + t * 1.65f, theta = shape.Fault(phi) + PI * side + w;
                Vector3 d = { std::cos(phi) * std::cos(theta), std::sin(phi), std::cos(phi) * std::sin(theta) };
                return Vector3Add(shape.Point(d), Vector3Scale(shape.Normal(d), 0.001f));
            };
            float t = k / 48.0f, u = (k + 1) / 48.0f, width = 0.003f + 0.002f * std::sin(k * 0.8f + shape.seed);
            Vector3 a = p(t, -width), b = p(u, -width), c = p(u, width), d = p(t, width);
            mb.Quad(a, b, c, d, WHITE);
            mb.Quad(d, c, b, a, WHITE);
        }
    return LoadModelFromMesh(mb.Build());
}

Model Quartz() {
    r3d::MB mb;
    const float ys[] = { 0, 0.035f, 0.65f, 0.82f, 0.995f }, rs[] = { 0.82f, 1.0f, 0.86f, 0.64f, 0.008f };
    auto ring = [&](int i, int j) {
        float angle = (j / 2) * 2 * PI / 6 + (j % 2 ? 0.055f : -0.055f);
        return Vector3{ std::cos(angle) * rs[i] + 0.07f * ys[i] * ys[i], ys[i], std::sin(angle) * rs[i] };
    };
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 12; ++j) {
            Vector3 a = ring(i, j), b = ring(i, (j + 1) % 12), c = ring(i + 1, (j + 1) % 12), d = ring(i + 1, j);
            Color tint = r3d::Shade(WHITE, (j % 2 ? 0.94f : 0.56f) + 0.06f * r3d::H(i, j, 17));
            mb.Quad(a, d, c, b, tint);
        }
    for (int j = 0; j < 12; ++j) {
        mb.Tri({ 0, 0, 0 }, ring(0, j), ring(0, (j + 1) % 12), WHITE);
        mb.Tri({ 0.07f, 1, 0 }, ring(4, (j + 1) % 12), ring(4, j), WHITE);
    }
    return LoadModelFromMesh(mb.Build());
}
}

void Renderer::BuildGolemModels() {
    constexpr int size = 1024;
    for (int kind = 0; kind < 2; ++kind) {
        Image albedo = GenImageColor(size, size, WHITE), normal = GenImageColor(size, size, WHITE);
        auto* pixels = (Color*)albedo.data;
        auto* normals = (Color*)normal.data;
        std::vector<float> heights(size * size);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                float u = x / (float)size, v = y / (float)size;
                // Integer-period noise tiles without a visible edge.
                auto noise = [&](int period, int seed) {
                    int ix = (int)(u * period), iy = (int)(v * period);
                    float a = u * period - ix, b = v * period - iy;
                    a = a * a * (3 - 2 * a);
                    b = b * b * (3 - 2 * b);
                    auto h = [&](int i, int j) { return r3d::H((i + period) % period, (j + period) % period, seed); };
                    return h(ix, iy) * (1 - a) * (1 - b) + h(ix + 1, iy) * a * (1 - b) + h(ix, iy + 1) * (1 - a) * b +
                           h(ix + 1, iy + 1) * a * b;
                };
                float broad = noise(8, 91), grain = noise(128, 47), fine = r3d::H(x, y, 903), mineral = noise(64, 109);
                if (kind == 0) {
                    float mica = std::max(0.0f, (mineral - 0.73f) * 3.4f), pit = std::max(0.0f, (0.20f - fine) * 2);
                    float bedding = std::sin(2 * PI * (v * 13 + u * 3) + broad * 1.3f);
                    pixels[y * size + x] = r3d::Shade(r3d::Mix(Color{ 232, 228, 218, 255 }, Color{ 190, 183, 170, 255 }, broad * 0.55f),
                                                      0.75f + 0.18f * grain + 0.10f * fine + 0.15f * mica - 0.12f * pit);
                    heights[y * size + x] = 0.065f * grain + 0.012f * fine + 0.025f * mica - 0.05f * pit + 0.008f * bedding;
                } else {
                    float band = 0.5f + 0.5f * std::sin(2 * PI * (v * 29 + u * 5) + broad * 1.5f);
                    float inclusion = std::pow(std::max(0.0f, 0.51f - grain), 2.0f) * 2;
                    pixels[y * size + x] = r3d::Shade(r3d::Mix(Color{ 211, 227, 237, 255 }, WHITE, 0.4f + 0.4f * broad),
                                                      0.83f + 0.11f * band - inclusion * 0.20f);
                    heights[y * size + x] = 0.007f * band + 0.003f * fine + inclusion * 0.025f;
                }
            }
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                auto h = [&](int a, int b) { return heights[((b + size) % size) * size + (a + size) % size]; };
                Vector3 n = Vector3Normalize({ (h(x - 1, y) - h(x + 1, y)) * 2.4f, (h(x, y - 1) - h(x, y + 1)) * 2.4f, 1 });
                normals[y * size + x] = { r3d::U8((n.x * .5f + .5f) * 255), r3d::U8((n.y * .5f + .5f) * 255),
                                          r3d::U8((n.z * .5f + .5f) * 255), (unsigned char)(kind == 0 ? 225 : 68) };
            }
        golemTextures[kind][0] = LoadTextureFromImage(albedo);
        golemTextures[kind][1] = LoadTextureFromImage(normal);
        UnloadImage(albedo);
        UnloadImage(normal);
        for (auto& t : golemTextures[kind]) {
            GenTextureMipmaps(&t);
            SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_4X);
            SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
        }
    }
    for (int i = 0; i < 10; ++i) {
        Geology shape(i);
        golemRock[i] = GeologicalRock(shape);
        golemFault[i] = Faults(shape);
        auto& material = golemRock[i].materials[0];
        material.shader = lit;
        material.maps[MATERIAL_MAP_DIFFUSE].texture = golemTextures[0][0];
        material.maps[MATERIAL_MAP_NORMAL].texture = golemTextures[0][1];
        golemFault[i].materials[0].shader = lit;
    }
    golemQuartz = Quartz();
    golemQuartz.materials[0].shader = lit;
    golemQuartz.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = golemTextures[1][0];
    golemQuartz.materials[0].maps[MATERIAL_MAP_NORMAL].texture = golemTextures[1][1];
    locMineralGlow = GetShaderLocation(lit, "mineralGlow");
}

void Renderer::UnloadGolemModels() {
    for (auto& model : golemRock) {
        model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = {};
        model.materials[0].maps[MATERIAL_MAP_NORMAL].texture = {};
        UnloadModel(model);
        model = {};
    }
    for (auto& model : golemFault) {
        UnloadModel(model);
        model = {};
    }
    golemQuartz.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = {};
    golemQuartz.materials[0].maps[MATERIAL_MAP_NORMAL].texture = {};
    UnloadModel(golemQuartz);
    golemQuartz = {};
    for (auto& pair : golemTextures)
        for (auto& texture : pair) {
            UnloadTexture(texture);
            texture = {};
        }
}

bool Renderer::CheckGolemModels() {
    int checked = 0, bad = 0;
    auto check = [&](const Model& model) {
        for (int m = 0; m < model.meshCount; ++m) {
            const Mesh& mesh = model.meshes[m];
            for (int i = 0; i < mesh.vertexCount; ++i) {
                Vector3 p = { mesh.vertices[i * 3], mesh.vertices[i * 3 + 1], mesh.vertices[i * 3 + 2] },
                        n = { mesh.normals[i * 3], mesh.normals[i * 3 + 1], mesh.normals[i * 3 + 2] };
                ++checked;
                if (!std::isfinite(Vector3LengthSqr(p)) || !std::isfinite(Vector3LengthSqr(n)) || Vector3LengthSqr(n) < 0.85f ||
                    Vector3LengthSqr(n) > 1.15f)
                    ++bad;
            }
        }
    };
    for (const auto& model : golemRock) check(model);
    for (const auto& model : golemFault) check(model);
    check(golemQuartz);
    for (int type = 0; type < 10; ++type) {
        Geology shape(type);
        for (int i = 0; i < 720; ++i) {
            Vector3 d = Vector3Normalize({ std::cos(i * 0.73f), std::sin(i * 1.13f), std::sin(i * 0.37f) });
            Vector3 a = shape.Point(d), b = shape.Point(d);
            ++checked;
            if (Vector3Distance(a, b) > 1e-7f || Vector3Length(a) < 0.2f || Vector3Length(a) > 0.8f) ++bad;
        }
    }
    if (FILE* f = std::fopen("golem-check.txt", "w")) {
        std::fprintf(f,
                     "10 geological rock shapes, aligned mineral faults and beveled quartz\n%d geometry/determinism checks, %d failures\n",
                     checked, bad);
        std::fclose(f);
    }
    return bad == 0;
}
