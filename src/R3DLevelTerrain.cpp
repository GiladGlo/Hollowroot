// Hollowroot - level geometry, all regions: the walkable terrain strip per chunk
#include "R3DLevel.h"

// terrain columns: cliff faces, side walls, ground tops, turf lips, grass tufts, background terrace + stream
void Renderer::BuildChunkTerrain(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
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
                    return Vector3{ xs + EdgeShift(x, side, y, zs[k]) + dir * cryptEdge(off,zs[k],pitWall), y, zs[k] };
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
}
