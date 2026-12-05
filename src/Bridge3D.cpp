#include "R3DInternal.h"

void Renderer::DebugBridgeCenter(Game& g, int index) {
    if (g.lvl.bridges.empty()) return;
    const auto& span = g.lvl.bridges[std::clamp(index, 0, (int)g.lvl.bridges.size() - 1)];
    g.pl.box.x = (span.x0 + span.x1 + 1) * 0.5f * world::TILE - g.pl.box.w * 0.5f;
    g.pl.box.y = span.row * (float)world::TILE - g.pl.box.h;
    g.pl.vel = {};
    g.pl.onGround = true;
    g.cam = { g.pl.box.x, g.pl.box.y };
}

namespace r3d {
namespace {
// One atlas: weathered timber, a narrow neutral strip for hardware, and braided rope.
void BoxUV(MB& mb, Vector3 at, Vector3 size, Color colour, int seed, bool fixed = false, bool post = false, float yaw = 0) {
    MB part;
    Matrix transform =
        MatrixMultiply(MatrixMultiply(MatrixScale(size.x, size.y, size.z), MatrixRotateY(yaw)), MatrixTranslate(at.x, at.y, at.z));
    part.BoxM(transform, colour, fixed ? 0 : 255);
    Matrix inv = MatrixInvert(transform);
    float offset = 0.03f + 0.43f * H(seed, 1), v = H(seed, 2) * 3;
    for (size_t i = 0; i < part.p.size() / 3; ++i) {
        Vector3 p = Vector3Transform({ part.p[i * 3], part.p[i * 3 + 1], part.p[i * 3 + 2] }, inv);
        int face = (int)i / 6;
        float u = face < 2 ? p.x : face < 4 ? p.z : p.x;
        float along = post ? p.y : face < 4 ? p.y : p.z;
        part.t.insert(part.t.end(), { offset + (u + 0.5f) * 0.18f, v + (along + 0.5f) * (post ? size.y : size.z) * 0.85f });
    }
    mb.p.insert(mb.p.end(), part.p.begin(), part.p.end());
    mb.n.insert(mb.n.end(), part.n.begin(), part.n.end());
    mb.c.insert(mb.c.end(), part.c.begin(), part.c.end());
    mb.t.insert(mb.t.end(), part.t.begin(), part.t.end());
}
void Rope(MB& mb, const std::vector<Vector3>& path, float radius, Color colour, bool fixed = false) {
    if (path.size() < 2) return;
    float length = 0;
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        Vector3 tangent = Vector3Normalize(Vector3Subtract(path[i + 1], path[i]));
        Vector3 ref = std::fabs(tangent.y) < 0.95f ? Vector3{ 0, 1, 0 } : Vector3{ 1, 0, 0 };
        Vector3 n = Vector3Normalize(Vector3CrossProduct(tangent, ref)), b = Vector3CrossProduct(tangent, n);
        float next = length + Vector3Distance(path[i], path[i + 1]);
        for (int k = 0; k < 10; ++k) {
            float a = k * 2 * PI / 10, aa = (k + 1) * 2 * PI / 10;
            Vector3 d0 = Vector3Add(Vector3Scale(n, std::cos(a)), Vector3Scale(b, std::sin(a))),
                    d1 = Vector3Add(Vector3Scale(n, std::cos(aa)), Vector3Scale(b, std::sin(aa)));
            Vector3 v0 = Vector3Add(path[i], Vector3Scale(d0, radius)), v1 = Vector3Add(path[i + 1], Vector3Scale(d0, radius)),
                    v2 = Vector3Add(path[i + 1], Vector3Scale(d1, radius)), v3 = Vector3Add(path[i], Vector3Scale(d1, radius));
            float u0 = 0.764f + 0.225f * k / 10, u1 = 0.764f + 0.225f * (k + 1) / 10;
            Color c = WithA(colour, fixed ? 0 : 255);
            PushV(mb, v0, d0, u0, length * 2.0f, c);
            PushV(mb, v3, d1, u1, length * 2.0f, c);
            PushV(mb, v2, d1, u1, next * 2.0f, c);
            PushV(mb, v0, d0, u0, length * 2.0f, c);
            PushV(mb, v2, d1, u1, next * 2.0f, c);
            PushV(mb, v1, d0, u0, next * 2.0f, c);
        }
        length = next;
    }
}
void Hardware(MB& mb, Vector3 at, Vector3 size, Color colour, bool fixed = false) {
    size_t first = mb.p.size() / 3;
    mb.BoxAt(at, size, colour, 0, fixed ? 0 : 255);
    for (size_t i = first; i < mb.p.size() / 3; ++i) mb.t.insert(mb.t.end(), { 0.735f, 0.5f });
}
void Plank(MB& mb, Vector3 center, float width, float length, Color colour, int seed, bool wornDeck) {
    float x0 = center.x - width * 0.5f, x1 = center.x + width * 0.5f, z0 = center.z - length * 0.5f, z1 = center.z + length * 0.5f;
    float c0 = 0.015f + H(seed, 15) * 0.045f, c1 = 0.015f + H(seed, 16) * 0.06f;
    Vector2 outline[8] = { { x0 + c0, z0 }, { x0, z0 + c0 * 1.7f }, { x0, z1 - c1 }, { x0 + c1, z1 },
                           { x1 - c0, z1 }, { x1, z1 - c0 * 2 },    { x1, z0 + c1 }, { x1 - c1, z0 } };
    size_t first = mb.p.size() / 3;
    for (int k = 0; k < 8; ++k) {
        auto p = outline[k], q = outline[(k + 1) % 8];
        Vector3 a = { p.x, center.y + 0.0425f, p.y }, b = { q.x, center.y + 0.0425f, q.y };
        mb.Tri({ center.x, center.y + 0.044f, center.z }, a, b, wornDeck ? Mix(colour, { 210, 170, 110, 255 }, 0.24f) : colour);
        mb.Quad(a, { p.x, center.y - 0.0425f, p.y }, { q.x, center.y - 0.0425f, q.y }, b, Shade(colour, 0.77f));
        mb.Tri({ center.x, center.y - 0.0425f, center.z }, { q.x, center.y - 0.0425f, q.y }, { p.x, center.y - 0.0425f, p.y },
               Shade(colour, 0.66f));
    }
    float u0 = 0.03f + 0.43f * H(seed, 1), v0 = H(seed, 2) * 3;
    for (size_t i = first; i < mb.p.size() / 3; ++i) {
        float x = mb.p[i * 3], z = mb.p[i * 3 + 2];
        mb.t.insert(mb.t.end(), { u0 + (x - x0) / width * 0.18f, v0 + (z - z0) * 0.85f });
    }
}
}

