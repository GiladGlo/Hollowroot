// Hollowroot - level geometry: Renderer::Build (terrain, platforms, trees, props)
#include "R3DInternal.h"

void Renderer::Build(const Game& g) {
    FreeLevel();
    const world::Level& L = g.lvl;
    levelRows = L.h;
    builtSeed = L.seed;
    builtDepth = L.depth;
    region = world::Region(L.depth);
    under = world::Underground(L.depth);
    const bool cave = under;                                          // underground geometry: crystal caves, and the catacombs of Ruins Deep
    const bool crys = region == 1;                                    // crystal-cave dressing (crystals, lava, glowing moss)
    const bool ruin = region == 2, cata = ruin && under;
    const Palette pal = MakePalette(L.depth);
    auto forestTree = [&](TreeMB& tree, Vector3 base, float height, int seed) {
        const size_t barkStart=tree.bark.p.size()/3, leafStart=tree.leaf.p.size()/3;
        Tree(tree,pal,base,height,seed,L.depth<=3 && base.z < -18.0f);
        if (L.depth!=2) return;
        auto coolShade = [&](MB& mesh,size_t first) {
            for(size_t i=first;i<mesh.p.size()/3;++i) {
                const float y=(mesh.p[i*3+1]-base.y)/height;
                const float shade=std::clamp(1.12f-y,0.0f,1.0f);
                auto* rgb=&mesh.c[4*i];
                const float gray=0.30f*rgb[0]+0.57f*rgb[1]+0.13f*rgb[2];
                const Color cool={U8(gray*0.80f),U8(gray*1.05f+6),U8(gray*1.22f+20),255};
                const Color c=Mix({rgb[0],rgb[1],rgb[2],255},cool,0.82f*shade);
                rgb[0]=c.r; rgb[1]=c.g; rgb[2]=c.b;
            }
        };
        coolShade(tree.bark,barkStart);
        coolShade(tree.leaf,leafStart);
    };
    const int h = L.h;
    for (const auto& lv : L.lava) lavaSpans.push_back({ (float)lv.x0, (float)(lv.x1 + 1), (float)(h - lv.row) - 0.3f });
    auto LavaDist = [&](float px) {                                   // distance (tiles) to the nearest lava flow, 99 if none
        float d = 99; for (const auto& lv : L.lava) d = std::min(d, std::max({ (float)lv.x0 - px, px - (float)(lv.x1 + 1), 0.0f })); return d; };
    auto NearLava = [&](float px, float r) { return LavaDist(px) < r; };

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

    auto BankCrystal = [&](Vector3 p,float size,int seed,bool light) {
        if (L.depth==6) for(const auto& span : L.bridges) {
            const float middle=(span.x0+span.x1+1)*0.5f;
            const float end=p.x<middle ? (float)span.x0 : (float)(span.x1+1);
            if(std::fabs(p.x-end)>3.5f) continue;
            p.x=std::clamp(p.x+(p.x<middle ? -6.0f : 6.0f),0.0f,(float)L.w-1);
            p.z=-16.0f-3.0f*H(seed,75);
            int col=(int)p.x;
            p.y=backH[col]+(backH[std::min(col+1,L.w-1)]-backH[col])*(p.x-col);
            light=false;
            break;
        }
        CrystalCluster(caveCrystals,p,size,seed,light);
    };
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
        if (L.exitKind == 2)                                             // the stair shaft opens to the sky
            for (int x = std::max(0, L.featX - 1); x < L.w; ++x) caveCeil[x] = (float)(h - L.featRow) + 40.0f;
    }
    if (cave) {                                                       // cave atmosphere (drawn by DrawCaveAtmos): river glow, light shafts, glowing moss
        riverY.assign(L.w, 0.0f);
        for (int x = 0; x < L.w; ++x) riverY[x] = backH[x] - 0.33f;
        for (float fx = 10.0f + 8.0f * H((int)L.seed, 1); crys && fx < L.w - 8; fx += 16.0f + 12.0f * H((int)fx, 2)) {
            const int col = (int)fx;
            bool skip = L.InLair(col) || L.surf[col] < 0;
            for (const auto& lv : L.lava) if (col >= lv.x0 - 3 && col <= lv.x1 + 3) skip = true;
            if (skip) continue;
            const float z = -1.2f - 6.5f * H(col, 3);
            caveShafts.push_back({ { fx, z > ZB ? (float)(h - L.surf[col]) : backH[col], z }, caveCeil[col], 6.28f * H(col, 4) });
        }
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
        MB mb, wm, fg, gm, ledges, road, wetRoad, cypress;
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
                    if (cata) {                                   // catacombs: dressed masonry, courses and joints picked out in shadow
                        const float cy = y * 2.4f, row = std::floor(cy), jx = x * 1.2f + (((int)row) % 2) * 0.5f;
                        const float mortar = (cy - row < 0.09f || jx - std::floor(jx) < 0.05f) ? 0.55f : 1.0f;
                        return WithA(Shade(Mix(Color{ 150, 138, 120, 255 }, Color{ 96, 110, 80, 255 }, moss * 0.45f), ao * 0.82f * mortar * (0.9f + 0.2f * H((int)jx, (int)row, 5))), 255);
                    }
                    if (cave) return WithA(Shade(Mix(Color{ 120, 126, 142, 255 }, Color{ 70, 120, 116, 255 }, moss * 0.5f), ao * 0.8f), 255);
                    if (ruin) return WithA(Shade(Mix(Color{ 182, 168, 146, 255 }, Color{ 120, 134, 76, 255 }, moss * 0.6f), ao), 255);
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
                    const bool pitWall = lo < -5 || top - lo > 5.5f;        // pits, and the deep sinkhole lair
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
                            if (!(cave && NearLava(xs, 2.0f))) GrassTuft(tm.leaf, { xs + EdgeShift(x, side, top, z) - dir * 0.06f, top - 0.03f, z }, 0.22f + 0.2f * H(x, i, 181), 0.45f, 7, Shade(pal.grass[1], 1.15f), dir * 0.5f);
                            if (H(x * 2 + side, i, 182) < 0.4f) {
                                float zr = ZB + 0.3f + (ZF - ZB - 0.6f) * H(x * 2 + side, i, 183);
                                mb.Blob({ xs + dir * (0.25f + 0.25f * (top - lo)), lo + 0.06f, zr }, { 0.14f + 0.16f * H(x, i, 184), 0.1f + 0.08f * H(x, i, 185), 0.16f }, Shade(Mix(pal.rock, pal.rockDark, 0.4f), 0.9f), 255, x * 41 + i, 3, 6);
                            }
                        }
                    }
                    if (pitWall && cata) {                               // catacomb shafts: a few jutting blocks
                        for (int i = 0; i < 3; ++i) {
                            float z = ZB + 0.3f + (ZF - ZB - 0.6f) * H(x * 2 + side, i, 140), ry = top - 0.8f - 5.0f * H(x * 2 + side, i, 144);
                            if (H(x * 2 + side, i, 145) < 0.5f) mb.BoxAt({ xs + EdgeShift(x, side, ry, z) + dir * 0.12f, ry, z }, { 0.4f, 0.3f, 0.5f }, Shade(CRYPT_STONE, std::clamp(1.0f - (top - ry) * 0.1f, 0.25f, 1.0f)));
                        }
                    } else if (pitWall && cave) {                        // chasm walls: jutting spikes, crystals glinting in the dark below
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
                        // Recess the bedding only under the road, so sunk fragments and shallow water
                        // do not intersect a second flat floor. Collision remains the original walk height.
                        if(ruin && !L.IsLava(x)) for(auto& p:P4) if(p.z>-3.05f&&p.z<0.85f) p.y-=0.10f;
                        Vector3 N4[4] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 } };
                        Vector2 M4[4]; Color C4[4];
                        for (int q = 0; q < 4; ++q) {
                            if (cata) {                                   // catacomb floor: worn flags with dark joints, damp patches
                                float n = FBM(P4[q].x * 0.5f, P4[q].z * 0.5f, 51), damp = std::clamp((FBM(P4[q].x * 0.35f, P4[q].z * 0.35f, 58) - 0.6f) * 4.0f, 0.0f, 1.0f);
                                const float jx = P4[q].x * 1.5f, jz = P4[q].z * 1.3f;
                                M4[q] = { 0.1f, 0.6f + 0.3f * n };
                                C4[q] = WithA(Mix(Shade(Color{ 89, 88, 75, 255 }, 0.8f + 0.25f * n), Color{ 61, 73, 62, 255 }, damp * 0.5f), 255);
                                (void)jx; (void)jz;
                            } else if (cave) {                            // cave floor: gravelly rock, damp patches of teal moss
                                float n = FBM(P4[q].x * 0.5f, P4[q].z * 0.5f, 51), moss = std::clamp((FBM(P4[q].x * 0.35f, P4[q].z * 0.35f, 58) - 0.62f) * 4.0f, 0.0f, 1.0f);
                                M4[q] = { 0.35f * SoilM(P4[q].x, P4[q].z), 0.75f + 0.25f * n };
                                C4[q] = WithA(Mix(Shade(Color{ 128, 132, 146, 255 }, 0.8f + 0.25f * n), Color{ 70, 120, 112, 255 }, moss * 0.7f), 255);
                                float scorch = std::clamp(1.0f - LavaDist(P4[q].x) / 2.4f, 0.0f, 1.0f);   // burnt black next to a lava flow
                                if (scorch > 0) C4[q] = Mix(C4[q], Color{ 20, 17, 18, 255 }, 0.93f * std::sqrt(scorch));
                            } else if (ruin && P4[q].z > -2.75f && P4[q].z < 0.8f) { M4[q] = { 1.0f, 0 }; C4[q] = Shade(Color{ 120, 104, 84, 255 }, 0.9f); }   // under the paving
                            else { M4[q] = { SoilM(P4[q].x, P4[q].z), 0 }; C4[q] = TopTint(P4[q].x, P4[q].z); }
                        }
                        GQuad(gm, P4, N4, M4, C4);
                    }
                }
                // ---- overhanging turf lip + hanging roots
                if (cave && L.IsLava(x)) {}                              // lava trench: nothing pokes through the flow
                else if (cave && NearLava(x + 0.5f, 2.0f)) {             // scorched banks: black basalt crust and glowing cinders, nothing grows
                    for (int i = 0; i < 7; ++i) {
                        float bx = x0 + H(x, i, 6), bz = ZB + 0.2f + (ZF - ZB - 0.4f) * H(x, i, 7);
                        mb.Blob({ bx, top + 0.01f, bz }, { 0.08f + 0.12f * H(x, i, 8), 0.03f + 0.04f * H(x, i, 9), 0.08f + 0.1f * H(x, i, 10) }, Shade(Color{ 34, 30, 32, 255 }, 0.8f + 0.4f * H(x, i, 11)), 255, x * 17 + i, 3, 5);
                    }
                    for (int i = 0; i < 6; ++i)
                        if (H(x, i, 12) < 0.7f) mb.Blob({ x0 + H(x, i, 13), top + 0.015f, ZB + 0.3f + 4.6f * H(x, i, 14) }, { 0.06f, 0.025f, 0.05f }, Color{ 255, 110, 30, 255 }, 255, x * 19 + i, 2, 4);
                }
                else if (cata) {                                         // catacombs: grit and rubble, bones, candles left for the dead
                    for (int i = 0; i < 4; ++i) {
                        float bx = x0 + H(x, i, 6), bz = ZB + 0.2f + (ZF - ZB - 0.4f) * H(x, i, 7);
                        mb.Blob({ bx, top + 0.02f, bz }, { 0.05f + 0.07f * H(x, i, 8), 0.03f + 0.03f * H(x, i, 9), 0.05f + 0.06f * H(x, i, 10) }, Shade(CRYPT_STONE, 0.7f + 0.4f * H(x, i, 11)), 255, x * 17 + i, 3, 5);
                    }
                    if (H(x, 84) < 0.05f) Bones(mb, { x0 + 0.5f, top, -3.0f + 2.2f * H(x, 85) }, 0.9f + 0.4f * H(x, 86), x * 29);
                    if (H(x, 88) < 0.05f) RuinBlock(mb, { x0 + 0.5f, top, -3.0f + 1.6f * H(x, 89) }, 0.6f + 0.4f * H(x, 90), x * 7, CRYPT_STONE);
                    if (H(x, 91) < 0.045f) {                             // a cluster of candles
                        const Vector3 cp = { x0 + 0.5f, top, -3.2f + 1.4f * H(x, 95) };
                        for (int i = 0; i < 3 + (int)(H(x, 92) * 3); ++i) {
                            const Vector3 q = { cp.x + (H(x, i, 93) - 0.5f) * 0.5f, top, cp.z + (H(x, i, 94) - 0.5f) * 0.35f };
                            const float ch = 0.1f + 0.18f * H(x, i, 96);
                            mb.Prism(q, 0.035f, 0.032f, ch, 6, { 226, 214, 180, 255 });
                            caveMoss.push_back({ { q.x, q.y + ch + 0.05f, q.z }, 0.05f, 6.28f * H(x, i, 97), { 255, 170, 70, 255 } });
                        }
                    }
                }
                else if (cave) {                                         // caves: pebbles, cave moss, crystals and stalagmites instead of grass
                    for (int i = 0; i < 6; ++i) {
                        float bx = x0 + H(x, i, 6), bz = ZB + 0.2f + (ZF - ZB - 0.4f) * H(x, i, 7);
                        mb.Blob({ bx, top + 0.02f, bz }, { 0.06f + 0.08f * H(x, i, 8), 0.04f + 0.04f * H(x, i, 9), 0.06f + 0.07f * H(x, i, 10) }, Shade(CAVE_ROCK, 0.7f + 0.4f * H(x, i, 11)), 255, x * 17 + i, 3, 5);
                    }
                    for (int i = 0; i < 3; ++i)
                        if (H(x, i, 12) < 0.35f) GrassTuft(tm.leaf, { x0 + H(x, i, 13), top, -3.5f + 2.6f * H(x, i, 14) }, 0.12f + 0.1f * H(x, i, 15), 0.3f, 7, Color{ 80, 150, 140, 255 }, H(x, i, 16) * 3);
                    if (H(x, 80) < 0.09f) BankCrystal({ x0 + 0.5f, top, -3.3f + 2.4f * H(x, 81) }, 0.6f + 0.6f * H(x, 82), x * 13, H(x, 83) < 0.6f);
                    if (H(x, 84) < 0.08f) Spike(mb, { x0 + 0.5f, top - 0.1f, -3.4f + 1.6f * H(x, 85) }, { 0, 1, 0 }, 0.8f + 1.6f * H(x, 86), 0.22f + 0.2f * H(x, 87), Shade(CAVE_ROCK, 0.9f), x * 29);
                    if (H(x, 88) < 0.06f) BuildRock(mb, tm, pal, { x0 + 0.5f, top, -2.9f + 1.8f * H(x, 89) }, 0.35f + 0.5f * H(x, 90), x * 7, L.depth == 1);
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
                    if (ruin && bz > -2.8f && bz < 0.8f) continue;   // paved street: only weeds between the flags
                    float dens = 0.6f + 0.7f * FBM(bx * 0.4f, bz * 0.4f, 55);
                    float hh = (0.32f + 0.3f * H(x, i, 8)) * dens * (1.0f - 0.6f * soil);
                    float roll = H(x, i, 11);
                    int cell = roll < 0.07f ? 6 : (bz < -2.6f && roll < 0.45f) ? 3 : roll < 0.7f ? 2 : 7;
                    if (cell == 3) hh *= 1.5f;
                    GrassTuft(tm.leaf, { bx, top, bz }, hh, hh * 1.4f, cell, Shade(TopTint(bx, bz), 1.4f), H(x, i, 9) * 3.14f);
                }
                if (!cave && !ruin && H(x, 80) < 0.13f) Fern(mb, { x0 + 0.5f, top, -3.4f + 2.4f * H(x, 81) }, 0.6f + 0.5f * H(x, 82), pal.leaf[x % 3], x * 13);
                if (H(x, 83) < 0.07f) BuildRock(mb, tm, pal, { x0 + 0.5f, top, -2.9f + 1.8f * H(x, 84) }, 0.35f + 0.5f * H(x, 85), x * 7, L.depth == 1);
                if (!ruin && H(x, 86) < 0.11f) {                        // mushrooms: fly agarics, boletes, slender clusters, chanterelles, glowing caps
                    float roll = H(x, 87);
                    Vector3 mp = { x0 + 0.2f + 0.6f * H(x, 91), top, -3.3f + 3.6f * H(x, 92) };
                    bool glow = (L.depth >= 3 && roll < 0.5f) || roll < 0.18f;
                    if (glow)
                        for (int i = 0; i < 2 + (int)(H(x, 88) * 4); ++i)
                            mushrooms.push_back({ { mp.x + (H(x, i, 93) - 0.5f) * 0.5f, top, mp.z + (H(x, i, 94) - 0.5f) * 0.4f }, 0.1f + 0.14f * H(x, i, 95),
                                                  H(x, 96) < 0.6f ? Color{ 90, 220, 230, 255 } : Color{ 170, 110, 255, 255 }, true });
                    else BuildMushroom(mb, mp, 0.45f + 0.5f * H(x, 89), roll < 0.4f ? 0 : roll < 0.58f ? 1 : roll < 0.8f ? 2 : 3, x * 19);
                }
                if (!ruin && H(x, 97) < 0.022f)                         // giant colourful toadstools further back
                    BuildMushroom(mb, { x0 + 0.5f, top, -3.4f + 0.8f * H(x, 98) }, 0.8f + 0.6f * H(x, 99), 4, x * 23);
                if (ruin) {                                              // the old street: flagstones, a fallen block now and then
                    // Paving is built continuously across columns by RuinRoad below.
                    if (H(x, 93) < 0.05f) RuinBlock(mb, { x0 + 0.5f, top, -3.4f + 0.5f * H(x, 94) }, 0.6f + 0.5f * H(x, 95), x * 41, RUIN_STONE);
                }
                else if (H(x, 93) < 0.025f && Top(x + 1) == top && Top(x + 2) == top) {   // fallen mossy log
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
                                if (cave) { float sc = std::clamp(1.0f - LavaDist(P4[q].x) / 2.4f, 0.0f, 1.0f); if (sc > 0) C4[q] = Mix(C4[q], Color{ 20, 17, 18, 255 }, 0.93f * std::sqrt(sc)); }
                            }
                            GQuad(gm, P4, N4, M4, C4);
                        }
                    }
                    for (int i = 0; i < 2; ++i) {                     // ferns and shrubs rooted in the bank
                        float xq = x0 + H(x, i, 186), tq = 0.25f + 0.55f * H(x, i, 187);
                        Vector3 sp = BankP(xq, tq);
                        if (!cave && H(x, i, 188) < 0.45f) Fern(mb, { sp.x, sp.y - 0.05f, sp.z + 0.05f }, 0.5f + 0.4f * H(x, i, 189), pal.leaf[(x + i) % 3], x * 23 + i);
                        else if (H(x, i, 188) < 0.7f && !(cave && NearLava(xq, 2.5f))) BushCards(tm.leaf, pal, { sp.x, sp.y - 0.1f, sp.z }, 0.5f + 0.4f * H(x, i, 190), x * 29 + i);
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
                    if (cata) { M4[q] = { 0.2f, 0.8f }; C4[q] = Shade(bank ? Color{ 112, 104, 92, 255 } : Color{ 124, 116, 102, 255 }, 0.75f + 0.3f * FBM(P4[q].x * 0.2f, P4[q].z * 0.2f, 63)); }
                    else if (cave) { M4[q] = { bank ? 0.4f : 0.2f * patch, 0.9f }; C4[q] = Shade(bank ? Color{ 96, 100, 114, 255 } : Color{ 112, 116, 130, 255 }, 0.75f + 0.3f * FBM(P4[q].x * 0.2f, P4[q].z * 0.2f, 63)); }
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
                    if (bz > -12.0f && NearLava(bx, 2.5f)) continue;   // keep the lava source clear
                    if (r < 0.35f && crys) Spike(mb, { bx, by - 0.1f, bz }, { 0, 1, 0 }, 0.8f + 2.5f * H(x, i, 34), 0.25f + 0.3f * H(x, i, 35), Shade(CAVE_ROCK, 0.7f + 0.3f * H(x, i, 36)), x * 41 + i);
                    else if (r < 0.5f && bz > -12.0f) { if (crys) BankCrystal({ bx, by, bz }, 0.7f + 0.8f * H(x, i, 37), x * 43 + i, H(x, i, 38) < 0.4f); else RuinBlock(mb, { bx, by, bz }, 0.8f, x * 43 + i, CRYPT_STONE); }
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
                if (ruin) RuinLedge(mb, (float)x, (float)(xe + 1), (float)(h - y), x * 131 + y, GroundUnder, cata ? CRYPT_STONE : RUIN_STONE);
                else if (cave) BuildCaveLedge(ledges, (float)x, (float)(xe + 1), (float)(h - y), x * 131 + y, GroundUnder, caveCrystals);
                else BuildPlatformRun(mb, tm, pal, x, xe + 1, (float)(h - y), Top(x), Top(xe), (float)(h - y - 1), x * 131 + y, platformGlows, GroundUnder);
            }
        if (L.lair.on && L.lair.x0 >= c0 && L.lair.x0 < c1) {              // ---- the golem's lair: glowing crystal clusters light the arena floor
            const float fy = (float)(h - L.lair.floorRow);
            CrystalCluster(caveCrystals, { L.lair.x0 + 1.2f, fy, -2.6f }, 1.1f, 911, true);
            CrystalCluster(caveCrystals, { L.lair.x1 - 0.2f, fy, -2.4f }, 1.2f, 913, true);
            CrystalCluster(caveCrystals, { (L.lair.x0 + L.lair.x1) * 0.5f, fy, -3.4f }, 1.4f, 917, true);
            CrystalCluster(caveCrystals, { L.lair.x1 - 0.5f, fy, 0.6f }, 0.6f, 919, false);
        }
        // ---- plank bridges over the wide chasms
        for (const auto& b : L.bridges)
            if (b.x0 >= c0 && b.x0 < c1) {
                MB mesh;BuildBridge(mesh,(float)b.x0,(float)(b.x1+1),(float)(h-b.row),region,cave,b.x0*7+b.row,platformGlows,L.depth==6);
                MovingBridge bridge;bridge.model=LoadModelFromMesh(mesh.Build());
                bridge.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=bridgeTexture;
                bridge.model.materials[0].maps[MATERIAL_MAP_NORMAL].texture=bridgeNormal;
                bridge.motion.a=b.x0-0.4f;bridge.motion.b=b.x1+1.4f;bridge.motion.top=(float)(h-b.row);
                bridgeModels.push_back(bridge);
            }
        // ---- lava sources: a rock outcrop with a tunnel mouth behind each flow
        for (const auto& lv : L.lava)
            if (cave && lv.x0 >= c0 && lv.x0 < c1) BuildLavaSource(mb, (float)lv.x0, (float)(lv.x1 + 1), (float)(h - lv.row) - 0.3f, lv.x0 * 13 + lv.row);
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
            if (L.exitKind == 1 && col >= L.featX - 2) continue;          // nothing grows inside the mountain
            if (L.exitKind == 2 && col >= L.featX - 1) continue;
            if (L.exitKind == 3 && col >= L.w - 8) continue;
            if (cata) {                                                   // trees -> torch-lit piers / tombs, bushes -> bones and urns
                if (d.kind == 0) {
                    const float z = -2.6f - 0.8f * H(seed, 40);
                    if (H(seed, 41) < 0.55f) {
                        RuinColumn(mb, {b.x,b.y,z}, 3.8f, 0.39f, false, seed, CRYPT_STONE);
                        mb.BoxAt({ b.x, b.y + 0.15f, z }, { 1.05f, 0.3f, 1.05f }, Shade(CRYPT_STONE, 0.9f));
                        torches.push_back({ { b.x + 0.1f, b.y + 2.3f, z + 0.55f }, 6.28f * H(seed, 42) });
                        mb.BoxAt({ b.x + 0.1f, b.y + 2.05f, z + 0.5f }, { 0.08f, 0.4f, 0.08f }, { 70, 50, 34, 255 });
                    } else Sarcophagus(mb, { b.x, b.y, z - 0.2f }, 0.15f * (H(seed, 43) - 0.5f), seed);
                }
                else if (d.kind == 1) { if (H(seed, 44) < 0.5f) Bones(mb, { b.x, b.y, -1.8f - 1.0f * H(seed, 42) }, 1.2f, seed); else mb.Blob({ b.x, b.y + 0.3f, -2.0f - H(seed, 42) }, { 0.22f, 0.3f, 0.22f }, { 140, 96, 70, 255 }, 255, seed, 4, 8); }
                else RuinBlock(mb, { b.x, b.y, -1.6f - 1.5f * H(seed, 43) }, d.scale, seed, CRYPT_STONE);
                continue;
            }
            if (ruin) {                                                   // the mountainside city: cypresses, columns, fallen stones
                if (d.kind == 0) {
                    if (H(seed, 45) < 0.45f) {
                        Vector3 base={b.x,b.y,-2.9f-0.8f*H(seed,40)};float height=3.6f+2.0f*d.scale;
                        Cypress(tm,cypress,base,height,seed);cypressTrees.push_back({base.x,base.y,base.z,height});
                    }
                    else RuinColumn(mb, { b.x, b.y, -3.0f - 0.6f * H(seed, 40) }, 2.4f + 2.2f * H(seed, 46), 0.3f, H(seed, 47) < 0.65f, seed, RUIN_STONE);
                }
                else if (d.kind == 1) BushCards(tm.leaf, pal, { b.x, b.y, H(seed, 41) < 0.35f ? 0.72f : -1.8f - 1.2f * H(seed, 42) }, d.scale * 0.8f, seed);
                else if (H(seed, 48) < 0.5f) RuinBlock(mb, { b.x, b.y, -1.6f - 1.5f * H(seed, 43) }, d.scale, seed, RUIN_STONE);
                else BuildRock(mb, tm, pal, { b.x, b.y, -1.6f - 1.5f * H(seed, 43) - (d.scale > 1.5f ? 0.8f : 0.0f) }, d.scale, seed, L.depth == 1);
                continue;
            }
            if (cave) {                                                   // trees -> great stalagmites, bushes -> crystal clusters
                if (NearLava(b.x, 1.5f)) continue;
                if (d.kind == 0) {
                    const float sz = -2.9f - 0.8f * H(seed, 40), sr = 0.45f + 0.25f * d.scale;
                    Spike(mb, { b.x, b.y - 0.2f, sz }, { 0, 1, 0 }, 2.0f + 1.6f * d.scale, sr, Shade(CAVE_ROCK, 0.85f + 0.2f * H(seed, 44)), seed);
                    if (H(seed, 45) < 0.6f)                                // glowing moss round the stalagmite's foot
                        caveMoss.push_back({ { b.x + 0.15f, b.y + 0.15f + 0.4f * H(seed, 46), sz + sr * 0.9f }, 0.3f + 0.2f * H(seed, 47), 6.28f * H(seed, 48),
                                             H(seed, 49) < 0.6f ? Color{ 70, 230, 200, 255 } : Color{ 110, 170, 255, 255 } });
                }
                else if (d.kind == 1) BankCrystal({ b.x, b.y, -1.8f - 1.2f * H(seed, 42) }, 0.6f + 0.5f * d.scale, seed, true);
                else BuildRock(mb, tm, pal, { b.x, b.y, -1.6f - 1.5f * H(seed, 43) - (d.scale > 1.5f ? 0.8f : 0.0f) }, d.scale, seed, L.depth == 1);
                continue;
            }
            if (d.kind == 0) forestTree(tm, { b.x, b.y, -2.9f - 0.8f * H(seed, 40) }, 3.4f + 1.8f * d.scale, seed);
            else if (d.kind == 1) BushCards(tm.leaf, pal, { b.x, b.y, H(seed, 41) < 0.35f ? 0.72f : -1.8f - 1.2f * H(seed, 42) }, d.scale, seed);
            else BuildRock(mb, tm, pal, { b.x, b.y, -1.6f - 1.5f * H(seed, 43) - (d.scale > 1.5f ? 0.8f : 0.0f) }, d.scale, seed, L.depth == 1);
        }
        // ---- the fallen adventurer (one per depth): slumped at the back of the strip, half hidden by a bush and ferns
        if (g.remainsOk && (int)(g.remains.x / world::TILE) >= c0 && (int)(g.remains.x / world::TILE) < c1) {
            Vector3 b = W(g.remains.x, g.remains.y, -1.15f);
            const int sd = (int)g.remains.x * 7 + 3;
            BuildRemains(mb, b, g.remainsFacing, sd);
            if (cave) {                                                   // half hidden behind boulders
                BuildRock(mb, tm, pal, { b.x - 0.5f * g.remainsFacing, b.y, 0.15f }, 0.6f, sd + 1, L.depth == 1);
                BuildRock(mb, tm, pal, { b.x + 0.9f * g.remainsFacing, b.y, -0.3f }, 0.45f, sd + 2, L.depth == 1);
            } else {
            BushCards(tm.leaf, pal, { b.x - 0.45f * g.remainsFacing, b.y, 0.15f }, 0.85f, sd + 1);
            BushCards(tm.leaf, pal, { b.x + 0.85f * g.remainsFacing, b.y, -0.25f }, 0.8f, sd + 2);
            if (!cave) {
                Fern(mb, { b.x + 0.2f, b.y, -0.35f }, 0.8f, pal.leaf[1], sd + 3);
                Fern(mb, { b.x - 0.9f, b.y, -0.55f }, 0.7f, pal.leaf[2], sd + 4);
            }
            }
        }
        if (cata) {                                                       // ---- catacomb interior: arcades of piers and arches, tombs, a vaulted ceiling
            for (float zr : { -6.5f, -17.0f, -27.0f }) {
                const float spacing = zr > -10 ? 4.0f : 5.0f;
                for (float px = c0 - std::fmod((float)c0, spacing); px < c1; px += spacing) {
                    const int col = std::clamp((int)px, 0, L.w - 1), seed = (int)(px * 7) + (int)zr * 13;
                    if (L.exitKind == 2 && px > L.featX - 3) continue;
                    const float fy = backH[col] - 0.6f, ceil = caveCeil.empty() ? fy + 8 : std::min(caveCeil[col], fy + 9.0f);
                    const float ph = ceil - fy;
                    RuinColumn(mb, {px,fy,zr}, ph, 0.43f, false, seed, Shade(CRYPT_STONE,0.9f));
                    mb.BoxAt({ px, fy + 0.2f, zr }, { 1.2f, 0.4f, 1.2f }, Shade(CRYPT_STONE, 0.75f));
                    const float span = spacing - 0.9f, ay = fy + ph * 0.62f;         // the arch to the next pier
                    RuinArch(mb, {px+spacing*0.5f,ay,zr}, span*0.5f, span*0.45f, 0.8f, seed, CRYPT_STONE);
                    mb.BoxAt({ px + spacing * 0.5f, (ay + span * 0.45f + ceil) * 0.5f + 0.15f, zr }, { spacing - 0.2f, std::max(0.1f, ceil - ay - span * 0.45f), 0.7f }, Shade(CRYPT_STONE, 0.7f));
                    if (zr > -10 && H(seed, 3) < 0.6f) torches.push_back({ { px, fy + 2.2f, zr + 0.55f }, 6.28f * H(seed, 4) });
                    if (zr < -10 && H(seed, 5) < 0.4f) Sarcophagus(mb, { px + spacing * 0.5f, fy, zr + 1.4f }, 0, seed);
                    if (H(seed, 6) < 0.5f) Bones(mb, { px + spacing * 0.5f, fy + 0.02f, zr + 0.6f }, 1.0f, seed + 9);
                }
            }
            for (int x = c0; x < c1; ++x) {                                 // vaulted ceiling with transverse ribs
                const float x0 = (float)x, x1 = x0 + 1;
                const float cA = caveCeil[x], cB = caveCeil[std::min(L.w - 1, x + 1)];
                const float zs[7] = { 7.0f, 2.0f, -3.0f, -9.0f, -18.0f, -30.0f, -48.0f };
                for (int k = 0; k < 6; ++k) {
                    auto Y = [&](float cc, float zz) { return cc + 0.5f * std::cos((zz + 3) * 0.12f) - 0.2f; };
                    const float jx = x0 * 1.2f;
                    Color cc = Shade(Color{ 96, 88, 78, 255 }, (0.55f + 0.3f * FBM(x0 * 0.4f, zs[k] * 0.2f, 72)) * (jx - std::floor(jx) < 0.1f ? 0.7f : 1.0f));
                    mb.Quad({ x0, Y(cA, zs[k]), zs[k] }, { x1, Y(cB, zs[k]), zs[k] }, { x1, Y(cB, zs[k + 1]), zs[k + 1] }, { x0, Y(cA, zs[k + 1]), zs[k + 1] }, cc);
                }
                if (x % 4 == 0 && cA < h + 20) mb.BoxAt({ x0, cA - 0.15f, -12.0f }, { 0.35f, 0.3f, 40.0f }, Shade(CRYPT_STONE, 0.6f));
            }
        } else if (cave) {                                                // ---- cave interior: columns, stalagmites, ceiling with stalactites
            for (int i = 0; i < 26; ++i) {                                // stalagmites and great columns behind the river
                int seed = ci * 1000 + i;
                float x = c0 + H(seed, 50) * (c1 - c0), z = -15.5f - 22.0f * H(seed, 51);
                int col = std::clamp((int)x, 0, L.w - 1);
                float ceil = caveCeil.empty() ? backH[col] + 9 : caveCeil[col];
                if (H(seed, 52) < 0.25f) {                                  // column floor to ceiling
                    std::vector<Vector3> pts; std::vector<float> rad;
                    for (int k = 0; k <= 8; ++k) { float u = k / 8.0f; pts.push_back({ x + 0.3f * std::sin(u * 4 + seed), backH[col] - 1 + (ceil + 2 - backH[col] + 1) * u, z }); rad.push_back((0.7f + 0.5f * H(seed, 53)) * (0.65f + 0.6f * std::fabs(u - 0.5f) * 2)); }
                    Tube(mb, pts, rad, 9, Shade(CAVE_ROCK_DARK, 0.9f + 0.3f * H(seed, 54)), 0.0f);
                    for (int k = 0; k < 3; ++k)                              // glowing moss clinging to the column
                        if (H(seed, 60 + k) < 0.75f) {
                            const int j = 1 + (int)(H(seed, 63 + k) * 6);
                            caveMoss.push_back({ { pts[j].x + (H(seed, 66 + k) - 0.5f) * 0.6f, pts[j].y, z + rad[j] * 0.95f }, 0.4f + 0.5f * H(seed, 69 + k), 6.28f * H(seed, 72 + k),
                                                 H(seed, 75 + k) < 0.6f ? Color{ 70, 230, 200, 255 } : Color{ 120, 160, 255, 255 } });
                        }
                } else {
                    Spike(mb, { x, backH[col] - 0.5f, z }, { 0, 1, 0 }, 1.5f + 4.5f * H(seed, 55), 0.4f + 0.6f * H(seed, 56), Shade(CAVE_ROCK_DARK, 0.8f + 0.4f * H(seed, 57)), seed);
                    if (H(seed, 78) < 0.45f) caveMoss.push_back({ { x, backH[col] + 0.2f, z + 0.5f + 0.4f * H(seed, 56) }, 0.45f + 0.4f * H(seed, 79), 6.28f * H(seed, 80),
                                                                  H(seed, 81) < 0.6f ? Color{ 70, 230, 200, 255 } : Color{ 120, 160, 255, 255 } });
                }
                if (H(seed, 58) < 0.3f && z > -26) BankCrystal({ x + 0.8f, backH[col], z + 0.5f }, 1.0f + 0.8f * H(seed, 59), seed + 7, false);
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
        } else if (ruin) {
        // ---- the ruined city behind the street: roofless houses, arcaded walls, colonnades, towers, cypresses
        for (int i = 0; i < 9; ++i) {
            const int seed = ci * 1000 + i;
            float x = c0 + H(seed, 50) * (c1 - c0);
            float z = ZB - 3.0f - 30.0f * std::pow(H(seed, 51), 0.8f);
            if (z < -9.0f && z > -16.0f) z -= 8.0f;
            const int col = std::clamp((int)x, 0, L.w - 1);
            if (L.exitKind == 1 && x > L.featX - 3) continue;
            const float y = backH[col] - 0.25f, roll = H(seed, 52), sc = 1.0f + std::fabs(z) * 0.02f;
            const Color c = Shade(RUIN_STONE, 0.85f + 0.2f * H(seed, 53));
            if (roll < 0.4f) RuinBuilding(mb, { x, y, z }, (3.0f + 2.5f * H(seed, 54)) * sc, 2.5f + 1.5f * H(seed, 55), (2.6f + 2.4f * H(seed, 56)) * sc, seed, c);
            else if (roll < 0.62f) RuinWall(mb, { x - 3, y, z }, (5.0f + 3.0f * H(seed, 54)) * sc, (3.0f + 2.0f * H(seed, 56)) * sc, 0.45f, 2 + (int)(H(seed, 57) * 2), 0.15f * (H(seed, 58) - 0.5f), seed, c);
            else if (roll < 0.8f) {                                       // a colonnade, some of its architrave still up
                const int n = 4 + (int)(H(seed, 54) * 3);
                for (int k = 0; k < n; ++k) RuinColumn(mb, { x + k * 1.5f, y, z }, 3.4f * sc, 0.28f * sc, H(seed, k, 59) < 0.35f, seed + k, c);
                for (int k = 0; k + 1 < n; ++k) if (H(seed, k, 60) < 0.55f && H(seed, k, 59) >= 0.35f && H(seed, k + 1, 59) >= 0.35f)
                    mb.BoxAt({ x + k * 1.5f + 0.75f, y + 3.4f * sc + 0.45f, z }, { 1.9f, 0.42f, 0.8f * sc }, Shade(RUIN_STONE, 0.85f + 0.2f * H(seed, k, 61)));
            } else {                                                       // a broken tower
                RuinBuilding(mb, { x, y, z }, 2.4f * sc, 2.4f * sc, (6.0f + 4.0f * H(seed, 56)) * sc, seed, Shade(c, 0.92f));
            }
        }
        for (int i = 0; i < 14; ++i) {
            const int seed = ci * 1000 + 300 + i;
            float x = c0 + H(seed, 50) * (c1 - c0), z = ZB - 1.5f - 26.0f * std::pow(H(seed, 51), 0.9f);
            if (z < -9.6f && z > -15.6f) z -= 7.0f;
            const int col = std::clamp((int)x, 0, L.w - 1);
            if (H(seed, 52) < 0.65f) {
                float height=3.5f+3.5f*H(seed,53);Cypress(tm,cypress,{x,backH[col],z},height,seed);
                cypressTrees.push_back({x,backH[col],z,height});
            }
            else Tree(tm, pal, { x, backH[col], z }, 3.4f + 2.6f * H(seed, 53), seed);
        }
        for (int i = 0; i < 22; ++i) {
            int seed = ci * 1000 + 500 + i;
            float x = c0 + H(seed, 53) * (c1 - c0);
            int col = std::clamp((int)x, 0, L.w - 1);
            BushCards(tm.leaf, pal, { x, backH[col], ZB - 0.6f - 4.0f * H(seed, 54) }, 0.7f + 0.7f * H(seed, 55), seed);
        }
        } else {
        // ---- background forest (kept clear of the stream)
        for (int i = 0; i < 48; ++i) {
            int seed = ci * 1000 + i;
            float x = c0 + H(seed, 50) * (c1 - c0);
            float z = ZB - 2.5f - 34.0f * std::pow(H(seed, 51), 0.9f);
            if (z < -9.6f && z > -15.6f) z -= 7.0f;
            int col = std::clamp((int)x, 0, L.w - 1);
            forestTree(tm, { x, backH[col], z }, 3.8f + 3.6f * H(seed, 52) + std::fabs(z) * 0.07f, seed);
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
            if (H(seed, 61) < 0.6f && !NearLava(fx, 1.5f)) {
                const Vector3 bc = { fx, base + 0.4f, 3.4f + 1.6f * H(seed, 62) }, br = { 0.9f + 0.8f * H(seed, 63), 0.7f + 0.8f * H(seed, 64), 0.6f };
                mb.Blob(bc, br, Shade(CAVE_ROCK_DARK, 0.45f), 255, seed, 4, 8);
                for (int k = 0; k < 2; ++k)                              // glowing moss on the boulder's camera side
                    if (crys && H(seed, 65 + k) < 0.55f)
                        caveMoss.push_back({ { bc.x + br.x * (H(seed, 67 + k) - 0.5f) * 1.2f, bc.y + br.y * (0.1f + 0.6f * H(seed, 69 + k)), bc.z + br.z * 0.9f }, 0.25f + 0.25f * H(seed, 71 + k),
                                             6.28f * H(seed, 73 + k), H(seed, 75 + k) < 0.6f ? Color{ 70, 230, 200, 255 } : Color{ 110, 170, 255, 255 } });
            }
        }
        else
        for (float fx = (float)c0; fx < c1; fx += 1.6f + 1.4f * H((int)(fx * 10), 60)) {
            int col = std::clamp((int)fx, 0, L.w - 1), seed = (int)(fx * 100);
            float base = (L.surf[col] >= 0 ? Top(col) : backH[col] - 1.0f) - 1.9f;
            Palette dp = pal;
            for (auto& l : dp.leaf) l = Shade(l, 0.55f);
            if (H(seed, 61) < 0.65f) BushCards(tm.leaf, dp, { fx, base, 3.2f + 1.8f * H(seed, 62) }, 2.0f + 1.4f * H(seed, 63), seed);
            else for (int k = 0; k < 3; ++k) GrassTuft(tm.leaf, { fx + (k - 1) * 0.6f, base + 0.6f, 3.4f + 1.6f * H(seed, 64 + k) }, 1.6f + 0.8f * H(seed, 65 + k), 1.8f, k == 1 ? 3 : 2, { 95, 120, 80, 255 }, H(seed, k, 66) * 3.0f);
            if (!ruin && H(seed, 66) < 0.12f) {                      // overhead branch with hanging leaves
                float by = base + 1.9f + 4.4f + 0.6f * H(seed, 67), bz = 4.0f + 1.0f * H(seed, 68);
                LeafClump(tm.leaf, dp, { fx, by, bz }, 1.6f, 1.5f, 18, 1, { fx, by, bz }, 1.8f, seed, false);
                for (int i = 0; i < 8; ++i)
                    Blade2(fg, { fx - 2 + 4 * H(seed, i, 71), by - 0.3f, bz + 0.5f }, -(0.6f + 1.2f * H(seed, i, 72)), 0.05f, 0.05f, Shade(pal.leaf[1], 0.5f), Shade(pal.leaf[0], 0.6f));
            }
        }
        if(ruin) RuinRoad(road,mb,wetRoad,tm.leaf,L,c0,c1);
        auto RoadModel=[&](MB& mesh,int style) {
            if(mesh.Empty())return Model{};
            Model model=LoadModelFromMesh(mesh.Build());
            model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=roadTextures[style][0];
            model.materials[0].maps[MATERIAL_MAP_NORMAL].texture=roadTextures[style][1];
            return model;
        };
        roadChunks.push_back(RoadModel(road,world::RegionStep(L.depth)));
        roadWetChunks.push_back(RoadModel(wetRoad,3));
        chunks.push_back(LoadModelFromMesh(mb.Build()));
        if (!ledges.Empty()) {
            // World-scaled projection gives each rock face the same fine grain, without stretched UVs.
            for (size_t v=0; v<ledges.p.size(); v+=9) {
                const Vector3 n={std::fabs(ledges.n[v]),std::fabs(ledges.n[v+1]),std::fabs(ledges.n[v+2])};
                for (int k=0;k<3;++k) {
                    const size_t q=v+k*3;
                    if (n.y>=n.x&&n.y>=n.z) ledges.t.insert(ledges.t.end(),{ledges.p[q]*0.8f,ledges.p[q+2]*0.8f});
                    else if (n.z>=n.x) ledges.t.insert(ledges.t.end(),{ledges.p[q]*0.8f,ledges.p[q+1]*0.8f});
                    else ledges.t.insert(ledges.t.end(),{ledges.p[q+2]*0.8f,ledges.p[q+1]*0.8f});
                }
            }
            Model ledgeModel=LoadModelFromMesh(ledges.Build());
            ledgeModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=caveLedgeTexture;
            ledgeModel.materials[0].maps[MATERIAL_MAP_NORMAL].texture=caveLedgeDetail;
            caveLedgeChunks.push_back(ledgeModel);
        } else caveLedgeChunks.push_back(Model{});
        Model gmod = LoadModelFromMesh(gm.Build());
        gmod.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = groundTex;
        groundChunks.push_back(gmod);
        chunkX0.push_back((float)c0);
        waterChunks.push_back(LoadModelFromMesh(wm.Build()));
        fgChunks.push_back(fg.Empty() ? Model{} : LoadModelFromMesh(fg.Build()));
        // Isolated inspection tree sits in front of scenery only for the explicit debug camera.
        const int inspectCol=std::clamp((int)(g.pl.box.x/world::TILE),0,L.w-1);
        if(cypressCloseup&&inspectCol>=c0&&inspectCol<c1&&ruin&&!under) {
            Vector3 base={g.pl.box.x/world::TILE,(float)(L.h-L.surf[inspectCol]),6.0f};
            Cypress(tm,cypress,base,5.8f,93142);cypressTrees.push_back({base.x,base.y,base.z,5.8f});
        }
        Model bm = tm.bark.Empty() ? Model{} : LoadModelFromMesh(tm.bark.Build());
        if (bm.meshCount) bm.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = barkTex;
        barkChunks.push_back(bm);
        Model lm = tm.leaf.Empty() ? Model{} : LoadModelFromMesh(tm.leaf.Build());
        if (lm.meshCount) lm.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = leafTex;
        leafChunks.push_back(lm);
        Model cm=cypress.Empty()?Model{}:LoadModelFromMesh(cypress.Build());
        if(cm.meshCount)cm.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=cypressTex;
        cypressChunks.push_back(cm);
    }

    {                                                                 // ---- set pieces: the start barrier; Ruins Deep: the way in and the way out
        MB sp;
        if (L.apron > 0) BuildStartBarrier(sp, L, pal);
        if (ruin && L.exitKind == 1) BuildTempleDoorway(sp, L);
        if (ruin && L.exitKind == 2) BuildStairShaft(sp, L);
        if (ruin && L.exitKind == 3) BuildCitadelGate(sp, L);
        if (ruin && L.entryKind == 1) BuildPassageTop(sp, L);
        if (ruin && L.entryKind == 2) BuildStairwellTop(sp, L);
        if (!sp.Empty()) setPiece = LoadModelFromMesh(sp.Build());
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
                Color cc = cata ? Shade(Mix(Color{ 70, 62, 54, 255 }, Color{ 54, 58, 50, 255 }, n), 0.5f + 0.4f * n) : Shade(Mix(Color{ 40, 48, 64, 255 }, Color{ 30, 66, 74, 255 }, n), 0.5f + 0.4f * n);
                fm.Quad(a, b2, c, d, cc);
            }
        far = LoadModelFromMesh(fm.Build());
        built = true;
        return;
    }
    const float wUnits = (float)L.w;
    if (ruin) {                                                       // the city climbing the mountainside (7) / the citadel's towers on the summit (9)
        const bool summit = world::RegionStep(L.depth) == 2;
        if (!summit) {                                                // the mountainside under the city: terraced slopes of dry grass
            auto SlopeY = [](float x, float z) { return 4.0f + 0.45f * (-z - 92.0f) + 3.0f * std::sin(x * 0.05f) + 1.5f * std::sin(x * 0.17f) - 0.3f; };
            for (float x = -64; x < wUnits + 64; x += 4.0f)
                for (int k = 0; k < 4; ++k) {
                    const float za = -86.0f - 9.0f * k, zb = za - 9.0f;
                    Color c = Shade(Mix(Color{ 150, 142, 96, 255 }, Color{ 112, 120, 80, 255 }, H((int)x, k, 7)), 0.85f + 0.15f * k / 3.0f);
                    fm.Quad({ x, SlopeY(x, za), za }, { x + 4, SlopeY(x + 4, za), za }, { x + 4, SlopeY(x + 4, zb), zb }, { x, SlopeY(x, zb), zb }, c);
                }
        }
        for (float x = -60; x < wUnits + 60; x += summit ? 9.0f : 1.7f) {
            const int s = (int)(x * 10) + 991;
            const float z = summit ? -34.0f - 25.0f * H(s, 1) : -92.0f - 24.0f * H(s, 1);
            const float base = summit ? 2.0f : 4.0f + 0.45f * (-z - 92.0f) + 3.0f * std::sin(x * 0.05f) + 1.5f * std::sin(x * 0.17f);
            const float w = summit ? 3.0f + 2.0f * H(s, 2) : 1.1f + 1.4f * H(s, 2), hh = summit ? 10.0f + 12.0f * H(s, 3) : 0.9f + 1.6f * H(s, 3) + (H(s, 4) < 0.1f ? 3.0f : 0.0f);
            const Color c = summit ? Shade(Color{ 70, 72, 82, 255 }, 0.7f + 0.3f * H(s, 5)) : Mix(Shade(Color{ 214, 182, 160, 255 }, 0.8f + 0.2f * H(s, 5)), Color{ 200, 170, 190, 255 }, 0.35f);
            fm.BoxAt({ x, base + hh * 0.5f - 1.0f, z }, { w, hh + 2.0f, w * 0.8f }, c, 0.3f * (H(s, 6) - 0.5f));
            if (summit) for (int k = 0; k < 3; ++k) fm.BoxAt({ x - w * 0.35f + w * 0.35f * k, base + hh + 0.4f, z }, { w * 0.22f, 0.8f, w * 0.85f }, c);   // battlements
            else if (H(s, 7) < 0.3f) fm.Cone({ x, base + hh, z }, w * 0.7f, 1.2f, 4, Shade(Color{ 160, 90, 70, 255 }, 0.8f), 255, s);   // a surviving roof
        }
    }
    for (float x = -60; x < wUnits + 60 && !ruin; x += 2.2f) {
        int s = (int)(x * 10) + 7777;
        float base = 6.0f + 3.0f * std::sin(x * 0.05f);
        fm.Cone({ x + H(s, 1) * 2, base - 1, -75 - 10 * H(s, 2) }, 2.2f + H(s, 3) * 1.5f, 9 + 8 * H(s, 4), 7, pal.conifer[s % 3], 255, s);
    }
    if (!ruin) fm.Quad({ -80, -10, -72 }, { wUnits + 80, -10, -72 }, { wUnits + 80, 7.0f, -72 }, { -80, 7.0f, -72 }, Shade(pal.conifer[2], 0.8f));
    else if (world::RegionStep(L.depth) == 0) fm.Quad({ -80, -10, -88 }, { wUnits + 80, -10, -88 }, { wUnits + 80, 5.0f, -88 }, { -80, 5.0f, -88 }, { 150, 140, 100, 255 });   // the lower slopes, dry grass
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
                    C[q] = Mix(base, L.depth==3 ? Color{123,146,174,255} : Color{250,252,255,255}, snow);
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
