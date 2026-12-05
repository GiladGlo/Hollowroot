// Hollowroot - level geometry, Whispering Forest (+ above-ground foreground foliage, also used by the ruined city)
#include "R3DLevel.h"

// background forest (kept clear of the stream)
void Renderer::BuildForestChunk(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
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
}

// foreground framing foliage above ground (forest + ruins), blurred by depth of field
void Renderer::BuildForegroundFoliage(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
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
}

// far scenery, forest: ridge of conifer silhouettes
void Renderer::BuildFarForest(Renderer::LevelCtx& lc, MB& fm) {
    LEVEL_LOCALS(lc);
    const float wUnits = (float)L.w;
    for (float x = -60; x < wUnits + 60 && !ruin; x += 2.2f) {
        int s = (int)(x * 10) + 7777;
        float base = 6.0f + 3.0f * std::sin(x * 0.05f);
        fm.Cone({ x + H(s, 1) * 2, base - 1, -75 - 10 * H(s, 2) }, 2.2f + H(s, 3) * 1.5f, 9 + 8 * H(s, 4), 7, pal.conifer[s % 3], 255, s);
    }
    if (!ruin) fm.Quad({ -80, -10, -72 }, { wUnits + 80, -10, -72 }, { wUnits + 80, 7.0f, -72 }, { -80, 7.0f, -72 }, Shade(pal.conifer[2], 0.8f));
}