void BuildBridge(MB& mb, float xa, float xb, float top, int region, bool cave, int seed, std::vector<Vector3>& glowsOut, bool wornDeck,
                 float gap0, float gap1) {
    const float a = xa - 0.4f, b = xb + 0.4f, length = b - a, zc = -0.15f;
    const bool forest = region == 0, mine = region == 1;
    const Color wood = forest ? Color{ 177, 143, 98, 255 } : mine ? Color{ 120, 112, 103, 255 } : Color{ 144, 124, 101, 255 };
    const Color cord = forest ? Color{ 184, 164, 115, 255 } : mine ? Color{ 147, 149, 141, 255 } : Color{ 177, 157, 127, 255 };
    const int boards = std::max(3, (int)std::ceil(length / (forest ? .30f : mine ? .32f : .39f)));
    const int repairStart = 1 + (int)(H(seed, 37) * std::max(1, boards - 5));
    auto boundary = [&](int i) {
        const float jitter = (i == 0 || i == boards) ? 0.f : (H(seed, i, 43) - .5f) * (forest ? .47f : mine ? .28f : .06f);
        return a + length * (i + jitter) / boards;
    };
    for (int i = 0; i < boards; ++i) {
        int key = (int)((uint32_t)seed + (uint32_t)i * 7919u);
        float left = boundary(i), right = boundary(i + 1), x = (left + right) * .5f, width = right - left - .022f;
        float boardLength = 1.89f + 0.13f * H(key, 3), z = zc + (H(key, 4) - 0.5f) * 0.055f, y = top - 0.038f + (H(key, 5) - 0.5f) * 0.008f;
        bool repair = mine ? H(key, 29) < .16f : !forest && i >= repairStart && i < repairStart + 3;
        if (forest) {
            boardLength += .28f * (H(key, 17) - .5f);
            z += .14f * (H(key, 18) - .5f);
        } else if (!mine) {
            boardLength = repair ? 1.95f + .14f * H(key, 17) : 2.10f;
        }
        // Whole boards remain under the walking line; wear removes small corners and end splinters.
        Color c = Shade(repair ? (mine ? Color{ 201, 173, 133, 255 } : Color{ 178, 137, 90, 255 }) : wood, 0.83f + 0.24f * H(key, 6));
        Plank(mb, { x, y, z }, width, boardLength, c, key, wornDeck);
        for (int side : { -1, 1 }) {
            float end = z + side * (boardLength * 0.5f - 0.08f);
            BoxUV(mb, { x + width * 0.28f, top - 0.003f, end }, { width * 0.22f, 0.012f, 0.12f }, Shade(c, 0.67f), key + side);
            Hardware(mb, { x, top + 0.006f, zc + side * 0.67f }, { region == 2 ? .064f : .027f, 0.012f, region == 2 ? .055f : .030f },
                     region == 2 ? Color{ 166, 133, 76, 255 } : Color{ 58, 61, 56, 255 });
        }
        if (H(key, 8) < 0.4f) {
            float split = zc + (H(key, 9) - 0.5f) * 1.3f;
            Hardware(mb, { x + width * 0.15f, top + 0.005f, split }, { 0.007f, 0.003f, 0.24f + 0.20f * H(key, 10) }, { 65, 58, 46, 255 });
        }
    }
    for (int side : { -1, 1 }) {
        float z = zc + side * 0.96f;
        const float sag = forest ? (side == (H(seed, 51) < .5f ? 1 : -1) ? .50f : .27f) : mine ? .23f : .14f;
        auto railHeight = [&](float u) { return top + 1.02f - sag * std::sin(u * PI); };
        // Thick bearing ropes and thinner hand ropes share the moving deck's deflection.
        std::vector<Vector3> lower, upper, upper2;
        const bool gapSide = side == 1 && gap1 > gap0; // front rail broken over the golem's way down
        auto inGap = [&](float x) { return gapSide && x > gap0 && x < gap1; };
        int segments = std::max(24, (int)std::ceil(length * 6));
        for (int i = 0; i <= segments; ++i) {
            float u = i / (float)segments, x = a + length * u;
            lower.push_back({ x, top - 0.12f, zc + side * 0.70f });
            if (inGap(x)) continue;
            (gapSide && x >= gap1 ? upper2 : upper).push_back({ x, railHeight(u), z });
        }
        Rope(mb, lower, 0.042f, Shade(cord, 0.82f));
        if (upper.size() > 1) Rope(mb, upper, 0.027f, cord);
        if (upper2.size() > 1) Rope(mb, upper2, 0.027f, cord);
        if (gapSide) { // snapped rope ends dangle into the pit; a crystal lamp on each stub post
            for (float gx : { gap0, gap1 }) {
                const float u = (gx - a) / length, hy = railHeight(u), dir = gx == gap0 ? 1.f : -1.f;
                float post = forest ? .155f : mine ? .19f : .24f;
                BoxUV(mb, { gx, top + 0.33f, z }, { post, 1.42f, post }, Shade(wood, 0.70f), seed + (int)(gx * 31), true, true);
                std::vector<Vector3> tail;
                for (int k = 0; k <= 8; ++k) {
                    float t = k / 8.f;
                    tail.push_back({ gx + dir * 0.25f * t, hy - 1.6f * t * t - 0.2f * t, z + 0.05f * std::sin(t * 5) });
                }
                Rope(mb, tail, 0.024f, Shade(cord, 0.9f));
                Vector3 light = { gx, top + 1.13f, z };
                size_t first = mb.p.size() / 3;
                mb.Blob(light, { 0.09f, 0.13f, 0.09f }, { 135, 224, 240, 255 }, 0, seed + (int)(gx * 13), 4, 7);
                for (size_t i = first; i < mb.p.size() / 3; ++i) mb.t.insert(mb.t.end(), { 0.735f, 0.5f });
                glowsOut.push_back(light);
            }
        }
        for (float x = a + 0.55f; x < b - 0.25f; x += forest ? .48f + .18f * H(seed, (int)(x * 97)) : mine ? .64f : .80f) {
            if (inGap(x)) continue;
            float u = (x - a) / length;
            Vector3 upperPoint = { x, railHeight(u), z }, bottom = { x, top - 0.10f, zc + side * 0.70f };
            Rope(mb, { upperPoint, Vector3Lerp(upperPoint, bottom, 0.5f), bottom }, 0.014f, Shade(cord, 0.93f));
            // Binding loops close around the edge boards instead of ending in bare intersections.
            std::vector<Vector3> loop;
            for (int k = 0; k <= 16; ++k) {
                float t = k * 2 * PI / 16;
                loop.push_back({ x + 0.060f * std::cos(t), top - 0.055f + 0.075f * std::sin(t), zc + side * 0.70f });
            }
            Rope(mb, loop, 0.009f, Shade(cord, 0.85f));
        }
        for (float x : { a, b }) {
            float post = forest ? .155f : mine ? .19f : .24f;
            Color metal = region == 2 ? Color{ 167, 134, 78, 255 } : Color{ 80, 83, 81, 255 };
            BoxUV(mb, { x, top + 0.33f, z }, { post, 1.42f, post }, Shade(wood, 0.77f), seed + (int)(x * 17), true, true);
            Hardware(mb, { x, top + 0.96f, z }, { post + .02f, mine ? .14f : .055f, post + .02f }, metal, true);
            Hardware(mb, { x, top - 0.22f, z }, { post + .02f, mine ? .12f : .07f, post + .02f }, metal, true);
            std::vector<Vector3> binding;
            for (int k = 0; k <= 50; ++k) {
                float t = k * 6 * PI / 50;
                binding.push_back({ x + (post * .66f) * std::cos(t), top + 0.90f + 0.12f * k / 50, z + (post * .66f) * std::sin(t) });
            }
            Rope(mb, binding, 0.012f, cord, true);
            if (cave) {
                Vector3 light = { x, top + 1.13f, z };
                size_t first = mb.p.size() / 3;
                mb.Blob(light, { 0.075f, 0.11f, 0.075f }, { 135, 224, 240, 255 }, 0, seed + (int)x, 4, 7);
                for (size_t i = first; i < mb.p.size() / 3; ++i) mb.t.insert(mb.t.end(), { 0.735f, 0.5f });
                glowsOut.push_back(light);
            }
        }
    }
}
} // namespace r3d

