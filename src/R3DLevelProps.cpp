// Hollowroot - level geometry, all regions: platforms and props per chunk
#include "R3DLevel.h"

// platforms, golem lair crystals, bridges, lava sources, climbing trees, decor, the fallen adventurer
void Renderer::BuildChunkProps(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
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
            int lairCrumb = -1;                                        // the golem pit's crumbling ledge: its own model, so it can fall and regrow
            for (size_t k = 0; k < L.crumbles.size(); ++k) if (L.crumbles[k].lair && L.crumbles[k].x0 == x && L.crumbles[k].row == y) lairCrumb = (int)k;
            if (lairCrumb >= 0 && cave) {
                MB cm;
                BuildCaveLedge(cm, (float)x, (float)(xe + 1), (float)(h - y), x * 131 + y, GroundUnder, caveCrystals);
                if (crumbleModels.size() < L.crumbles.size()) { crumbleModels.resize(L.crumbles.size(), Model{}); crumbleCenter.resize(L.crumbles.size(), Vector3{}); }
                if (!cm.Empty()) {
                    crumbleModels[lairCrumb] = LoadModelFromMesh(cm.Build());
                    crumbleCenter[lairCrumb] = { (x + xe + 1) * 0.5f, (float)(h - y) - 0.2f, -0.5f };
                }
                continue;
            }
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
            const bool overLair=L.lair.on && b.x0<=L.lair.x0 && b.x1>=L.lair.x0;   // the golem's bridge: front rail gap over the first ledge down
            MB mesh;BuildBridge(mesh,(float)b.x0,(float)(b.x1+1),(float)(h-b.row),region,cave,b.x0*7+b.row,platformGlows,L.depth==6,
                                overLair?L.lair.x0-0.1f:-1.f,overLair?L.lair.x0+3.1f:-1.f);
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
        { MB rem; BuildRemains(rem, b, g.remainsFacing, sd); BuildRemainsPieces(rem, b); }   // own pieces: they crumble when the soul is released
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
}
