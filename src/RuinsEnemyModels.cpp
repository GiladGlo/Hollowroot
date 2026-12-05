// Persistent sculpted meshes and relief materials for the inhabitants of Ruins Deep.
#include "R3DInternal.h"

namespace {
// Closed ring surfaces with numerical smooth normals. +X is the creature's face.
Model Sculpt(int type) {
    r3d::MB mb;
    auto shape = [&](float u, float a) {
        float y = u - 0.5f, x = std::cos(a), z = std::sin(a), rx = 0.5f, rz = 0.5f, cx = 0;
        if (type == 0) { // cut armour: rounded arrises, tapered waist, broad upper chest
            float f = 0.74f + 0.26f * std::sin(PI * u * 0.88f);
            rx *= f;
            rz *= f;
            x = std::copysign(std::pow(std::fabs(x), 0.32f), x);
            z = std::copysign(std::pow(std::fabs(z), 0.32f), z);
            float cap = std::min(1.0f, 0.72f + std::min(u, 1 - u) * 7);
            rx *= cap;
            rz *= cap;
        } else if (type == 1) { // continuous troll torso: pelvis, belly, rib cage, trapezius and neck
            const float rr[] = { 0.28f, 0.36f, 0.40f, 0.47f, 0.49f, 0.46f, 0.43f, 0.38f, 0.28f, 0.15f };
            float t = u * 9;
            int i = std::min(8, (int)t);
            float f = t - i;
            float p0 = rr[std::max(0, i - 1)], p1 = rr[i], p2 = rr[i + 1], p3 = rr[std::min(9, i + 2)];
            rx = 0.5f * ((2 * p1) + (-p0 + p2) * f + (2 * p0 - 5 * p1 + 4 * p2 - p3) * f * f + (-p0 + 3 * p1 - 3 * p2 + p3) * f * f * f);
            rz = rx * (0.83f + 0.26f * u);
            cx = -0.12f * u * u + 0.07f * std::sin(PI * u);
            float scapula = 0.035f * std::exp(-std::pow((u - 0.72f) * 8, 2.0f)) * std::cos(a * 2);
            rx += scapula;
        } else if (type == 2) { // muscle/fleshy limb, full ends overlap the joint rather than pinching to a point
            rx = 0.33f + 0.17f * std::pow(std::sin(PI * u), 0.8f);
            rz = rx * 0.88f;
            cx = 0.035f * std::sin(PI * u);
        } else if (type == 3) { // continuous brow, temples, cheeks and jaw
            float f = std::pow(std::max(0.0001f, std::sin(PI * u)), 0.42f);
            rx = 0.5f * f;
            rz = 0.46f * f;
            cx = 0.1f * (1 - u) + 0.05f * std::exp(-std::pow((u - 0.28f) * 8, 2.0f));
            if (x > 0) rx *= 0.85f + 0.18f * std::cos(u * PI * 3);
        } else if (type == 4) { // aged haft/club with asymmetric knots
            rx = 0.20f + 0.27f * u * u;
            rz = rx * (0.9f + 0.06f * std::sin(a * 3 + u * 5));
            cx = 0.06f * std::sin(u * 3);
            rx += 0.025f * std::sin(a * 7 + u * 13);
        } else if (type == 5) { // tapered tusk / claw, rooted at bottom
            rx = rz = 0.5f * std::pow(std::max(0.001f, 1 - u), 0.7f);
            cx = 0.32f * u * u;
        } else { // rounded stone helm / pointed goblin cranium
            float f = std::min(1.0f, 0.68f + std::min(u, 1 - u) * 2.8f);
            x = std::copysign(std::pow(std::fabs(x), 0.55f), x);
            z = std::copysign(std::pow(std::fabs(z), 0.55f), z);
            rx *= f;
            rz *= f;
            cx = 0.04f * std::sin(u * PI);
        }
        float wear =
            type == 0 || type == 6 ? 0.006f * std::sin(a * 13 + u * 17) * std::sin(a * 7 - u * 21) : 0.002f * std::sin(a * 9 + u * 25);
        return Vector3{ cx + x * (rx + wear), y, z * (rz + wear) };
    };
    constexpr int rings = 32, sides = 48;
    auto emit = [&](float u, float a) {
        Vector3 p = shape(u, a);
        Vector3 du = Vector3Subtract(shape(std::min(1.0f, u + 0.0005f), a), shape(std::max(0.0f, u - 0.0005f), a));
        Vector3 da = Vector3Subtract(shape(u, a + 0.001f), shape(u, a - 0.001f));
        Vector3 n = Vector3Normalize(Vector3CrossProduct(du, da));
        mb.p.insert(mb.p.end(), { p.x, p.y, p.z });
        mb.n.insert(mb.n.end(), { n.x, n.y, n.z });
        mb.c.insert(mb.c.end(), { 255, 255, 255, 255 });
        mb.t.insert(mb.t.end(), { a / (2 * PI), u });
    };
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < sides; ++j) {
            float u = i / (float)rings, v = (i + 1) / (float)rings, a = j * 2 * PI / sides, b = (j + 1) * 2 * PI / sides;
            emit(u, a);
            emit(v, a);
            emit(v, b);
            emit(u, a);
            emit(v, b);
            emit(u, b);
        }
    for (int side : { 0, 1 })
        for (int j = 0; j < sides; ++j) {
            Vector3 c = { 0, side - 0.5f, 0 }, a = shape((float)side, j * 2 * PI / sides), b = shape((float)side, (j + 1) * 2 * PI / sides);
            if (side == 0) std::swap(a, b);
            mb.Tri(c, b, a, WHITE);
        }
    // Caps have no UVs in MB::Tri; extend the existing complete surface coordinates.
    mb.t.resize(mb.p.size() / 3 * 2, 0);
    return LoadModelFromMesh(mb.Build());
}
}