void Renderer::BuildBridgeTextures() {
    constexpr int w = 1024, h = 512;
    Image albedo = GenImageColor(w, h, WHITE), normal = GenImageColor(w, h, WHITE);
    auto* c = (Color*)albedo.data;
    auto* n = (Color*)normal.data;
    std::vector<float> height(w * h), rough(w * h, 0.87f);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float u = x / (float)w, v = y / (float)h, grain = r3d::H(x, y, 181);
            if (u < 0.72f) {
                float warp = std::sin(v * 2 * PI * 2) * 0.9f + std::sin(v * 2 * PI * 5) * 0.24f;
                float fibre = 0.5f + 0.5f * std::sin(u * 2 * PI * 110 + warp),
                      broad = 0.5f + 0.5f * std::sin(u * 2 * PI * 13 + std::sin(v * 2 * PI) * 0.4f);
                float fissure = std::pow(std::max(0.0f, 0.5f + 0.5f * std::sin(u * 2 * PI * 23 + warp * 0.33f)), 32.0f);
                float knot = std::exp(-std::pow((u - 0.19f) / 0.025f, 2.0f) - std::pow((v - 0.53f) / 0.08f, 2.0f));
                float tone = 0.70f + 0.15f * fibre + 0.10f * broad + 0.04f * grain - 0.22f * fissure - 0.18f * knot;
                c[y * w + x] = r3d::Shade(Color{ 230, 224, 209, 255 }, tone);
                height[y * w + x] = 0.05f * fibre + 0.10f * broad - 0.14f * fissure - 0.08f * knot + 0.025f * grain;
            } else if (u > 0.755f) {
                float angle = (u - 0.755f) / 0.245f * 2 * PI;
                float braid = 0.5f + 0.5f * std::sin(angle * 3 + v * 2 * PI * 14),
                      fibre = 0.5f + 0.5f * std::sin(angle * 29 - v * 2 * PI * 80);
                c[y * w + x] = r3d::Shade(Color{ 241, 233, 211, 255 }, 0.67f + 0.23f * braid + 0.08f * fibre);
                height[y * w + x] = 0.13f * braid + 0.025f * fibre;
                rough[y * w + x] = 0.97f;
            } else {
                c[y * w + x] = WHITE;
                height[y * w + x] = 0;
            }
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            auto sample = [&](int a, int b) { return height[((b + h) % h) * w + std::clamp(a, 0, w - 1)]; };
            Vector3 d = Vector3Normalize({ (sample(x - 1, y) - sample(x + 1, y)) * 1.4f, (sample(x, y - 1) - sample(x, y + 1)) * 1.4f, 1 });
            n[y * w + x] = { r3d::U8((d.x * .5f + .5f) * 255), r3d::U8((d.y * .5f + .5f) * 255), r3d::U8((d.z * .5f + .5f) * 255),
                             r3d::U8(rough[y * w + x] * 255) };
        }
    bridgeTexture = LoadTextureFromImage(albedo);
    bridgeNormal = LoadTextureFromImage(normal);
    UnloadImage(albedo);
    UnloadImage(normal);
    for (Texture2D* t : { &bridgeTexture, &bridgeNormal }) {
        GenTextureMipmaps(t);
        SetTextureFilter(*t, TEXTURE_FILTER_ANISOTROPIC_4X);
        SetTextureWrap(*t, TEXTURE_WRAP_REPEAT);
    }
}

