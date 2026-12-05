// Hollowroot - level geometry, Crystal Caves (+ underground foreground and far cavern wall, also used by the catacombs)
#include "R3DLevel.h"

// cave interior (Crystal Caves): columns, stalagmites, ceiling with stalactites
void Renderer::BuildCaveChunk(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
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
}

// underground (caves + catacombs): dark boulders in the foreground
void Renderer::BuildCaveForeground(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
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
}

// far scenery underground: the rough back wall of the cavern
void Renderer::BuildFarCave(Renderer::LevelCtx& lc, MB& fm) {
    LEVEL_LOCALS(lc);
    const float wU = (float)L.w;
    for (float x = -60; x < wU + 60; x += 1.5f)
        for (float y = -12; y < 46; y += 1.5f) {
            auto Z = [&](float xx, float yy) { return -48.0f + 5.0f * FBM(xx * 0.12f, yy * 0.12f, 81) + 2.0f * FBM(xx * 0.5f, yy * 0.5f, 82); };
            Vector3 a = { x, y, Z(x, y) }, b2 = { x + 1.5f, y, Z(x + 1.5f, y) }, c = { x + 1.5f, y + 1.5f, Z(x + 1.5f, y + 1.5f) }, d = { x, y + 1.5f, Z(x, y + 1.5f) };
            float n = FBM(x * 0.2f, y * 0.2f, 83);
            Color cc = cata ? Shade(Mix(Color{ 70, 62, 54, 255 }, Color{ 54, 58, 50, 255 }, n), 0.5f + 0.4f * n) : Shade(Mix(Color{ 40, 48, 64, 255 }, Color{ 30, 66, 74, 255 }, n), 0.5f + 0.4f * n);
            fm.Quad(a, b2, c, d, cc);
        }
}