void Renderer::BuildRuinsEnemyModels() {
    // Four tileable materials: limestone, weathered hide, split timber, worn leather.
    constexpr int n = 512;
    for (int kind = 0; kind < 6; ++kind) {
        Image colour = GenImageColor(n, n, WHITE), detail = GenImageColor(n, n, WHITE);
        auto* pixels = (Color*)colour.data;
        auto* normals = (Color*)detail.data;
        std::vector<float> height(n * n);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                float u = x / (float)n, v = y / (float)n;
                // Integer periods keep all noise continuous at the texture seam.
                auto noise = [&](float fx, float fy, int period, int seed) {
                    int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
                    float a = fx - ix, b = fy - iy;
                    a = a * a * (3 - 2 * a);
                    b = b * b * (3 - 2 * b);
                    auto h = [&](int i, int j) { return r3d::H((i + period) % period, (j + period) % period, seed); };
                    float h0 = h(ix, iy), h1 = h(ix + 1, iy), h2 = h(ix, iy + 1), h3 = h(ix + 1, iy + 1);
                    return h0 + (h1 - h0) * a + (h2 - h0) * b + (h0 - h1 - h2 + h3) * a * b;
                };
                float broad = noise(u * 8, v * 8, 8, 31 + kind), grain = r3d::H(x, y, 57 + kind),
                      fine = noise(u * 64, v * 64, 64, 71 + kind);
                float relief = 0, value = 1;
                if (kind == 0) {
                    float seam = std::fabs(std::sin(2 * PI * (u * 3 + v * 2) + std::sin(2 * PI * v * 3) * 0.7f));
                    float crack = std::max(0.0f, 1 - seam * 52);
                    relief = 0.14f * broad + 0.07f * fine + 0.035f * grain - crack * 0.25f;
                    value = (0.72f + 0.24f * broad + 0.10f * fine) * (1 - 0.55f * crack);
                    Color c = r3d::Shade(WHITE, value);
                    if (broad < 0.31f) c = r3d::Mix(c, Color{ 140, 151, 116, 255 }, 0.24f);
                    pixels[y * n + x] = c;
                } else if (kind == 1) {
                    float folds = std::pow(0.5f + 0.5f * std::sin(2 * PI * v * 9 + std::sin(u * 2 * PI * 3) * 2.7f + broad * 5), 18.0f) *
                                  (0.3f + 0.7f * broad);
                    float pores = grain < 0.12f ? 0.15f : 0;
                    relief = 0.11f * broad + 0.08f * fine - folds * 0.055f - pores;
                    pixels[y * n + x] =
                        r3d::Shade(Color{ 237, 229, 211, 255 }, 0.75f + 0.17f * broad + 0.10f * fine - folds * 0.055f - pores * 0.3f);
                } else if (kind == 2) {
                    float rings = 0.5f + 0.5f * std::sin(u * 2 * PI * 28 + 2 * std::sin(v * 2 * PI * 2) + broad * 4);
                    relief = 0.18f * rings + 0.06f * fine;
                    pixels[y * n + x] = r3d::Shade(Color{ 190, 157, 112, 255 }, 0.45f + 0.30f * rings + 0.17f * broad);
                } else if (kind == 4) {
                    float pit = std::max(0.0f, 0.34f - fine) * 1.4f;
                    relief = 0.09f * fine - pit;
                    Color bronze =
                        r3d::Mix(Color{ 185, 143, 79, 255 }, Color{ 64, 108, 87, 255 }, std::clamp((0.53f - broad) * 4, 0.0f, 0.8f));
                    pixels[y * n + x] = r3d::Shade(bronze, 0.77f + 0.25f * grain - pit);
                } else if (kind == 5) {
                    float strand = 0.5f + 0.5f * std::sin(u * 2 * PI * 110 + std::sin(v * 2 * PI * 9) * 1.8f + broad * 4);
                    float clump = noise(u * 32, v * 8, 32, 141);
                    relief = 0.065f * strand + 0.05f * fine;
                    pixels[y * n + x] = r3d::Shade(Color{ 228, 220, 198, 255 }, 0.54f + 0.22f * strand + 0.15f * clump + 0.07f * fine);
                } else {
                    relief = 0.06f * fine + 0.025f * grain;
                    pixels[y * n + x] = r3d::Shade(Color{ 185, 164, 130, 255 }, 0.60f + 0.20f * broad + 0.12f * fine);
                }
                height[y * n + x] = relief;
            }
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                auto h = [&](int a, int b) { return height[((b + n) % n) * n + (a + n) % n]; };
                Vector3 norm = Vector3Normalize({ (h(x - 1, y) - h(x + 1, y)) * 2.2f, (h(x, y - 1) - h(x, y + 1)) * 2.2f, 1 });
                normals[y * n + x] = { r3d::U8((norm.x * .5f + .5f) * 255), r3d::U8((norm.y * .5f + .5f) * 255),
                                       r3d::U8((norm.z * .5f + .5f) * 255),
                                       (unsigned char)(kind == 4   ? 95
                                                       : kind == 1 ? 220
                                                                   : 235) };
            }
        ruinsEnemyTextures[kind][0] = LoadTextureFromImage(colour);
        ruinsEnemyTextures[kind][1] = LoadTextureFromImage(detail);
        UnloadImage(colour);
        UnloadImage(detail);
        for (auto& t : ruinsEnemyTextures[kind]) {
            GenTextureMipmaps(&t);
            SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_4X);
            SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
        }
    }
    for (int i = 0; i < 9; ++i) {
        ruinsEnemyMesh[i] = Sculpt(i == 7 ? 3 : i == 8 ? 0 : i);
        int material = i == 8 ? 4 : i == 1 || i == 2 || i == 3 || i == 7 ? 1 : i == 4 ? 2 : 0;
        auto& m = ruinsEnemyMesh[i].materials[0];
        m.shader = lit;
        m.maps[MATERIAL_MAP_DIFFUSE].texture = ruinsEnemyTextures[material][0];
        m.maps[MATERIAL_MAP_NORMAL].texture = ruinsEnemyTextures[material][1];
    }
}

void Renderer::UnloadRuinsEnemyModels() {
    for (auto& m : ruinsEnemyMesh)
        if (m.meshCount) {
            m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = {};
            m.materials[0].maps[MATERIAL_MAP_NORMAL].texture = {};
            UnloadModel(m);
            m = {};
        }
    for (auto& pair : ruinsEnemyTextures)
        for (auto& t : pair) {
            UnloadTexture(t);
            t = {};
        }
}