Vector3 Renderer::BridgeOffsetAt(float x, float feet, bool grounded, bool flying) const {
    for (const auto& bridge : bridgeModels)
        if (bridge.motion.Supports(x, feet, grounded, flying)) {
            auto d = bridge.motion.Sample(x);
            return { 0, d.y, d.z };
        }
    return {};
}
float Renderer::BridgeSurfaceAt(float x, float referenceY) const {
    for (const auto& bridge : bridgeModels)
        if (x >= bridge.motion.a && x <= bridge.motion.b && std::fabs(referenceY - bridge.motion.top) < 0.35f)
            return bridge.motion.top + bridge.motion.Sample(x).y;
    return -10000;
}
void Renderer::UpdateBridges(const Game& g) {
    float dt = g.state == State::Playing ? std::min(frameDt, 0.10f) : 0;
    for (auto& bridge : bridgeModels) {
        auto& m = bridge.motion;
        m.Begin();
        float heroX = (g.pl.box.x + g.pl.box.w * 0.5f) / world::TILE, feet = levelRows - (g.pl.box.y + g.pl.box.h) / world::TILE;
        if (m.Supports(heroX, feet, g.pl.onGround && !g.pl.hanging)) m.Contact(0, heroX, 1);
        for (const auto& e : g.enemies)
            if (e.alive) {
                float x = (e.box.x + e.box.w * 0.5f) / world::TILE, y = levelRows - (e.box.y + e.box.h) / world::TILE;
                float mass = e.kind >= 5 ? 3.0f : e.kind == 4 ? 4.0f : e.kind == 0 || e.kind == 2 ? 0.65f : 1.0f;
                if (m.Supports(x, y, e.onGround, e.flying)) m.Contact(e.uid + 1, x, mass);
            }
        m.Step(dt);
    }
    auto Visual = [&](const world::Box& box, bool grounded, bool flying, Vector3 previous) {
        Vector3 target = BridgeOffsetAt((box.x + box.w * 0.5f) / world::TILE, levelRows - (box.y + box.h) / world::TILE, grounded, flying);
        if (grounded || flying) return target;
        return Vector3Scale(previous, std::exp(-dt * 24)); // blend off the deck at takeoff
    };
    playerBridgeOffset = Visual(g.pl.box, g.pl.onGround && !g.pl.hanging, false, playerBridgeOffset);
    std::unordered_map<int, bool> seen;
    for (const auto& e : g.enemies)
        if (e.alive) {
            seen[e.uid] = true;
            enemyBridgeOffsets[e.uid] = Visual(e.box, e.onGround, e.flying, enemyBridgeOffsets[e.uid]);
        }
    for (auto it = enemyBridgeOffsets.begin(); it != enemyBridgeOffsets.end();)
        if (!seen.count(it->first))
            it = enemyBridgeOffsets.erase(it);
        else
            ++it;
}
void Renderer::DrawBridges() {
    Shader shader = shadowPass ? depthSh : lit;
    const auto& locations = bridgeUniforms[shadowPass ? 1 : 0];
    float enabled = 1, disabled = 0;
    SetShaderValue(shader, locations.enabled, &enabled, SHADER_UNIFORM_FLOAT);
    if (!shadowPass) {
        float detail = 1, gloss = 0.08f;
        SetShaderValue(lit, locSurfaceDetail, &detail, SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit, locSurfaceGloss, &gloss, SHADER_UNIFORM_FLOAT);
    }
    for (auto& bridge : bridgeModels) {
        const auto& m = bridge.motion;
        if (m.b < cam.target.x - 46 || m.a > cam.target.x + 46) continue;
        Vector2 span = { m.a, m.b };
        Vector4 loads[rope_bridge::LoadCount]{};
        for (int i = 0; i < rope_bridge::LoadCount; ++i)
            loads[i] = { m.loads[i].x, m.loads[i].id < 0 ? 0 : m.loads[i].force, m.Radius(), 0 };
        SetShaderValue(shader, locations.span, &span, SHADER_UNIFORM_VEC2);
        SetShaderValueV(shader, locations.loads, loads, SHADER_UNIFORM_VEC4, rope_bridge::LoadCount);
        SetShaderValue(shader, locations.clock, &m.clock, SHADER_UNIFORM_FLOAT);
        SetShaderValue(shader, locations.sway, &m.sway, SHADER_UNIFORM_FLOAT);
        Part(bridge.model, MatrixIdentity(), WHITE);
    }
    SetShaderValue(shader, locations.enabled, &disabled, SHADER_UNIFORM_FLOAT);
    if (!shadowPass) {
        SetShaderValue(lit, locSurfaceDetail, &disabled, SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit, locSurfaceGloss, &disabled, SHADER_UNIFORM_FLOAT);
    }
}
