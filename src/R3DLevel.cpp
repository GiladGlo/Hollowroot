// Hollowroot - level geometry: Renderer::Build (setup, chunk loop, upload) + LevelCtx helpers. Sections: R3DLevelTerrain.cpp,
// R3DLevelProps.cpp, R3DLevelForest.cpp, R3DLevelCaves.cpp, R3DLevelRuins.cpp; shared context in R3DLevel.h
#include "R3DLevel.h"

void Renderer::Build(const Game& g) {
    FreeLevel();
    const world::Level& L = g.lvl;
    levelRows = L.h;
    builtSeed = L.seed;
    builtDepth = L.depth;
    region = world::Region(L.depth);
    under = world::Underground(L.depth);
    if (L.throneTerrace) { built=true; return; }
    LevelCtx lc(*this, g);
    lc.cave = under;                                                  // underground geometry: crystal caves, and the catacombs of Ruins Deep
    lc.crys = region == 1;                                            // crystal-cave dressing (crystals, lava, glowing moss)
    lc.ruin = region == 2; lc.cata = lc.ruin && under;
    lc.pal = MakePalette(L.depth);
    lc.h = L.h;
    const int h = L.h;
    const bool cave = lc.cave, crys = lc.crys, ruin = lc.ruin, cata = lc.cata;
    const std::vector<float>& backH = lc.backH;
    for (const auto& lv : L.lava) lavaSpans.push_back({ (float)lv.x0, (float)(lv.x1 + 1), (float)(h - lv.row) - 0.3f });

    // smoothed height of the background ground per column
    lc.backH.assign(L.w, 0.0f);
    {
        auto& bh = lc.backH;
        for (int x = 0; x < L.w; ++x) {
            float sum = 0; int n = 0;
            for (int k = -6; k <= 6; ++k) {
                int c = std::clamp(x + k, 0, L.w - 1);
                if (L.surf[c] >= 0) { sum += (float)(h - L.surf[c]); ++n; }
            }
            bh[x] = (n ? sum / n : 6.0f) + 0.6f * std::sin(x * 0.13f) + 0.3f;
        }
    }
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

    lc.nChunks = (L.w + world::CHUNK_W - 1) / world::CHUNK_W;
    for (int ci = 0; ci < lc.nChunks; ++ci) {
        ChunkCtx kc;
        kc.ci = ci; kc.c0 = ci * world::CHUNK_W; kc.c1 = std::min(L.w, kc.c0 + world::CHUNK_W);
        BuildChunkTerrain(lc, kc);
        BuildChunkProps(lc, kc);
        if (cata) BuildCatacombChunk(lc, kc);                         // backgrounds by region
        else if (cave) BuildCaveChunk(lc, kc);
        else if (ruin) BuildRuinCityChunk(lc, kc);
        else BuildForestChunk(lc, kc);
        if (cave) BuildCaveForeground(lc, kc);
        else BuildForegroundFoliage(lc, kc);
        FinishChunk(lc, kc);
    }

    {                                                                 // ---- set pieces: Ruins Deep: the way in and the way out
        MB sp;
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
        BuildFarCave(lc, fm);
        far = LoadModelFromMesh(fm.Build());
        built = true;
        return;
    }
    if (ruin) BuildFarRuins(lc, fm);
    else BuildFarForest(lc, fm);
    BuildFarMountains(lc, fm);
    far = LoadModelFromMesh(fm.Build());
    built = true;
}

// apron start barrier, ruin road, then upload this chunk's meshes as models
void Renderer::FinishChunk(Renderer::LevelCtx& lc, Renderer::ChunkCtx& kc) {
    LEVEL_LOCALS(lc);
    CHUNK_LOCALS(kc);
    if (L.apron>0 && L.apron>=c0 && L.apron<c1) {
        MB stone;
        MB& dressing=L.depth<=3 ? tm.leaf : region==0 ? tm.bark : mb;
        BuildStartBarrier(stone, dressing, L);
        entranceCliff=LoadModelFromMesh(stone.Build());
        entranceCliff.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=golemTextures[0][0];
        entranceCliff.materials[0].maps[MATERIAL_MAP_NORMAL].texture=groundTex;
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

// ---------------------------------------------------------------- LevelCtx helpers (were lambdas inside Build)
void Renderer::LevelCtx::forestTree(TreeMB& tree, Vector3 base, float height, int seed) const {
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
}

float Renderer::LevelCtx::LavaDist(float px) const {                // distance (tiles) to the nearest lava flow, 99 if none
    float d = 99; for (const auto& lv : L.lava) d = std::min(d, std::max({ (float)lv.x0 - px, px - (float)(lv.x1 + 1), 0.0f })); return d;
}

void Renderer::LevelCtx::BankCrystal(Vector3 p, float size, int seed, bool light) {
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
    CrystalCluster(r.caveCrystals,p,size,seed,light);
}

// ground under a vertical prop of radius rad at x: the lowest surface it covers, or the ravine floor over a pit
// (trunks always reach the ground: no floating trees)
float Renderer::LevelCtx::GroundUnder(float x, float rad) const {
    float gmin = 1e9f;
    for (int c = (int)std::floor(x - rad); c <= (int)std::floor(x + rad); ++c) gmin = std::min(gmin, Top(c));
    return gmin < -5 ? -9.6f : gmin;
}

// Carved crypt risers meet their collision face through the walking lane.
// Keep the eroded corners toward the backs of the steps.
float Renderer::LevelCtx::cryptEdge(float offset, float z, bool pit) const {
    if (!cata || pit || offset <= 0) return offset;
    return offset * std::clamp((-z-0.65f)/0.85f,0.f,1.f);
}

// natural edges: where a column drops to a lower neighbour, the edge outline wanders (mostly eroded back, sometimes
// overhanging) and pit walls lean inward as they go down, so pits read as rocky ravines instead of boxes
float Renderer::LevelCtx::EdgeShift(int x, int side, float y, float z) const {   // signed x offset of the wall/edge at (y, z)
    int nx = side ? x + 1 : x - 1;
    if (nx < 0 || nx >= L.w) return 0.0f;
    float top = Top(x), lo = Top(nx);
    if (lo >= top) return 0.0f;
    bool pit = lo < -5;
    float fade = pit ? 1.0f : std::clamp((y - lo) * 2.0f, 0.0f, 1.0f);
    float inward = pit ? std::min(0.55f, (top - y) * 0.09f) + 0.25f * (FBM(y * 0.7f, z * 0.5f + xs_seed(x, side), 27) - 0.5f) * std::min(1.0f, (top - y)) : 0.0f;
    return (side ? 1.0f : -1.0f) * cryptEdge(EdgeE(side ? x + 1.0f : (float)x, z) * fade + inward,z,pit);
}


// far scenery above ground: ridged mountain range with forested foothills, rock faces and snow caps
void Renderer::BuildFarMountains(Renderer::LevelCtx& lc, MB& fm) {
    LEVEL_LOCALS(lc);
    const float wUnits = (float)L.w;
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
}

