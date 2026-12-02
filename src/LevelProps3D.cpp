// Hollowroot - level props: platforms (branches/treehouse/fungus), climb trees, moss, mushrooms, rocks, remains
#include "R3DInternal.h"

// ======================================================================== platforms: branch / treehouse ledge / shelf fungus
namespace r3d {
void Moss(MB& mb, TreeMB& tm, Vector3 a, Vector3 b, float zc, int seed);
// Buttress roots that grow out of the trunk and dive into the soil: they start inside the trunk (no seam), taper to a
// point, follow the terrain under them and stop short of a drop, so none of them hang in the air.
static void Buttresses(TreeMB& tm, Color bark, float tx, float tz, float trunkR, float ground, int n, int seed,
                       const std::function<float(float)>& groundAt) {
    for (int i = 0; i < n; ++i) {
        float a = 6.2832f * (i + 0.35f * H(seed, i, 3)) / n;
        Vector3 d = { std::cos(a), 0, std::sin(a) * 0.85f };
        float reach = trunkR * (2.1f + 0.9f * H(seed, i, 4));
        const float g0 = groundAt(tx);
        for (float r = trunkR * 1.05f; r <= reach; r += 0.1f)       // stop before the ground falls away (step or pit edge)
            if (groundAt(tx + d.x * r) < g0 - 0.25f) { reach = std::max(trunkR * 1.15f, r - 0.15f); break; }
        const float rise = trunkR * (1.6f + 0.8f * H(seed, i, 5)), thick = trunkR * (0.42f + 0.12f * H(seed, i, 6));
        const float wob = (H(seed, i, 7) - 0.5f) * 0.5f;
        std::vector<Vector3> pts; std::vector<float> rad;
        const int K = 8;
        for (int k = 0; k <= K; ++k) {
            float u = (float)k / K;
            float dist = trunkR * 0.3f + (reach - trunkR * 0.3f) * std::pow(u, 0.75f);
            float ang = a + wob * u * u;
            Vector3 dd = { std::cos(ang), 0, std::sin(ang) * 0.85f };
            float x = tx + dd.x * dist;
            float gy = std::min(ground, groundAt(x));
            if (gy < -5) gy = ground;
            float y = gy + rise * std::pow(1.0f - u, 2.2f) - 0.08f - 0.3f * u * u;   // high on the trunk, sinking into the soil at the tip
            pts.push_back({ x, y, tz + dd.z * dist });
            rad.push_back(thick * std::pow(1.0f - u, 1.15f) + 0.025f);
        }
        Tube(tm.bark, pts, rad, 8, bark, 0.0f);
    }
}

void BuildPlatformRun(MB& mb, TreeMB& tm, const Palette& pal, int xa, int xb, float top, float groundA, float groundB, float rowBottom, int seed,
                      std::vector<Vector3>& glowsOut, const std::function<float(float, float)>& groundUnder) {
    (void)rowBottom;
    const float len = (float)(xb - xa), mid = (xa + xb) * 0.5f;
    float ground = std::min(groundA, groundB);
    if (ground < -5) ground = std::max(groundA, groundB);
    if (ground < -5) ground = top - 4;
    const float kind = H(seed, 7);
    const Color bark = Shade(pal.trunk, 1.1f);

    auto Trunk = [&](float tx, float tz, float r, float above) {
        std::vector<Vector3> pts; std::vector<float> rad;
        const float ground = groundUnder(tx, r * 1.3f);              // the ground right under this trunk (ravine floor over a pit)
        float y0 = ground - 0.4f, y1 = top + above;
        for (int i = 0; i <= 6; ++i) {
            float t = i / 6.0f;
            pts.push_back({ tx + std::sin(t * 2.5f + seed) * 0.12f, y0 + (y1 - y0) * t, tz + std::cos(t * 2 + seed) * 0.06f });
            rad.push_back(r * (1.25f - 0.55f * t) * (i == 0 ? 1.2f : 1.0f));
        }
        Vector3 last = pts.back();                                 // carry the trunk up into the crown and taper it to a point
        pts.push_back({ last.x + 0.06f, y1 + 0.75f, tz }); rad.push_back(r * 0.4f);
        pts.push_back({ last.x - 0.04f, y1 + 1.5f, tz - 0.05f }); rad.push_back(r * 0.06f);
        Tube(tm.bark, pts, rad, 10, bark, 0.0f);
        for (int k = 0; k < 3; ++k) {                              // forks spreading into the canopy
            Vector3 a = pts[5], dir = { (k - 1) * 1.0f + (H(seed, k, 31) - 0.5f) * 0.4f, 1.0f, (H(seed, k, 32) - 0.5f) * 0.8f };
            Vector3 m = { a.x + dir.x * 0.6f, a.y + 0.7f, a.z + dir.z * 0.4f }, e = { a.x + dir.x * 1.3f, a.y + 1.5f + 0.3f * H(seed, k, 33), a.z + dir.z * 0.8f };
            Tube(tm.bark, { a, m, e }, { r * 0.38f, r * 0.24f, r * 0.05f }, 7, bark, 0.0f, 200);
            LeafClump(tm.leaf, pal, e, 0.8f, 1.1f, 12, k % 2, e, 1.4f, seed + 10 + k, false);
        }
        LeafClump(tm.leaf, pal, { pts[5].x, pts[5].y + 0.35f, tz + 0.35f }, 1.1f, 1.1f, 14, 0, { pts[5].x, y1 + 0.6f, tz }, 2.0f, seed + 20, false);   // hide the fork
        Buttresses(tm, bark, tx, tz, r * 1.2f, ground, 5, seed, [&](float x) { return groundUnder(x, 0.02f); });
        Vector3 crown = { pts.back().x, y1 + 0.6f, tz };             // canopy over the platform
        LeafClump(tm.leaf, pal, crown, 1.5f, 1.4f, 30, H(seed, 5) < 0.5f ? 0 : 1, crown, 2.0f, seed, false);
        LeafClump(tm.leaf, pal, { crown.x + 1.2f, crown.y - 0.6f, crown.z + 0.3f }, 1.0f, 1.2f, 14, 1, crown, 2.0f, seed + 1, false);
        LeafClump(tm.leaf, pal, { crown.x - 1.2f, crown.y - 0.5f, crown.z - 0.2f }, 1.0f, 1.2f, 14, 0, crown, 2.0f, seed + 2, false);
    };

    if (kind < 0.34f) {                                            // ---- thick mossy branch from a tree beside the path
        float side = H(seed, 8) < 0.5f ? -1.0f : 1.0f;
        {                                                          // grow the tree from the side that has solid ground
            float gl = groundUnder(xa - 0.45f, 0.55f), gr = groundUnder(xb + 0.45f, 0.55f);
            if (side < 0 && gl < -5 && gr > -5) side = 1.0f;
            else if (side > 0 && gr < -5 && gl > -5) side = -1.0f;
        }
        const float tx = side < 0 ? xa - 0.45f : xb + 0.45f, tz = -1.3f, dir = -side;
        Trunk(tx, tz, 0.42f, 3.6f);
        const float far = side < 0 ? xb + 0.4f : xa - 0.4f;
        std::vector<Vector3> pts; std::vector<float> rad;
        auto R = [&](float t) { return 0.28f - 0.12f * t; };
        pts.push_back({ tx, top - 0.35f, tz }); rad.push_back(0.3f);
        const int n = 6;
        for (int i = 0; i <= n; ++i) {
            float t = (float)i / n;
            float x = tx + dir * 0.5f + (far - tx - dir * 0.5f) * t;
            pts.push_back({ x, top - R(t) + 0.02f * std::sin(t * 3), -0.75f + 0.45f * std::min(1.0f, t * 3) - 0.1f * t });
            rad.push_back(R(t));
        }
        Tube(tm.bark, pts, rad, 10, bark, 0.0f);
        for (int k = 0; k < 2; ++k) {                              // twigs + leaves at the tip
            Vector3 tip = pts.back();
            Vector3 e = { tip.x + dir * 0.7f, tip.y + 0.5f + 0.3f * k, tip.z - 0.4f + 0.8f * k };
            Tube(tm.bark, { tip, e }, { 0.08f, 0.03f }, 5, bark, 0.0f, 200);
            LeafClump(tm.leaf, pal, e, 0.45f, 0.8f, 10, 0, e, 0.6f, seed * 3 + k, false);
        }
        Moss(mb, tm, { pts[1].x, top - 0.03f, 0 }, { pts.back().x, top - 0.03f, 0 }, -0.36f, seed);   // irregular moss cushions, sprigs and hanging strands
        for (int i = 0; i < 6; ++i)
            if (H(seed, i, 11) < 0.5f) {
                float x = pts[1].x + (pts.back().x - pts[1].x) * H(seed, i, 12);
                Blade2(mb, { x, top - 0.3f, -0.25f }, -(0.25f + 0.55f * H(seed, i, 13)), 0.03f, 0.02f, Shade(pal.grass[2], 0.6f), Shade(pal.grass[1], 0.7f));
            }
    } else if (kind < 0.67f) {                                     // ---- treehouse ledge built around a trunk
        float tx = mid + (H(seed, 8) - 0.5f) * len * 0.4f;
        const float tz = -2.05f;
        for (float c = xa + 0.5f; c < xb && groundUnder(tx, 0.62f) < -5; c += 1.0f) if (groundUnder(c, 0.62f) > -5) tx = c;   // trunk on solid ground if any
        Trunk(tx, tz, 0.48f, 4.0f);
        const Color wood = pal.wood;
        for (int b = 0; b < 5; ++b) {                              // deck boards with gaps and uneven ends
            float z = -1.62f + b * 0.47f;
            float e0 = xa - 0.08f + 0.12f * H(seed, b, 13), e1 = xb + 0.08f - 0.12f * H(seed, b, 14);
            mb.BoxAt({ (e0 + e1) / 2, top - 0.055f + 0.008f * (H(seed, b, 15) - 0.5f), z }, { e1 - e0, 0.11f, 0.43f }, Shade(wood, 0.82f + 0.3f * H(seed, b, 16)));
            for (float nx : { e0 + 0.1f, e1 - 0.1f }) mb.BoxAt({ nx, top + 0.001f, z }, { 0.03f, 0.01f, 0.03f }, { 70, 70, 76, 255 });   // nails
        }
        for (float jz : { -1.35f, 0.45f }) mb.BoxAt({ mid, top - 0.2f, jz }, { len + 0.1f, 0.16f, 0.12f }, Shade(wood, 0.6f));   // joists
        for (float bx : { xa + 0.35f, xb - 0.35f }) {               // diagonal braces into the trunk
            Tube(tm.bark, { { bx, top - 0.22f, -0.6f }, { tx + (bx < tx ? -0.3f : 0.3f), top - 1.7f, tz + 0.3f } }, { 0.07f, 0.07f }, 6, Shade(wood, 0.75f), 0.0f);
        }
        int posts = std::max(2, (int)(len / 1.2f) + 1);              // rope railing along the back edge
        Vector3 prev{};
        for (int k = 0; k < posts; ++k) {
            float px = xa + 0.15f + (len - 0.3f) * k / (posts - 1);
            mb.BoxAt({ px, top + 0.33f, -1.78f }, { 0.08f, 0.66f, 0.08f }, Shade(wood, 0.7f));
            Vector3 cur = { px, top + 0.6f, -1.78f };
            if (k > 0) {
                Vector3 m = Vector3Lerp(prev, cur, 0.5f); m.y -= 0.1f;
                Tube(tm.bark, { prev, m, cur }, { 0.018f, 0.018f, 0.018f }, 5, { 196, 172, 124, 255 }, 0.0f);
            }
            prev = cur;
        }
        Vector3 lp = { tx + 0.55f, top + 1.1f, tz + 0.45f };        // lantern hanging from the trunk
        Tube(tm.bark, { { tx + 0.3f, top + 1.45f, tz + 0.3f }, { lp.x, lp.y + 0.12f, lp.z } }, { 0.02f, 0.02f }, 4, { 80, 70, 60, 255 }, 0.0f);
        mb.BoxAt({ lp.x, lp.y, lp.z }, { 0.14f, 0.2f, 0.14f }, { 255, 214, 120, 255 });
        mb.BoxAt({ lp.x, lp.y + 0.12f, lp.z }, { 0.18f, 0.04f, 0.18f }, { 60, 50, 44, 255 });
        mb.BoxAt({ lp.x, lp.y - 0.12f, lp.z }, { 0.16f, 0.04f, 0.16f }, { 60, 50, 44, 255 });
        glowsOut.push_back(lp);
    } else {                                                       // ---- giant shelf fungus growing from a great trunk
        float tx = mid;
        const float tz = -2.0f;
        for (float c = xa + 0.5f; c < xb && groundUnder(tx, 0.78f) < -5; c += 1.0f) if (groundUnder(c, 0.78f) > -5) tx = c;
        Trunk(tx, tz, 0.6f, 4.2f);
        auto Shelf = [&](float cx, float cy, float cz, float rx, float rz, int sd) {
            const int rows = 7, cols = 14;
            GridSurf(mb, rows, cols,
                [&](int i, int j) {
                    float a = -1.75f + 3.5f * j / (cols - 1);
                    float f, y;
                    if (i <= 3) { f = i / 3.0f; y = cy + 0.035f * (1 - f * f); }                  // gently domed top
                    else if (i == 4) { f = 1.0f; y = cy - 0.09f; }                                   // rounded rim
                    else { f = i == 5 ? 0.85f : 0.25f; y = cy - 0.17f + 0.05f * (i - 5); }           // underside back to the trunk
                    float wob = 1.0f + 0.06f * std::sin(a * 5 + sd);
                    return Vector3{ cx + std::sin(a) * rx * f * wob, y, cz + std::cos(a) * rz * f * wob };
                },
                [&](int i, int) {
                    if (i >= 5) return Color{ 228, 214, 190, 255 };                                // pale gills
                    float f = i / 3.0f;
                    Color band = Mix(Color{ 232, 206, 150, 255 }, Color{ 150, 92, 52, 255 }, 0.5f + 0.5f * std::sin(f * 17 + sd));
                    return i == 4 ? Color{ 240, 226, 190, 255 } : Mix(band, Color{ 120, 70, 40, 255 }, (1 - f) * 0.4f);
                },
                [&](int) { return Vector3{ cx, cy - 0.08f, cz }; });
        };
        Shelf(mid, top, tz + 0.15f, len * 0.5f + 0.25f, 2.75f, seed);
        glowsOut.push_back({ mid, top - 0.2f, 0.4f });
        glowsOut.push_back({ mid - len * 0.35f, top - 0.2f, -0.2f });
        glowsOut.push_back({ mid + len * 0.35f, top - 0.2f, -0.2f });
        Shelf(tx + 0.2f, top + 1.4f, tz + 0.3f, 0.75f, 0.9f, seed + 1);         // smaller shelves further up the trunk
        Shelf(tx - 0.3f, top + 2.5f, tz + 0.3f, 0.55f, 0.7f, seed + 2);
        if (ground < top - 2.2f) Shelf(tx + 0.1f, top - 1.6f, tz + 0.3f, 0.6f, 0.8f, seed + 3);
    }
}

// ======================================================================== climbing tree: giant trunk, zig-zag branches, nest on top
void BuildClimbTree(MB& mb, TreeMB& tm, const Palette& pal, const world::Level& L, const world::ClimbTree& t, std::vector<MB>& crumbOut) {
    const float hh = (float)L.h;
    const float tx = t.cx + 0.5f, tz = -1.75f, crownY = hh - t.topRow + 2.6f;
    auto GroundAt = [&](float x) { int c = (int)std::floor(x); return (c >= 0 && c < L.w && L.surf[c] >= 0) ? hh - L.surf[c] : -9.6f; };
    float ground = hh - t.groundRow;                                  // lowest ground under the trunk, so it never floats
    for (float x = tx - 0.9f; x <= tx + 0.9f; x += 0.3f) { float gq = GroundAt(x); if (gq > -5) ground = std::min(ground, gq); }
    const int seed = t.cx * 977;
    const Color bark = Shade(pal.trunk, 1.05f);
    {   // trunk: thick, slightly twisting, tapering
        std::vector<Vector3> pts; std::vector<float> rad;
        for (int i = 0; i <= 12; ++i) {
            float u = i / 12.0f;
            pts.push_back({ tx + std::sin(u * 3.1f + seed) * 0.22f, ground - 0.5f + (crownY - ground + 0.5f) * u, tz + std::cos(u * 2.3f + seed) * 0.12f });
            rad.push_back(0.85f * (1.0f - 0.5f * u) * (i == 0 ? 1.25f : 1.0f));
        }
        Vector3 last = pts.back();                                   // climbing tree: run on into the canopy and taper away
        pts.push_back({ last.x + 0.08f, crownY + 1.1f, tz - 0.1f }); rad.push_back(0.18f);
        pts.push_back({ last.x - 0.05f, crownY + 2.0f, tz - 0.2f }); rad.push_back(0.04f);
        Tube(tm.bark, pts, rad, 14, bark, 0.0f);
        for (int k = 0; k < 4; ++k) {                                 // big forks under the crown
            Vector3 a = { last.x, crownY - 0.6f, tz }, dir = { (k < 2 ? -1.0f : 1.0f) * (0.8f + 0.5f * H(seed, k, 41)), 1.0f, (H(seed, k, 42) - 0.5f) * 0.8f };
            Vector3 m = { a.x + dir.x * 0.8f, a.y + 0.8f, a.z + dir.z * 0.4f }, e = { a.x + dir.x * 1.8f, a.y + 1.7f + 0.4f * H(seed, k, 43), a.z + dir.z * 0.9f };
            Tube(tm.bark, { a, m, e }, { 0.26f, 0.16f, 0.04f }, 8, bark, 0.0f, 200);
            LeafClump(tm.leaf, pal, e, 1.1f, 1.3f, 16, k % 2, e, 1.8f, seed + 60 + k, false);
        }
        Buttresses(tm, bark, tx, tz, 0.95f, hh - t.groundRow, 7, seed, GroundAt);     // buttress roots
        for (int i = 0; i < 14; ++i) {                                // ivy creeping up the trunk (thin vines with small leaf clusters)
            float y0 = ground + 0.3f + (crownY - ground - 2.0f) * H(seed, i, 5), a0 = -1.1f + 2.2f * H(seed, i, 6);
            std::vector<Vector3> vp; std::vector<float> vr;
            for (int k = 0; k <= 4; ++k) {
                float a = a0 + 0.35f * std::sin(k * 1.3f + i), rr = 0.85f * (1.0f - 0.5f * (y0 + k * 0.4f - ground) / (crownY - ground)) + 0.03f;
                vp.push_back({ tx + std::sin(a) * rr, y0 + k * 0.4f, tz + std::cos(a) * rr }); vr.push_back(0.025f);
            }
            Tube(tm.bark, vp, vr, 4, Shade(pal.grass[2], 0.55f), 0.0f);
            if (H(seed, i, 7) < 0.6f) LeafClump(tm.leaf, pal, vp[2], 0.25f, 0.35f, 4, 0, vp[2], 0.3f, seed + 50 + i, false);
        }
        Vector3 crown = { tx, crownY, tz - 0.3f };                    // canopy (behind the top branch, so the nest stays visible)
        LeafClump(tm.leaf, pal, crown, 2.6f, 1.7f, 46, 1, crown, 3.2f, seed, false);
        LeafClump(tm.leaf, pal, { tx - 2.2f, crownY - 0.8f, tz - 0.6f }, 1.6f, 1.5f, 22, 0, crown, 3.2f, seed + 1, false);
        LeafClump(tm.leaf, pal, { tx + 2.2f, crownY - 0.6f, tz - 0.6f }, 1.6f, 1.5f, 22, 0, crown, 3.2f, seed + 2, false);
        LeafClump(tm.leaf, pal, { tx, crownY + 1.4f, tz - 0.8f }, 1.8f, 1.6f, 22, 1, crown, 3.2f, seed + 3, false);
    }
    // branches: every platform run between the ground and the top row next to the trunk
    for (int row = t.topRow; row < t.groundRow; ++row)
        for (int x = t.cx - 7; x <= t.cx + 7; ++x) {
            if (L.At(x, row) != world::Platform || L.At(x - 1, row) == world::Platform) continue;
            int xe = x;
            while (L.At(xe + 1, row) == world::Platform) ++xe;
            int ci = -1;
            for (size_t k = 0; k < L.crumbles.size(); ++k) if (L.crumbles[k].x0 == x && L.crumbles[k].row == row) ci = (int)k;
            const bool rotten = ci >= 0;
            MB& bm = rotten ? crumbOut[ci] : tm.bark;
            const float top = hh - row, side = x > t.cx ? 1.0f : -1.0f;
            const float far = side > 0 ? xe + 1.35f : x - 0.35f;
            const int bs = seed + row * 31;
            const Color bc = rotten ? Color{ 92, 78, 66, 255 } : bark;
            std::vector<Vector3> pts; std::vector<float> rad;
            pts.push_back({ tx + side * 0.35f, top - 0.55f, tz + 0.2f }); rad.push_back(0.34f);
            const int n = 7;
            for (int i = 0; i <= n; ++i) {
                float u = (float)i / n, r = 0.27f - 0.13f * u;
                float xx = tx + side * 0.75f + (far - tx - side * 0.75f) * u;
                pts.push_back({ xx, top - r + 0.03f * std::sin(u * 4 + bs), -1.2f + 0.85f * std::min(1.0f, u * 2.5f) });
                rad.push_back(r);
            }
            const size_t branchStart=bm.p.size()/3;
            Tube(bm, pts, rad, 9, bc, 0.0f);
            if(L.depth==3) for(size_t v=branchStart;v<bm.p.size()/3;++v){
                const float sky=std::clamp((bm.n[3*v+1]-0.15f)*0.75f,0.0f,0.62f);
                Color edge=Mix({bm.c[4*v],bm.c[4*v+1],bm.c[4*v+2],255},{156,159,161,255},sky);
                bm.c[4*v]=edge.r;bm.c[4*v+1]=edge.g;bm.c[4*v+2]=edge.b;
            }
            Vector3 tip = pts.back();
            if (rotten) {                                              // dead twigs, a split in the wood, shelf of bracket fungus
                for (int k = 0; k < 3; ++k)
                    Tube(bm, { { tip.x - side * 0.3f * k, tip.y + 0.05f, tip.z }, { tip.x + side * (0.3f - 0.1f * k), tip.y + 0.45f + 0.15f * k, tip.z - 0.3f + 0.3f * k } }, { 0.05f, 0.015f }, 4, bc, 0.0f);
                Vector3 mid = pts[pts.size() / 2];
                bm.BoxAt({ mid.x, mid.y + 0.12f, mid.z + 0.05f }, { 0.5f, 0.025f, 0.05f }, { 40, 30, 24, 255 });
                bm.BoxAt({ mid.x - side * 0.3f, mid.y - 0.12f, mid.z + 0.18f }, { 0.3f, 0.05f, 0.2f }, { 200, 170, 120, 255 });
            } else {
                for (int k = 0; k < 2; ++k) {                          // twigs + leaves at the tip
                    Vector3 e = { tip.x + side * 0.6f, tip.y + 0.5f + 0.3f * k, tip.z - 0.5f + 0.9f * k };
                    Tube(tm.bark, { tip, e }, { 0.08f, 0.03f }, 5, bark, 0.0f, 200);
                    LeafClump(tm.leaf, pal, e, 0.5f, 0.85f, 12, k, e, 0.7f, bs + k, false);
                }
                Moss(mb, tm, { pts[2].x, top - 0.03f, 0 }, { tip.x, top - 0.03f, 0 }, -0.42f, bs);
            }
        }
    {   // nest on the top branch: rings of woven twigs
        Vector3 c = { t.cache.x / world::TILE, hh - t.topRow + 0.02f, -0.45f };
        for (int layer = 0; layer < 3; ++layer)
            for (int i = 0; i < 16; ++i) {
                float a0 = 6.2832f * (i + 0.3f * layer) / 16, a1 = a0 + 0.62f;
                float r = 0.42f + 0.08f * layer, y = c.y + 0.06f + 0.07f * layer;
                Tube(tm.bark, { { c.x + std::cos(a0) * r, y + 0.03f * H(i, layer, 20), c.z + std::sin(a0) * r * 0.75f },
                                { c.x + std::cos(a1) * r, y, c.z + std::sin(a1) * r * 0.75f } }, { 0.035f, 0.03f }, 4, Mix(bark, Color{ 170, 140, 90, 255 }, 0.4f * H(i, layer, 21)), 0.0f);
            }
        Ellipsoid(mb, { c.x, c.y + 0.07f, c.z }, { 0.4f, 0.05f, 0.3f }, { 92, 74, 50, 255 }, 4, 10);
    }
}

// ======================================================================== moss, mushrooms, rocks
// moss: irregular patches of tiny cushions along the top of a branch, a few sprigs, strands hanging underneath
void Moss(MB& mb, TreeMB& tm, Vector3 a, Vector3 b, float zc, int seed) {
    float len = std::fabs(b.x - a.x);
    int n = (int)(len * 70);
    for (int i = 0; i < n; ++i) {
        float u = H(seed, i, 1), x = a.x + (b.x - a.x) * u, y = a.y + (b.y - a.y) * u;
        float cover = VN(x * 2.6f, (float)(seed % 97), 77);
        if (cover < 0.38f) continue;
        float z = zc + (H(seed, i, 2) - 0.5f) * 0.36f * (0.5f + cover * 0.7f);
        float r = 0.02f + 0.03f * H(seed, i, 3), hh = r * (0.6f + 0.6f * H(seed, i, 4)) * (0.6f + cover);   // small domed cushions
        Color mc = Mix(Mix(Color{ 44, 64, 24, 255 }, Color{ 78, 104, 36, 255 }, H(seed, i, 5)), Color{ 112, 120, 52, 255 }, H(seed, i, 6) * 0.25f);
        Ellipsoid(mb, { x, y, z }, { r, hh, r }, mc, 3, 6, Shade(mc, 0.7f));
        if (H(seed, i, 7) < 0.16f) GrassTuft(tm.leaf, { x, y, z }, 0.05f + 0.05f * H(seed, i, 8), 0.09f, 7, { 76, 100, 44, 255 }, H(seed, i, 9) * 3);   // fuzzy sprigs
        if (H(seed, i, 10) < 0.03f)
            Blade2(mb, { x, y - 0.24f, z + 0.12f }, -(0.15f + 0.4f * H(seed, i, 11)), 0.02f, 0.012f, { 60, 82, 34, 255 }, { 110, 124, 56, 255 });
    }
}

// mushroom cap: domed (or conical) top, rounded rim, gills underneath back to the stem
void MushCap(MB& mb, Vector3 c, float R, float Hc, float stemR, Color top, Color gill, bool conical, int seed) {
    const int rows = 8, cols = 14;
    GridSurf(mb, rows, cols,
        [&](int i, int j) {
            float a = 6.2832f * j / cols, wob = 1.0f + 0.05f * std::sin(a * 3 + seed);
            float r, y;
            if (i <= 5) { float f = i / 5.0f; r = R * (conical ? f : std::sin(f * PI / 2)) * wob; y = conical ? Hc * std::pow(1 - f, 1.3f) : Hc * std::cos(f * PI / 2); }
            else if (i == 6) { r = R * 0.98f * wob; y = -0.1f * Hc; }
            else if (i == 7) { r = R * 0.55f; y = -0.16f * Hc; }
            else { r = stemR; y = -0.12f * Hc; }
            return Vector3{ c.x + std::cos(a) * r, c.y + y, c.z + std::sin(a) * r };
        },
        [&](int i, int) { return i <= 5 ? Mix(Shade(top, 0.82f), top, std::min(1.0f, i / 3.0f)) : gill; },
        [&](int) { return Vector3{ c.x, c.y - Hc * 0.3f, c.z }; });
}

// kinds: 0 fly agaric, 1 bolete, 2 cluster of slender caps, 3 chanterelle, 4 giant colourful
void BuildMushroom(MB& mb, Vector3 p, float s, int kind, int seed) {
    const Color cream = { 232, 222, 200, 255 };
    auto Stem = [&](Vector3 b, float h, float r0, float r1, Color c) {
        std::vector<Vector3> pts; std::vector<float> rad;
        for (int k = 0; k <= 4; ++k) { float t = k / 4.0f; pts.push_back({ b.x + 0.04f * h * std::sin(t * 2 + seed), b.y + h * t, b.z }); rad.push_back(r0 + (r1 - r0) * t); }
        Tube(mb, pts, rad, 8, c, 0.0f);
        return pts.back();
    };
    if (kind == 0) {                                         // fly agaric: red cap with white warts, skirt on the stem
        float h = 0.55f * s;
        Vector3 top = Stem(p, h, 0.09f * s, 0.06f * s, cream);
        Ellipsoid(mb, { p.x, p.y + 0.05f * s, p.z }, { 0.12f * s, 0.07f * s, 0.12f * s }, cream, 5, 8);
        Ellipsoid(mb, { top.x, top.y - 0.14f * s, top.z }, { 0.1f * s, 0.025f * s, 0.1f * s }, { 240, 234, 220, 255 }, 3, 10);
        Color red = H(seed, 1) < 0.7f ? Color{ 205, 40, 34, 255 } : Color{ 232, 120, 30, 255 };
        MushCap(mb, top, 0.3f * s, 0.18f * s, 0.06f * s, red, { 236, 226, 200, 255 }, false, seed);
        for (int k = 0; k < 9; ++k) {
            float a = H(seed, k, 2) * 6.28f, f = 0.2f + 0.65f * H(seed, k, 3);
            float r = 0.3f * s * std::sin(f * PI / 2), y = 0.18f * s * std::cos(f * PI / 2);
            Ellipsoid(mb, { top.x + std::cos(a) * r, top.y + y + 0.006f * s, top.z + std::sin(a) * r }, { 0.03f * s, 0.012f * s, 0.03f * s }, { 248, 246, 236, 255 }, 3, 6);
        }
    } else if (kind == 1) {                                  // bolete: fat stem, thick brown bun cap
        float h = 0.32f * s;
        Vector3 top = Stem(p, h, 0.12f * s, 0.1f * s, { 214, 196, 160, 255 });
        Ellipsoid(mb, { p.x, p.y + 0.1f * s, p.z }, { 0.14f * s, 0.12f * s, 0.14f * s }, { 214, 196, 160, 255 }, 5, 8);
        Color br = Mix(Color{ 120, 70, 36, 255 }, Color{ 160, 104, 52, 255 }, H(seed, 4));
        MushCap(mb, top, 0.28f * s, 0.2f * s, 0.09f * s, br, { 210, 190, 90, 255 }, false, seed);
    } else if (kind == 2) {                                  // cluster of slender pale bonnets
        int n = 3 + (int)(H(seed, 5) * 4);
        for (int k = 0; k < n; ++k) {
            Vector3 b = { p.x + (H(seed, k, 6) - 0.5f) * 0.3f * s, p.y, p.z + (H(seed, k, 7) - 0.5f) * 0.3f * s };
            float h = (0.25f + 0.35f * H(seed, k, 8)) * s;
            Vector3 top = Stem(b, h, 0.025f * s, 0.018f * s, { 226, 214, 188, 255 });
            MushCap(mb, top, (0.06f + 0.04f * H(seed, k, 9)) * s, 0.09f * s, 0.018f * s, Mix(Color{ 196, 160, 110, 255 }, Color{ 230, 214, 180, 255 }, H(seed, k, 10)),
                    { 220, 206, 180, 255 }, true, seed + k);
        }
    } else if (kind == 3) {                                  // chanterelles: golden funnels with wavy rims
        int n = 2 + (int)(H(seed, 11) * 3);
        for (int k = 0; k < n; ++k) {
            Vector3 b = { p.x + (H(seed, k, 12) - 0.5f) * 0.3f * s, p.y, p.z + (H(seed, k, 13) - 0.5f) * 0.3f * s };
            float h = (0.12f + 0.1f * H(seed, k, 14)) * s;
            Color gold = Mix(Color{ 238, 170, 40, 255 }, Color{ 250, 200, 80, 255 }, H(seed, k, 15));
            Vector3 top = Stem(b, h, 0.03f * s, 0.06f * s, gold);
            MushCap(mb, { top.x, top.y + 0.04f * s, top.z }, 0.11f * s, -0.04f * s, 0.05f * s, gold, Shade(gold, 0.85f), false, seed + k);   // inverted dome = funnel
        }
    } else {                                                 // giant colourful toadstool with spots, sometimes a smaller sibling
        const Color vivid[6] = { { 150, 70, 200, 255 }, { 220, 60, 140, 255 }, { 40, 170, 170, 255 }, { 240, 130, 30, 255 }, { 70, 110, 220, 255 }, { 230, 200, 40, 255 } };
        Color cap = vivid[(int)(H(seed, 16) * 6) % 6];
        for (int k = 0; k < (H(seed, 17) < 0.5f ? 2 : 1); ++k) {
            float ks = k ? 0.55f : 1.0f;
            Vector3 b = { p.x + k * 0.45f * s, p.y, p.z + k * 0.2f * s };
            float h = 0.75f * s * ks;
            Vector3 top = Stem(b, h, 0.13f * s * ks, 0.09f * s * ks, cream);
            MushCap(mb, top, 0.45f * s * ks, 0.26f * s * ks, 0.09f * s * ks, cap, Shade(cap, 1.35f), false, seed + k);
            for (int q = 0; q < 12; ++q) {
                float a = H(seed, q + k * 20, 18) * 6.28f, f = 0.15f + 0.7f * H(seed, q + k * 20, 19);
                float r = 0.45f * s * ks * std::sin(f * PI / 2), y = 0.26f * s * ks * std::cos(f * PI / 2);
                Ellipsoid(mb, { top.x + std::cos(a) * r, top.y + y + 0.006f * s, top.z + std::sin(a) * r }, { 0.04f * s * ks, 0.012f * s, 0.04f * s * ks }, { 250, 248, 236, 255 }, 3, 6);
            }
        }
    }
}

// rocks: boulders, flat slabs, stone clusters and standing stones in several stone types, with moss and lichen
// A weathered stone has a continuous surface with a few broad fracture planes.
static void ForestStone(MB& mb, Vector3 center, Vector3 radii, Color base, int seed) {
    constexpr int rings = 8, sides = 14;
    struct Point { Vector3 pos{}, normal{}; Color colour{}; bool fracture{}; };
    Point mesh[2 + (rings-1)*sides]{};
    const int south = 1 + (rings-1)*sides;
    const float phase = H(seed, 18)*2*PI;
    const Vector3 split = Vector3Normalize({std::cos(phase), 0.45f, std::sin(phase)});
    auto index = [&](int i, int j) { return i==0 ? 0 : i==rings ? south : 1+(i-1)*sides+j%sides; };
    for (int i=0; i<=rings; ++i) for (int j=0; j<((i==0||i==rings)?1:sides); ++j) {
        float latitude=PI*i/rings, azimuth=2*PI*j/sides+0.12f*(i%2);
        Vector3 u={std::sin(latitude)*std::cos(azimuth), std::cos(latitude), std::sin(latitude)*std::sin(azimuth)};
        float grain=FBM(u.x*1.6f+u.y*0.5f,u.z*1.6f-u.y,seed);
        auto shoulder=[](float x) { return std::copysign(std::pow(std::fabs(x),0.78f),x); };
        Vector3 q=Vector3Scale({shoulder(u.x),shoulder(u.y),shoulder(u.z)},0.88f+0.24f*grain);
        q.x+=0.21f*u.y*std::cos(phase);
        q.z+=0.18f*u.y*std::sin(phase);
        float cut=std::max(0.0f,Vector3DotProduct(q,split)-0.62f);
        q=Vector3Subtract(q,Vector3Scale(split,cut));
        const float crown=0.73f+0.29f*q.x-0.21f*q.z;
        const bool capped=q.y>crown;
        q.y=std::min(q.y,crown);
        Point& v=mesh[index(i,j)];
        v.pos=Vector3Add(center,Vector3Multiply(q,radii));
        v.fracture=cut>0 || capped;
        float bed=q.y+0.31f*q.x-0.19f*q.z+0.24f*grain;
        float vein=std::max(0.0f,1.0f-std::fabs(bed-0.05f)*4.3f);
        Color stone=Shade(base,0.83f+0.31f*grain+0.10f*q.y);
        stone=Mix(stone, {194,183,155,255},vein*0.78f);
        float moss=std::clamp((u.y+0.9f*grain-0.95f)*1.7f,0.0f,0.76f);
        const float crevice=std::max(0.0f,1.0f-std::fabs(bed+0.19f)*8.0f);
        stone=Mix(stone,{82,74,63,255},crevice*0.46f);
        stone=Mix(stone,{89,105,60,255},moss);
        const float flecks=FBM(q.x*5.2f+q.z*1.3f,q.y*5.2f-q.z,seed+31);
        const float lichen=std::clamp((flecks-0.58f)*3.4f,0.0f,0.63f);
        v.colour=Mix(stone,{172,172,133,255},lichen*std::clamp(u.y+0.58f,0.0f,1.0f));
    }
    // Share normals across the longitude seam and poles. Keep the chipped face planar.
    for (int pass=0; pass<2; ++pass) {
        auto triangle=[&](int a,int b,int c) {
            if(a==b||b==c||a==c)return;
            Vector3 area=Vector3CrossProduct(Vector3Subtract(mesh[b].pos,mesh[a].pos),Vector3Subtract(mesh[c].pos,mesh[a].pos));
            bool flat=mesh[a].fracture&&mesh[b].fracture&&mesh[c].fracture;
            for(int id : {a,b,c}) {
                Point& v=mesh[id];
                if(pass==0){v.normal=Vector3Add(v.normal,area);continue;}
                Vector3 normal=flat ? Vector3Normalize(area) : Vector3Normalize(Vector3Lerp(Vector3Normalize(v.normal),Vector3Normalize(area),0.14f));
                mb.p.insert(mb.p.end(),{v.pos.x,v.pos.y,v.pos.z});
                mb.n.insert(mb.n.end(),{normal.x,normal.y,normal.z});
                mb.c.insert(mb.c.end(),{v.colour.r,v.colour.g,v.colour.b,255});
            }
        };
        for(int i=0;i<rings;++i)for(int j=0;j<sides;++j){
            int a=index(i,j), b=index(i+1,j), c=index(i+1,j+1), d=index(i,j+1);
            triangle(a,d,c);triangle(a,c,b);
        }
    }
}

void BuildRock(MB& mb, TreeMB& tm, const Palette& pal, Vector3 p, float s, int seed, bool weathered) {
    const Color stones[5] = { { 150, 148, 140, 255 }, { 172, 150, 120, 255 }, { 92, 92, 98, 255 }, { 122, 130, 140, 255 }, { 140, 132, 118, 255 } };
    Color base = Mix(stones[(int)(H(seed, 1) * 5) % 5], pal.rock, 0.3f);
    float kind = H(seed, 2);
    auto Rock = [&](Vector3 c, Vector3 r, int sd) {
        if (weathered) { ForestStone(mb,c,r,base,sd); return; }
        mb.Blob(c, r, Shade(base, 0.9f + 0.2f * H(sd, 3)), 255, sd, 7, 12);
        if (H(sd, 4) < 0.75f)                                 // moss cushion on the top
            Ellipsoid(mb, { c.x + (H(sd, 5) - 0.5f) * r.x * 0.4f, c.y + r.y * 0.78f, c.z }, { r.x * (0.45f + 0.3f * H(sd, 6)), r.y * 0.22f, r.z * (0.45f + 0.3f * H(sd, 7)) },
                      Mix(Color{ 70, 100, 36, 255 }, Color{ 118, 140, 56, 255 }, H(sd, 8)), 4, 8);
        for (int k = 0; k < 4; ++k)                           // lichen spots on the front
            if (H(sd, k, 9) < 0.6f)
                Ellipsoid(mb, { c.x + (H(sd, k, 10) - 0.5f) * r.x * 1.2f, c.y + (H(sd, k, 11) - 0.3f) * r.y * 0.9f, c.z + r.z * 0.92f },
                          { r.x * 0.12f, r.y * 0.1f, 0.01f }, H(sd, k, 12) < 0.5f ? Color{ 200, 196, 150, 255 } : Color{ 170, 180, 120, 255 }, 3, 6);
    };
    if (kind < 0.4f) {                                       // boulder with a couple of smaller stones
        Rock({ p.x, p.y + 0.3f * s, p.z }, { 0.55f * s, 0.45f * s, 0.5f * s }, seed);
        for (int k = 0; k < 2; ++k) if (H(seed, k, 13) < 0.7f)
            Rock({ p.x + (k ? 1 : -1) * 0.55f * s, p.y + 0.1f * s, p.z + 0.2f * s }, { 0.2f * s, 0.16f * s, 0.18f * s }, seed + 7 + k);
    } else if (kind < 0.65f) {                               // flat slabs
        Rock({ p.x, p.y + 0.1f * s, p.z }, { 0.8f * s, 0.2f * s, 0.55f * s }, seed);
        Rock({ p.x + 0.3f * s, p.y + 0.28f * s, p.z - 0.1f * s }, { 0.45f * s, 0.14f * s, 0.35f * s }, seed + 3);
    } else if (kind < 0.85f) {                               // cluster of stones
        int n = 3 + (int)(H(seed, 14) * 3);
        for (int k = 0; k < n; ++k) {
            float r = (0.14f + 0.16f * H(seed, k, 15)) * s;
            Rock({ p.x + (H(seed, k, 16) - 0.5f) * 1.0f * s, p.y + r * 0.6f, p.z + (H(seed, k, 17) - 0.5f) * 0.6f * s }, { r * 1.2f, r, r }, seed + 11 + k);
        }
    } else {                                                 // standing stone
        Rock({ p.x, p.y + 0.6f * s, p.z }, { 0.28f * s, 0.7f * s, 0.26f * s }, seed);
        Rock({ p.x + 0.35f * s, p.y + 0.08f * s, p.z + 0.1f * s }, { 0.16f * s, 0.12f * s, 0.14f * s }, seed + 5);
    }
    for (int k = 0; k < 4; ++k)                               // grass growing around the base
        GrassTuft(tm.leaf, { p.x + (H(seed, k, 18) - 0.5f) * 1.2f * s, p.y, p.z + 0.35f * s * (H(seed, k, 19) - 0.3f) }, 0.15f + 0.15f * H(seed, k, 20), 0.3f, 2,
                  Shade(pal.grass[1], 1.3f), H(seed, k, 21) * 3);
}

// The remains of a fallen adventurer: a weathered skeleton slumped on its side, rusted helm, a sword driven into the
// ground, a cracked shield and a torn cloak, moss creeping over the bones. p = ground point, dir = which way it lies.
void BuildRemains(MB& mb, Vector3 p, float dir, int seed) {
    const Color bone = { 222, 212, 186, 255 }, boneDark = { 170, 158, 130, 255 }, rust = { 112, 70, 44, 255 }, iron = { 120, 116, 110, 255 };
    const Color cloth = { 74, 52, 46, 255 }, leather = { 96, 66, 40, 255 }, moss = { 92, 124, 52, 255 };
    auto P = [&](float x, float y, float z) { return Vector3{ p.x + dir * x, p.y + y, p.z + z }; };
    auto Bone = [&](Vector3 a, Vector3 b, float r) { Tube(mb, { a, Vector3Lerp(a, b, 0.5f), b }, { r * 1.25f, r * 0.8f, r * 1.2f }, 6, bone, 0.0f); Ellipsoid(mb, a, { r * 1.5f, r * 1.5f, r * 1.5f }, bone, 4, 6); Ellipsoid(mb, b, { r * 1.4f, r * 1.4f, r * 1.4f }, bone, 4, 6); };
    // torn cloak spread under the body
    for (int i = 0; i < 5; ++i) {
        float x = -0.55f + 0.24f * i;
        Ellipsoid(mb, P(x, 0.01f, -0.05f + 0.1f * H(seed, i, 1)), { 0.16f, 0.012f, 0.22f + 0.06f * H(seed, i, 2) }, Shade(cloth, 0.8f + 0.3f * H(seed, i, 3)), 3, 8);
    }
    // skull, lolled to one side, jaw dropped, dark eye sockets
    Vector3 sk = P(0.62f, 0.12f, 0.06f);
    Ellipsoid(mb, sk, { 0.11f, 0.1f, 0.095f }, bone, 8, 10);
    Ellipsoid(mb, P(0.66f, 0.06f, 0.07f), { 0.07f, 0.04f, 0.07f }, boneDark, 5, 8);               // upper jaw
    Ellipsoid(mb, P(0.68f, 0.0f, 0.06f), { 0.06f, 0.025f, 0.06f }, boneDark, 4, 6);               // dropped mandible
    for (float z : { 0.03f, 0.1f }) Ellipsoid(mb, P(0.71f, 0.13f, z + 0.03f), { 0.028f, 0.03f, 0.022f }, { 30, 26, 22, 255 }, 4, 6);
    Ellipsoid(mb, P(0.5f, 0.17f, -0.05f), { 0.14f, 0.09f, 0.13f }, rust, 6, 10);                 // rusted helm, knocked off
    // spine and ribcage
    std::vector<Vector3> sp; std::vector<float> sr;
    for (int i = 0; i <= 6; ++i) { float u = i / 6.0f; sp.push_back(P(0.5f - 0.62f * u, 0.07f + 0.03f * std::sin(u * 3), 0.04f)); sr.push_back(0.022f); }
    Tube(mb, sp, sr, 6, boneDark, 0.0f);
    for (int i = 0; i < 6; ++i) {
        float x = 0.42f - 0.06f * i, h = 0.12f - 0.012f * i;
        for (float side : { -1.0f, 1.0f }) {
            if (H(seed, i, side > 0 ? 7 : 8) < 0.18f) continue;      // a few ribs are broken off
            Tube(mb, { P(x, 0.08f, 0.04f), P(x - 0.02f, 0.08f + h, 0.04f + side * 0.09f), P(x - 0.05f, 0.04f + h * 0.4f, 0.04f + side * 0.15f) },
                 { 0.012f, 0.011f, 0.008f }, 5, bone, 0.0f);
        }
    }
    Ellipsoid(mb, P(-0.15f, 0.07f, 0.04f), { 0.11f, 0.06f, 0.13f }, bone, 6, 8);                // pelvis
    // arms: one flung out toward the satchel, one across the chest
    Bone(P(0.42f, 0.1f, 0.18f), P(0.3f, 0.03f, 0.42f), 0.018f);
    Bone(P(0.3f, 0.03f, 0.42f), P(0.14f, 0.02f, 0.58f), 0.015f);
    for (int k = 0; k < 4; ++k) Bone(P(0.14f, 0.02f, 0.58f), P(0.09f - 0.02f * k, 0.01f, 0.62f + 0.03f * k), 0.006f);   // finger bones
    Bone(P(0.42f, 0.1f, -0.1f), P(0.3f, 0.16f, -0.02f), 0.018f);
    Bone(P(0.3f, 0.16f, -0.02f), P(0.22f, 0.12f, 0.12f), 0.015f);
    // legs: one straight, one bent up
    Bone(P(-0.2f, 0.06f, 0.12f), P(-0.6f, 0.04f, 0.18f), 0.024f);
    Bone(P(-0.6f, 0.04f, 0.18f), P(-0.98f, 0.03f, 0.2f), 0.02f);
    Bone(P(-0.2f, 0.06f, -0.04f), P(-0.45f, 0.26f, -0.1f), 0.024f);
    Bone(P(-0.45f, 0.26f, -0.1f), P(-0.78f, 0.03f, -0.12f), 0.02f);
    Ellipsoid(mb, P(-1.02f, 0.04f, 0.2f), { 0.08f, 0.05f, 0.05f }, leather, 4, 6);             // a rotted boot
    // the sword, driven into the ground at an angle; the shield, cracked, leaning on the hip
    Vector3 tip = P(-0.35f, -0.1f, -0.35f), hilt = P(-0.15f, 0.72f, -0.42f);
    Tube(mb, { tip, Vector3Lerp(tip, hilt, 0.5f), hilt }, { 0.004f, 0.022f, 0.026f }, 4, iron, 0.0f);
    Tube(mb, { Vector3Add(hilt, { -0.12f * dir, -0.01f, 0 }), Vector3Add(hilt, { 0.12f * dir, 0.01f, 0 }) }, { 0.018f, 0.018f }, 5, rust, 0.0f);   // crossguard
    Tube(mb, { hilt, Vector3Add(hilt, { 0.04f * dir, 0.16f, 0 }) }, { 0.016f, 0.014f }, 5, leather, 0.0f);
    Ellipsoid(mb, Vector3Add(hilt, { 0.05f * dir, 0.18f, 0 }), { 0.03f, 0.03f, 0.03f }, rust, 4, 6);
    Ellipsoid(mb, P(-0.4f, 0.2f, -0.26f), { 0.05f, 0.24f, 0.2f }, Shade(Color{ 110, 46, 40, 255 }, 0.8f), 6, 10);   // shield face (faded red)
    Ellipsoid(mb, P(-0.37f, 0.2f, -0.24f), { 0.03f, 0.05f, 0.05f }, iron, 4, 6);                                     // shield boss
    // moss and leaf litter creeping over the bones
    for (int i = 0; i < 9; ++i)
        Ellipsoid(mb, P(-0.9f + 1.6f * H(seed, i, 20), 0.05f + 0.04f * H(seed, i, 21), -0.15f + 0.4f * H(seed, i, 22)),
                  { 0.05f + 0.06f * H(seed, i, 23), 0.025f, 0.05f + 0.05f * H(seed, i, 24) }, Shade(moss, 0.8f + 0.4f * H(seed, i, 25)), 3, 6);
}

} // namespace

