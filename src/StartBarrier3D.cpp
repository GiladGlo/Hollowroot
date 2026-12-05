// Stone formations at the closed end of the road. Positions are relative to the collision boundary.
#include "R3DInternal.h"

namespace {
using namespace r3d;

struct Outcrop {
    MB& terrain;
    Vector3 origin;
    int seed;
    bool forest;
    bool masonry;

    // Eight unequal corners describe two broad joint faces and their chipped ends.
    // The rings describe the buried foot, recessed fracture and weathered shoulder.
    void Block(Vector3 foot, Vector3 size, float lean, float dip, float yaw, Color stone, int id, bool dressed = false, float pitch = 0) {
        const Vector2 profile[] = { { -.76f, -1 }, { .62f, -1 }, { 1, -.67f }, { 1, .61f },
                                    { .66f, 1 },   { -.69f, 1 }, { -1, .71f }, { -1, -.59f } };
        const int rows = dressed || size.y < .65f ? 3 : 6;
        Vector3 ring[6][8];
        Vector3 center = Vector3Add(origin, foot);
        const float angle = cosf(yaw), turn = sinf(yaw);
        for (int k = 0; k < 8; ++k) {
            const float chip = H(seed + id, k, 13);
            float x = profile[k].x * (.96f + .07f * chip), z = profile[k].y * (.97f + .05f * H(seed + id, k, 14));
            if (!dressed) {
                x += .19f * (H(seed + id, k, 93) - .5f);
                z += .26f * (H(seed + id, k, 94) - .5f);
            }
            for (int row = 0; row < rows; ++row) {
                const float seam = .24f + .25f * H(seed + id, 4, 91) + (.14f - .24f * H(seed + id, 5, 91)) * x + .10f * z + .09f * chip;
                const float strata[] = { 0, seam, seam + .029f, seam + .074f, .82f, 1 };
                const float t = rows == 3 ? (row == 0 ? 0.f : row == 1 ? .81f : 1.f) : strata[row];
                const float bevel = row == rows - 1         ? (dressed ? .95f : .78f + .15f * chip)
                                    : rows == 6 && row == 2 ? .90f + .08f * chip
                                    : rows == 6 && row == 3 ? .98f
                                                            : 1.f;
                float px = x * size.x * .5f * bevel + t * lean, pz = z * size.z * .5f * bevel;
                if (!dressed) {
                    px += size.x * .11f * t * (H(seed + id, k, 21) - .58f);
                    pz += size.z * .14f * t * (H(seed + id, k, 22) - .50f);
                }
                float py = t * (size.y + dip * x + (chip - .5f) * size.y * (dressed ? .06f : .25f));
                float tiltedX = cosf(pitch) * px - sinf(pitch) * py;
                ring[row][k] =
                    Vector3Add(center, { angle * tiltedX - turn * pz, sinf(pitch) * px + cosf(pitch) * py, turn * tiltedX + angle * pz });
            }
        }
        auto face = [&](Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color tint) {
            Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
            // Sample weathering in world space so patches cross mesh edges. Broad faces get
            // a few more samples; chips and the narrow lips of joints stay single quads.
            int nx = std::clamp((int)std::ceil(Vector3Distance(b, c) / .48f), 1, dressed ? 2 : 5);
            int ny = std::clamp((int)std::ceil(Vector3Distance(a, b) / .52f), 1, dressed ? 2 : 5);
            if (size.y < .65f || masonry || n.z < -.35f || n.x < -.45f) nx = ny = 1;
            if (!forest) {
                nx = std::min(nx, 2);
                ny = std::min(ny, 2);
            }
            auto point = [&](float u, float v) { return Vector3Lerp(Vector3Lerp(a, d, u), Vector3Lerp(b, c, u), v); };
            for (int iy = 0; iy < ny; ++iy)
                for (int ix = 0; ix < nx; ++ix) {
                    float u = ix / (float)nx, v = iy / (float)ny, uu = (ix + 1) / (float)nx, vv = (iy + 1) / (float)ny;
                    Vector3 p[] = { point(u, v), point(u, vv), point(uu, vv), point(uu, v) };
                    Vector3 normals[4];
                    Color colours[4];
                    Vector2 uv[4];
                    for (int j = 0; j < 4; ++j) {
                        const Vector3 q = Vector3Subtract(p[j], origin);
                        const float grain = FBM(q.x * 1.4f + q.z * .77f, q.y * 1.16f, seed + 18);
                        const float streak = FBM(q.x * 2.2f + q.z * 1.65f, q.y * .65f, seed + 26);
                        float exposure = std::clamp(q.y * .55f, 0.f, 1.f);
                        Color col = Shade(tint, (.76f + .19f * exposure) * (.70f + .57f * grain + .09f * streak));
                        float moss =
                            forest ? std::clamp((grain + .20f * streak + .28f * std::max(0.f, n.y) - .59f) * 3.1f, 0.f, .84f) : 0.f;
                        colours[j] = Mix(col, Shade(Color{ 102, 117, 63, 255 }, .66f + .55f * streak), moss);
                        // Shear each exposure along its bedding. Shared world coordinates keep
                        // texture scale coherent on the connected faces of a single formation.
                        float horizontal = std::max(.001f, std::sqrt(n.x * n.x + n.z * n.z));
                        float along = std::fabs(n.y) > .7f ? q.z : (q.x * n.z - q.z * n.x) / horizontal;
                        float across = std::fabs(n.y) > .7f ? q.x : q.y;
                        uv[j] = { along * .34f + .16f * across, across * .23f + along * (dressed ? .014f : dip * .11f) + id * .035f };
                        Vector3 rounded = Vector3Scale(Vector3Normalize(Vector3Subtract(p[j], center)), dressed ? .08f : .52f);
                        normals[j] = Vector3Normalize(Vector3Add(n, rounded));
                    }
                    GQuad(terrain, p, normals, uv, colours);
                }
        };
        for (int k = 0; k < 8; ++k) {
            int next = (k + 1) % 8;
            for (int row = 0; row < rows - 1; ++row)
                face(ring[row][k], ring[row + 1][k], ring[row + 1][next], ring[row][next],
                     Shade(stone, (rows == 6 && row == 1 ? .72f : .94f) + .07f * H(seed + id, k, 29)));
        }
        // A convex cap can be triangulated as three quads without a central spike.
        for (int k = 1; k <= 5; k += 2) face(ring[rows - 1][0], ring[rows - 1][k + 2], ring[rows - 1][k + 1], ring[rows - 1][k], stone);
    }
};
}

