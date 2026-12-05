// Hollowroot - level geometry, Ruins Deep: catacombs, ruined city, far city/citadel
#include "R3DLevel.h"

// catacomb interior (Ruins Deep, depth 8): arcades of piers and arches, tombs, a vaulted ceiling
void Renderer::BuildCatacombChunk(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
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
}

// the ruined city behind the street (Ruins Deep above ground)
void Renderer::BuildRuinCityChunk(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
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
}

// far scenery, Ruins Deep: the city climbing the mountainside (7) / the citadel towers on the summit (9)
void Renderer::BuildFarRuins(Renderer::LevelCtx& lc, MB& fm) {
    LEVEL_LOCALS(lc);
    const float wUnits = (float)L.w;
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
    if (world::RegionStep(L.depth) == 0) fm.Quad({ -80, -10, -88 }, { wUnits + 80, -10, -88 }, { wUnits + 80, 5.0f, -88 }, { -80, 5.0f, -88 }, { 150, 140, 100, 255 });   // the lower slopes, dry grass
}