// ======================================================================== nest guardian: a hawk (body, head, hooked beak, two-part wings, fanned tail)
void Renderer::DrawBird(const Game& g, const Enemy& e) {
    Vector3 c = W(e.box.x + e.box.w / 2, e.box.y + e.box.h / 2, 0.15f);
    const bool hurt = e.hurtT > 0, frozen = e.freezeT > 0;
    const Color tint = hurt ? Color{ 255, 150, 150, 255 } : frozen ? Color{ 170, 210, 255, 255 } : WHITE;
    auto T = [&](Color k) { return Color{ (unsigned char)(k.r * tint.r / 255), (unsigned char)(k.g * tint.g / 255), (unsigned char)(k.b * tint.b / 255), 255 }; };
    const float t = g.time + e.orbitA;
    float flap = 0, sweep = 0, pitch = 0;
    if (frozen) flap = 0.1f;
    else if (e.bstate == 2) { flap = 0.15f; sweep = 0.9f; pitch = -std::atan2(-e.vel.y, std::fabs(e.vel.x) + 1) * 0.8f; }   // dive: wings tucked
    else if (e.bstate == 1) flap = 0.9f + 0.2f * std::sin(t * 14);                                                        // rear up, wings high
    else flap = 0.55f * std::sin(t * (e.bstate == 3 ? 11.0f : 7.0f)) + 0.1f;                                                 // flapping / gliding
    Matrix root = Mul(Mul(MatrixRotateZ(pitch), MatrixRotateY(e.facing > 0 ? 0 : PI)), Tz(c.x, c.y, c.z));
    auto P = [&](Model& m, Matrix local, Color col, float em = 0) { Part(m, Mul(local, root), T(col), em); };
    const Color brown = { 96, 66, 42, 255 }, dark = { 60, 42, 30, 255 }, cream = { 214, 196, 160, 255 }, rufous = { 168, 96, 52, 255 };
    P(sphere, Mul(MatrixScale(0.56f, 0.26f, 0.27f), Tz(0, 0, 0)), brown);                                 // body
    P(sphere, Mul(MatrixScale(0.42f, 0.2f, 0.22f), Tz(0.03f, -0.05f, 0)), cream);                           // streaked belly
    for (int k = 0; k < 4; ++k) P(cube, Mul(MatrixScale(0.03f, 0.012f, 0.18f), Tz(-0.08f + k * 0.06f, -0.13f, 0)), dark);
    P(sphere, Mul(MatrixScale(0.2f, 0.18f, 0.18f), Tz(0.31f, 0.08f, 0)), brown);                           // head
    P(sphere, Mul(MatrixScale(0.14f, 0.1f, 0.19f), Tz(0.33f, 0.04f, 0)), cream);                           // pale cheeks
    P(sphere, Mul(Mul(MatrixScale(0.13f, 0.05f, 0.05f), MatrixRotateZ(-0.35f)), Tz(0.43f, 0.06f, 0)), { 232, 190, 70, 255 });   // hooked beak
    P(sphere, Mul(MatrixScale(0.04f, 0.04f, 0.04f), Tz(0.47f, 0.03f, 0)), { 40, 34, 30, 255 });
    Color eyeC = e.bstate == 2 || e.bstate == 1 ? Color{ 255, 90, 40, 255 } : Color{ 255, 200, 60, 255 };
    for (int sd = -1; sd <= 1; sd += 2) P(sphere, Mul(MatrixScale(0.035f, 0.035f, 0.035f), Tz(0.39f, 0.11f, sd * 0.075f)), eyeC, 1.4f);
    P(cube, Mul(Mul(MatrixScale(0.3f, 0.025f, 0.2f), MatrixRotateZ(0.12f)), Tz(-0.4f, 0.02f, 0)), rufous);   // tail fan
    for (int k = -1; k <= 1; ++k) P(cube, Mul(Mul(MatrixScale(0.04f, 0.028f, 0.2f), MatrixRotateZ(0.12f)), Tz(-0.48f + k * 0.0f, 0.02f, k * 0.06f)), dark);
    for (int sd = -1; sd <= 1; sd += 2) {                                                                   // wings: inner + outer + primaries
        Matrix shoulder = Mul(Mul(MatrixRotateY(-sd * sweep), MatrixRotateX(-sd * flap)), Tz(0.03f, 0.08f, sd * 0.11f));
        P(cube, Mul(Mul(MatrixScale(0.28f, 0.03f, 0.38f), Tz(0, 0, sd * 0.19f)), shoulder), brown);
        P(cube, Mul(Mul(MatrixScale(0.1f, 0.035f, 0.38f), Tz(0.1f, 0.01f, sd * 0.19f)), shoulder), dark);          // leading edge
        Matrix elbow = Mul(Mul(MatrixRotateY(-sd * sweep * 0.6f), MatrixRotateX(-sd * flap * 0.7f)), Mul(Tz(0, 0, sd * 0.37f), shoulder));
        P(cube, Mul(Mul(MatrixScale(0.22f, 0.025f, 0.32f), Tz(0, 0, sd * 0.16f)), elbow), brown);
        for (int f = 0; f < 5; ++f)                                                                          // splayed primary feathers
            P(cube, Mul(Mul(Mul(MatrixScale(0.04f, 0.015f, 0.22f), MatrixRotateY(sd * (0.25f - f * 0.12f))), Tz(0.08f - f * 0.045f, 0, sd * 0.4f)), elbow), f % 2 ? dark : Shade(brown, 0.8f));
    }
}