void Renderer::BuildStartBarrier(MB& terrain, MB& props, const world::Level& L) {
    const int region = world::Region(L.depth);
    const int seed = (int)(L.seed % 100003u) * 17 + L.depth;
    Outcrop rock{ terrain, { (float)L.apron, (float)(L.h - L.surf[L.apron]), -1.50f }, seed, region == 0, region == 2 };
    // Project the dressing onto the exposed surface of this particular seeded rock.
    auto contact = [&](float x, float y, float offset) {
        Vector3 at = Vector3Add(rock.origin, { x, y, -3.0f });
        for (size_t i = 0; i < terrain.p.size(); i += 9) {
            const float* a = terrain.p.data() + i;
            float bx = a[3] - a[0], by = a[4] - a[1], cx = a[6] - a[0], cy = a[7] - a[1];
            float det = bx * cy - by * cx;
            if (std::fabs(det) < 1e-6f) continue;
            float dx = at.x - a[0], dy = at.y - a[1];
            float u = (dx * cy - dy * cx) / det, v = (bx * dy - by * dx) / det;
            if (u >= 0 && v >= 0 && u + v <= 1) at.z = std::max(at.z, a[2] + u * (a[5] - a[2]) + v * (a[8] - a[2]));
        }
        at.z += offset;
        return at;
    };
    const float split = H(seed, 7, 11) - .5f;
    const Color granite = { 169, 172, 166, 255 }, basalt = { 132, 149, 159, 255 }, limestone = { 173, 158, 135, 255 };
    Color stone = region == 0 ? granite : region == 1 ? basalt : limestone;

    // Interlocking bedrock runs back into the bank. Its tall end stays on the impassable side.
    rock.Block({ -3.28f, -.23f, -1.85f }, { 4.62f, 4.7f + .48f * split, 3.72f }, -.41f, -.45f, .07f, stone, 1);
    rock.Block({ -1.30f, -.19f, -.65f }, { 2.50f, 3.58f + .40f * split, 3.12f }, -.22f, -.42f, -.05f, stone, 2);
    if (region == 0) {
        rock.Block({ -3.30f, -.18f, 1.19f }, { 3.90f, 3.28f, 1.48f }, .14f, -.62f, -.14f, granite, 3);
        rock.Block({ -1.12f, -.15f, 1.13f }, { 1.88f, 1.57f, 1.19f }, -.25f, -.59f, .08f, Shade(granite, .91f), 4);
        rock.Block({ -.19f, -.14f, 1.56f }, { 1.23f, .52f, 1.02f }, -.15f, -.20f, -.25f, granite, 5);
        if (L.depth <= 3) {
            // Locate the lip of each seeded joint from the front of the cliff.
            // Set the stems into the shelf where the upper face recedes.
            struct Pocket {
                float x, low, high, height;
                int cell;
            };
            static constexpr Pocket pockets[3][4] = { { { -1.89f, 1.85f, 2.88f, .34f, 7 },
                                                        { -.94f, .84f, 1.77f, .43f, 6 },
                                                        { -.72f, .43f, 1.22f, .25f, 7 },
                                                        { -.24f, .17f, .48f, .26f, 6 } },
                                                      // Taller, warm grass with a flowering pocket on the middle ledge.
                                                      { { -1.70f, 1.58f, 3.15f, .44f, 3 },
                                                        { -1.06f, .60f, 1.91f, .46f, 6 },
                                                        { -.79f, .54f, 1.52f, .34f, 3 },
                                                        { -.31f, .12f, .65f, .27f, 2 } },
                                                      // Low, cool-green cushions, spread along the shadowed shelves.
                                                      { { -2.04f, 1.57f, 3.22f, .30f, 7 },
                                                        { -1.48f, .94f, 2.08f, .27f, 2 },
                                                        { -.84f, .67f, 1.87f, .34f, 7 },
                                                        { -.42f, .16f, .71f, .25f, 7 } } };
            static constexpr Color tints[] = { { 159, 184, 127, 255 }, { 188, 185, 123, 255 }, { 152, 189, 161, 255 } };
            const float spread = L.depth == 3 ? 2.05f : 1.65f;
            for (const auto& pocket : pockets[L.depth - 1]) {
                const float step = .045f;
                Vector3 lower = contact(pocket.x, pocket.low, 0);
                Vector3 base = lower;
                float bestDrop = 0;
                for (float y = pocket.low + step; y <= pocket.high; y += step) {
                    Vector3 upper = contact(pocket.x, y, 0);
                    float drop = lower.z - upper.z;
                    if (drop > bestDrop && upper.z > rock.origin.z - 2.99f) {
                        bestDrop = drop;
                        base = { upper.x, y + rock.origin.y - step * .6f, upper.z + std::min(.095f, drop * .55f) };
                    }
                    lower = upper;
                }
                if (bestDrop > .02f)
                    GrassTuft(props, base, pocket.height, pocket.height * spread, pocket.cell, tints[L.depth - 1],
                              H(seed, pocket.cell, (int)(pocket.x * 100)) * PI);
            }
        } else {
            // The exposed root bends over the shoulder, forks and disappears into a vertical joint.
            const Vector3 fork = contact(-1.28f, 2.49f, .023f);
            Tube(props,
                 { contact(-2.39f, 3.66f, -.10f), contact(-2.13f, 3.48f, .012f), contact(-1.95f, 3.29f, .033f),
                   contact(-1.59f, 3.17f, .034f), contact(-1.42f, 2.86f, .023f), fork, contact(-1.06f, 2.27f, .018f),
                   contact(-.93f, 1.98f, .014f), contact(-.97f, 1.71f, -.028f) },
                 { .113f, .105f, .092f, .084f, .068f, .056f, .040f, .024f, .006f }, 7, Color{ 165, 142, 118, 255 }, 0, 255);
            Tube(props, { fork, contact(-1.47f, 2.36f, .017f), contact(-1.56f, 2.20f, .012f), contact(-1.78f, 2.07f, -.015f) },
                 { .045f, .031f, .018f, .005f }, 6, Color{ 159, 137, 113, 255 }, 0, 255);
        }
    } else if (region == 1) {
        // The displaced wedge exposes lighter freshly split stone below the darker bedding.
        rock.Block({ -2.16f, -.29f, .92f }, { 3.16f, 2.86f, 1.65f }, .51f, -.93f, -.10f, Shade(basalt, 1.14f), 3);
        rock.Block({ -.72f, -.22f, 1.45f }, { 1.78f, 1.24f, 1.03f }, -.30f, .43f, .12f, basalt, 4);
        for (int k = 0; k < 7; ++k) {
            const float t = k / 6.f;
            Vector3 at = contact(-2.64f + 1.67f * t + .10f * H(seed, k, 72), 1.12f + .57f * (1 - t) + .09f * sinf(t * 8), .020f);
            props.Prism(at, .048f + .034f * H(seed, k, 23), .012f, .09f + .22f * H(seed, k, 22), 5,
                        Mix(Color{ 101, 171, 188, 255 }, Color{ 177, 227, 221, 255 }, H(seed, k, 24)), -.09f + .19f * H(seed, k, 25));
        }
    } else {
        // Surviving courses taper into a ragged break in the facing.
        const Color ashlar = world::Underground(L.depth) ? Color{ 147, 148, 139, 255 } : Color{ 195, 177, 148, 255 };
        for (int course = 0; course < 4; ++course) {
            float left = -4.64f, edge = -.55f - .44f * course;
            for (int j = 0; left < edge - .14f; ++j) {
                float width = std::min(edge - left, j == 0 && course % 2 ? .63f : 1.12f + .23f * H(seed, course, j));
                rock.Block({ left + width * .5f, -.10f + course * .56f, 1.28f - .045f * course }, { width - .018f, .565f, .83f }, 0, .014f,
                           .012f * split, Shade(ashlar, .92f + .13f * H(seed, j, course + 32)), 20 + course * 6 + j, true);
                left += width;
            }
        }
        rock.Block({ -1.36f, .51f, 1.79f }, { 2.25f, .38f, .73f }, 0, -.025f, -.13f, ashlar, 53, true, -.50f);
        rock.Block({ -.09f, -.12f, 1.86f }, { .52f, .34f, .71f }, 0, -.09f, -.27f, ashlar, 54, true);
    }
    for (int k = 0; k < 6; ++k) {
        float s = .15f + .23f * H(seed, k, 62);
        rock.Block({ -.19f + .40f * H(seed, k, 60), -.05f, -1.9f + .63f * k }, { 1.4f * s, .68f * s, s }, .03f, -.04f, 2.f * H(seed, k, 63),
                   stone, 70 + k);
    }
}
