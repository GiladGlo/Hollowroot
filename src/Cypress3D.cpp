// Fine, alpha-tested cypress sprays. No opaque foliage hulls or oversized needle triangles.
#include "R3DInternal.h"

namespace r3d {
Image GenCypressSprays() {
    constexpr int w = 1024, h = 1024, cw = 256, ch = 512;
    Image image = GenImageColor(w, h, BLANK);
    auto* pixels = (Color*)image.data;
    for (int cell = 0; cell < 8; ++cell) {
        const int ox = (cell % 4) * cw, oy = (cell / 4) * ch;
        // Analytic coverage keeps the small needles antialiased before mipmaps are generated.
        auto Stroke = [&](Vector2 a, Vector2 b, float radius, Color colour) {
            float dx = b.x - a.x, dy = b.y - a.y, ll = dx * dx + dy * dy;
            if (ll < 0.001f) return;
            int x0 = std::max(3, (int)std::floor(std::min(a.x, b.x) - radius - 1)),
                x1 = std::min(cw - 4, (int)std::ceil(std::max(a.x, b.x) + radius + 1));
            int y0 = std::max(3, (int)std::floor(std::min(a.y, b.y) - radius - 1)),
                y1 = std::min(ch - 4, (int)std::ceil(std::max(a.y, b.y) + radius + 1));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    float t = std::clamp(((x + .5f - a.x) * dx + (y + .5f - a.y) * dy) / ll, 0.0f, 1.0f);
                    float ex = x + .5f - a.x - dx * t, ey = y + .5f - a.y - dy * t;
                    float coverage = std::clamp(radius * (1 - 0.62f * t) + 0.7f - std::sqrt(ex * ex + ey * ey), 0.0f, 1.0f);
                    if (coverage <= 0) continue;
                    Color& p = pixels[(y + oy) * w + x + ox];
                    float old = p.a / 255.0f, alpha = coverage + old * (1 - coverage);
                    float keep = old * (1 - coverage);
                    p = { U8((colour.r * coverage + p.r * keep) / alpha), U8((colour.g * coverage + p.g * keep) / alpha),
                          U8((colour.b * coverage + p.b * keep) / alpha), U8(alpha * 255) };
                }
        };
        float bend = (H(cell, 1, 92) - 0.5f) * 25;
        auto Stem = [&](float t) { return Vector2{ 128 + bend * t * t, 480 - 444 * t }; };
        for (int i = 0; i < 20; ++i) Stroke(Stem(i / 20.0f), Stem((i + 1) / 20.0f), 2.0f, { 69, 82, 48, 255 });
        for (int row = 0; row < 19; ++row)
            for (int sd : { -1, 1 }) {
                int key = cell * 1000 + row * 31 + sd;
                float u = 0.07f + row * 0.045f + 0.012f * H(key, 2), side = (float)sd;
                Vector2 base = Stem(u);
                float spread = (70 + 22 * H(key, 3)) * std::pow(std::sin(PI * (u + 0.04f)), 0.62f) * (1 - 0.37f * u);
                Vector2 tip = { base.x + side * spread, base.y - 38 - 40 * H(key, 4) };
                Stroke(base, tip, 1.5f, { 53, 83, 47, 255 });
                for (int twig = 0; twig < 9; ++twig) {
                    float t = 0.12f + twig * 0.095f;
                    Vector2 p = { base.x + (tip.x - base.x) * t, base.y + (tip.y - base.y) * t };
                    for (int flank : { -1, 1 }) {
                        float length = (15 + 15 * H(key, twig, 5)) * (1 - 0.45f * t);
                        Vector2 end = { p.x + side * length * (0.36f + flank * 0.35f), p.y - length * (0.85f - flank * 0.14f) };
                        Stroke(p, end, 1.2f, { 56, 89, 49, 255 });
                        for (int needle = 0; needle < 8; ++needle) {
                            float q = needle / 8.0f;
                            Vector2 root = { p.x + (end.x - p.x) * q, p.y + (end.y - p.y) * q };
                            float len = (5 + 5 * H(key, twig * 17 + needle, 7)) * (1 - 0.35f * q);
                            for (int ns : { -1, 1 }) {
                                Vector2 endNeedle = { root.x + ns * len * 0.68f + side * len * 0.20f, root.y - len * 0.75f };
                                float light = 0.70f + 0.22f * H(key, twig * 37 + needle, 8) + 0.18f * u;
                                Stroke(root, endNeedle, 1.7f, Shade({ 56, 88, 58, 255 }, light));
                            }
                        }
                    }
                }
            }
        // Short ascending shoots fill the tip with scale leaves rather than a solid triangular cap.
        for (int i = 0; i < 36; ++i) {
            float t = 0.83f + i * 0.004f;
            Vector2 p = Stem(t);
            float side = i % 2 ? 1.0f : -1.0f;
            Stroke(p, { p.x + side * (5 + 9 * H(cell, i, 12)), p.y - 12 - 7 * H(cell, i, 13) }, 1.8f, { 54, 84, 53, 255 });
        }
    }
    // Dilate RGB into transparent texels, keeping alpha unchanged. Mipmaps retain green edges.
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<Color> previous(pixels, pixels + w * h);
        for (int y = 1; y < h - 1; ++y)
            for (int x = 1; x < w - 1; ++x) {
                Color& p = pixels[y * w + x];
                if (p.a) continue;
                int rr = 0, gg = 0, bb = 0, count = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const Color q = previous[(y + dy) * w + x + dx];
                        if (q.g) {
                            rr += q.r;
                            gg += q.g;
                            bb += q.b;
                            ++count;
                        }
                    }
                if (count) p = { (unsigned char)(rr / count), (unsigned char)(gg / count), (unsigned char)(bb / count), 0 };
            }
    }
    return image;
}

void Cypress(TreeMB& tree, MB& sprays, Vector3 b, float h, int seed) {
    const float lean = (H(seed, 801) - 0.5f) * h * 0.045f;
    auto Spine = [&](float u) { return Vector3{ b.x + lean * u * u, b.y + h * u, b.z + 0.012f * h * std::sin(u * 2.3f + seed) }; };
    std::vector<Vector3> points;
    std::vector<float> radii;
    for (int i = 0; i <= 11; ++i) {
        float u = i / 11.0f;
        points.push_back(Spine(u));
        radii.push_back(h * (0.014f * std::pow(1 - u, 1.1f) + 0.001f));
    }
    Tube(tree.bark, points, radii, 12, { 164, 155, 139, 255 }, 0);
    // Subtle buttress roots meet the soil, with no oversized star-shaped base.
    for (int i = 0; i < 4; ++i) {
        float a = i * PI * 0.5f + H(seed, 802);
        Vector3 root = { b.x + std::cos(a) * h * 0.045f, b.y - 0.035f, b.z + std::sin(a) * h * 0.045f };
        Vector3 middle = { b.x + std::cos(a) * h * 0.014f, b.y + h * 0.025f, b.z + std::sin(a) * h * 0.014f };
        Tube(tree.bark, { root, middle, Spine(0.07f) }, { h * 0.003f, h * 0.010f, h * 0.012f }, 7, { 148, 139, 122, 255 }, 0);
    }
    const int tiers = b.z > -18 ? 18 : 14;
    for (int tier = 0; tier < tiers; ++tier) {
        float u = 0.16f + 0.80f * tier / (tiers - 1);
        float profile = std::pow(std::sin(PI * (u - 0.07f) / 0.96f), 0.57f) * (1 - 0.27f * u);
        float radius = h * 0.105f * profile;
        Vector3 center = Spine(u);
        const int count = tier > tiers - 4 ? 5 : 8;
        for (int k = 0; k < count; ++k) {
            int key = tier * 31 + k;
            float a = k * 2 * PI / count + tier * 2.39996f + H(seed, key, 803) * 0.24f;
            Vector3 outward = { std::cos(a), 0, std::sin(a) };
            Vector3 tangent = { -std::sin(a), 0, std::cos(a) };
            float reach = radius * (0.58f + 0.43f * H(seed, key, 804));
            Vector3 p = Vector3Add(center, Vector3Scale(outward, reach));
            p.y += h * (H(seed, key, 805) - 0.5f) * 0.060f;
            if (k % 4 == 0 && tier % 3 == 0) {
                Vector3 from = Spine(u - 0.045f), mid = Vector3Lerp(from, p, 0.55f);
                Tube(tree.bark, { from, mid, p }, { h * 0.0035f, h * 0.002f, h * 0.0005f }, 5, { 142, 139, 115, 255 }, 0, 230);
            }
            float size = h * (0.057f + 0.020f * H(seed, key, 806)) * (0.72f + 0.28f * profile);
            float width = std::min(size * 0.58f, radius * 0.58f + h * 0.007f);
            float twist = (H(seed, key, 809) - 0.5f) * 0.85f;
            Vector3 U = Vector3Scale(Vector3Add(Vector3Scale(tangent, std::cos(twist)), Vector3Scale(outward, std::sin(twist))), width);
            Vector3 V = Vector3Add(Vector3{ 0, size, 0 }, Vector3Scale(outward, size * 0.16f));
            Vector3 normal = Vector3Normalize(Vector3Add(outward, { 0, 0.38f, 0 }));
            float shade = 0.75f + 0.17f * u + 0.10f * H(seed, key, 807);
            Color tint = WithA(Shade(WHITE, shade), (unsigned char)(242 - 35 * u));
            Card(sprays, p, U, V, (seed % 8 + 8 + key) % 8, tint, normal);
            // Interior sprays provide shaded depth without any opaque foliage mesh.
            if (k % 3 == 0) {
                Vector3 inside = Vector3Add(center, Vector3Scale(outward, reach * 0.35f));
                Card(sprays, inside, Vector3Scale(U, 0.95f), Vector3Scale(V, 1.08f), (key + 3) % 8, WithA(Shade(tint, 0.78f), 240), normal);
            }
        }
    }
}
} // namespace r3d
