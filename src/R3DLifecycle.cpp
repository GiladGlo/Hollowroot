// Hollowroot - renderer lifecycle: Init (shaders, models, shadow map), FreeLevel, Unload, LoadScene/UnloadScene
#include "R3DInternal.h"

#include "R3DShaders.h"

void Renderer::Init() {
    lit = LoadShaderFromMemory(LIT_VS, LIT_FS);
    cliffShader = LoadShaderFromMemory(CLIFF_VS, CLIFF_FS);
    cliffShader.locs[SHADER_LOC_MAP_NORMAL]=GetShaderLocation(cliffShader,"stoneAtlas");
    depthSh = LoadShaderFromMemory(DEPTH_VS, DEPTH_FS);
    // Fixed loop counts let the driver precompute the spiral sample offsets.
    postFull = LoadShaderFromMemory(nullptr, (std::string("#version 330\n#define postSamples 48\n") + POST_FS).c_str());
    postLow = LoadShaderFromMemory(nullptr, (std::string("#version 330\n#define postSamples 24\n") + POST_FS).c_str());
    fxaa = LoadShaderFromMemory(nullptr, FXAA_FS);
    locSunDir = GetShaderLocation(lit, "sunDir");
    locSunCol = GetShaderLocation(lit, "sunColor");
    locSkyAmb = GetShaderLocation(lit, "skyAmb");
    locGndAmb = GetShaderLocation(lit, "groundAmb");
    locView = GetShaderLocation(lit, "viewPos");
    locFog = GetShaderLocation(lit, "fogColor");
    locFogNear = GetShaderLocation(lit, "fogNear");
    locFogFar = GetShaderLocation(lit, "fogFar");
    locLightVP = GetShaderLocation(lit, "lightVP");
    locShadowMap = GetShaderLocation(lit, "shadowMap");
    locShadowTexel = GetShaderLocation(lit, "shadowTexel");
    locNumLights = GetShaderLocation(lit, "numLights");
    locLightPos = GetShaderLocation(lit, "lightPos");
    locLightCol = GetShaderLocation(lit, "lightCol");
    locEmissive = GetShaderLocation(lit, "emissive");
    locTime = GetShaderLocation(lit, "uTime");
    locDepthTime = GetShaderLocation(depthSh, "uTime");

    BuildHollowKing();
    kingBar=LoadTexture("assets/ui/hollow_king_bar.png");
    if(kingBar.id) SetTextureFilter(kingBar,TEXTURE_FILTER_BILINEAR);
    cube = LoadModelFromMesh(GenMeshCube(1, 1, 1));
    sphere = LoadModelFromMesh(GenMeshSphere(0.5f, 10, 14));

    {   // Eroded fieldstone, deliberately without planar box faces or machined bevels.
        MB mb;
        mb.Blob({ 0, 0, 0 }, { 0.5f, 0.5f, 0.5f }, WHITE, 0, 731, 7, 11);
        // Weather rounds protruding corners while retaining broad broken facets.
        for (size_t i = 0; i < mb.p.size(); i += 3) {
            Vector3 q = { mb.p[i], mb.p[i + 1], mb.p[i + 2] };
            const float radius = Vector3Length(q);
            q = Vector3Scale(q, (0.5f + (radius - 0.5f) * 0.55f) / radius);
            mb.p[i] = q.x; mb.p[i + 1] = q.y; mb.p[i + 2] = q.z;
        }
        for (size_t i = 0; i < mb.p.size(); i += 9) {
            const Vector3 a = { mb.p[i], mb.p[i + 1], mb.p[i + 2] };
            const Vector3 b = { mb.p[i + 3], mb.p[i + 4], mb.p[i + 5] };
            const Vector3 c = { mb.p[i + 6], mb.p[i + 7], mb.p[i + 8] };
            const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)));
            for (int k = 0; k < 3; ++k) { mb.n[i + k * 3] = n.x; mb.n[i + k * 3 + 1] = n.y; mb.n[i + k * 3 + 2] = n.z; }
        }
        for (size_t i = 0; i < mb.c.size(); i += 4) {
            const size_t v = i / 4 * 3;
            const float x = mb.p[v], y = mb.p[v + 1], z = mb.p[v + 2];
            const float wear = 0.78f + 0.22f * H((int)(x * 103), (int)(y * 103), (int)(z * 103));
            const bool lichen = y > 0.05f && H((int)(x * 23), (int)(y * 23), (int)(z * 23)) > 0.66f;
            mb.c[i] = U8(mb.c[i] * wear * (lichen ? 0.66f : 1.0f));
            mb.c[i + 1] = U8(mb.c[i + 1] * wear * (lichen ? 0.78f : 1.0f));
            mb.c[i + 2] = U8(mb.c[i + 2] * wear * (lichen ? 0.53f : 0.92f));
        }
        guardianStone = LoadModelFromMesh(mb.Build());
        // Bake fractures against the actual uneven surface once. They follow the stone rather than floating over it.
        const Vector2 paths[][5] = {
            { { -0.25f, 0.28f }, { -0.12f, 0.17f }, { -0.15f, 0.03f }, { 0.02f, -0.10f }, { 0.12f, -0.31f } },
            { { -0.15f, 0.03f }, { 0.01f, 0.06f }, { 0.09f, 0.17f }, { 0.19f, 0.21f }, { 0.26f, 0.29f } }
        };
        for (int side = 0; side < 2; ++side) {
            guardianVeins[side].clear();
            const float sign = side ? 1.0f : -1.0f;
            for (const auto& path : paths) for (int k = 0; k < 4; ++k) {
                const RayCollision a = GetRayCollisionMesh({ { path[k].x, path[k].y, sign * 2 }, { 0, 0, -sign } }, guardianStone.meshes[0], MatrixIdentity());
                const RayCollision b = GetRayCollisionMesh({ { path[k + 1].x, path[k + 1].y, sign * 2 }, { 0, 0, -sign } }, guardianStone.meshes[0], MatrixIdentity());
                if (a.hit && b.hit) {
                    guardianVeins[side].push_back(Vector3Add(a.point, { 0, 0, sign * 0.006f }));
                    guardianVeins[side].push_back(Vector3Add(b.point, { 0, 0, sign * 0.006f }));
                }
            }
        }
    }

    {   // portal ring: torus-like band in the XY plane
        MB mb;
        const int seg = 28;
        for (int i = 0; i < seg; ++i) {
            float a0 = 6.2832f * i / seg, a1 = 6.2832f * (i + 1) / seg;
            Vector3 o0 = { std::cos(a0), std::sin(a0), 0 }, o1 = { std::cos(a1), std::sin(a1), 0 };
            const float r0 = 0.88f, r1 = 1.0f, d = 0.06f;
            Vector3 a = Vector3Scale(o0, r0), b = Vector3Scale(o1, r0), c = Vector3Scale(o1, r1), e = Vector3Scale(o0, r1);
            auto Z = [](Vector3 v, float z) { return Vector3{ v.x, v.y, z }; };
            mb.Quad(Z(a, d), Z(e, d), Z(c, d), Z(b, d), WHITE);
            mb.Quad(Z(b, -d), Z(c, -d), Z(e, -d), Z(a, -d), WHITE);
            mb.Quad(Z(e, d), Z(e, -d), Z(c, -d), Z(c, d), WHITE);
        }
        ring = LoadModelFromMesh(mb.Build());
    }

    shadow.id = rlLoadFramebuffer();
    shadow.texture.width = shadow.texture.height = SHADOW_RES;
    rlEnableFramebuffer(shadow.id);
    shadow.depth.id = rlLoadTextureDepth(SHADOW_RES, SHADOW_RES, false);
    shadow.depth.width = shadow.depth.height = SHADOW_RES;
    shadow.depth.format = 19;
    shadow.depth.mipmaps = 1;
    rlFramebufferAttach(shadow.id, shadow.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferComplete(shadow.id);
    rlDisableFramebuffer();

    for (int i = 0; i < 70; ++i) motes.push_back({ { 0, 0, 0 }, H(i, 99) * 6.28f });
    InitSprites();
    BuildPlayerModel();
    BuildWizard();
    {
        Image gi = GenImageGradientRadial(64, 64, 0.0f, WHITE, BLANK);
        glowTex = LoadTextureFromImage(gi);
        UnloadImage(gi);
        SetTextureFilter(glowTex, TEXTURE_FILTER_BILINEAR);
        // fire puff: soft round falloff broken up by noise (flames, smoke)
        Image noise = GenImagePerlinNoise(64, 64, 17, 31, 5.0f);
        Color* np = LoadImageColors(noise);
        Image fi = GenImageColor(64, 64, BLANK);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                float dx = (x - 31.5f) / 31.5f, dy = (y - 31.5f) / 31.5f, d = std::sqrt(dx * dx + dy * dy);
                float a = std::clamp((1.0f - d) * 1.5f, 0.0f, 1.0f);
                a = a * a * (0.45f + 0.75f * np[y * 64 + x].r / 255.0f);
                ImageDrawPixel(&fi, x, y, { 255, 255, 255, (unsigned char)std::clamp(a * 255.0f, 0.0f, 255.0f) });
            }
        UnloadImageColors(np); UnloadImage(noise);
        fireTex = LoadTextureFromImage(fi);
        UnloadImage(fi);
        SetTextureFilter(fireTex, TEXTURE_FILTER_BILINEAR);
    }
    {   // lava: tileable noise -> black crust / glowing orange / yellow-hot veins (scrolled every frame)
        const int N = 128;
        auto Hs = [](int x, int y, int s) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffff) / 65535.0f; };
        auto VN = [&](float x, float y, int per, int s) {   // periodic value noise
            int xi = (int)std::floor(x), yi = (int)std::floor(y); float fx = x - xi, fy = y - yi;
            fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
            auto G = [&](int a, int b) { return Hs(((a % per) + per) % per, ((b % per) + per) % per, s); };
            return (G(xi, yi) * (1 - fx) + G(xi + 1, yi) * fx) * (1 - fy) + (G(xi, yi + 1) * (1 - fx) + G(xi + 1, yi + 1) * fx) * fy;
        };
        Image lavaImg = GenImageColor(N, N, BLACK);
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                float u = x / (float)N, v = y / (float)N, n = 0, a = 0.5f;
                for (int o = 0; o < 4; ++o) { int per = 4 << o; n += a * VN(u * per, v * per, per, 11 + o); a *= 0.5f; }
                n /= 0.9375f;
                float vein = 1.0f - std::fabs(VN(u * 6, v * 6, 6, 41) - 0.5f) * 2.0f;          // ridged: bright cracks
                float hot = std::clamp((n - 0.42f) * 3.0f, 0.0f, 1.0f) * 0.75f + std::pow(vein, 6.0f) * 0.6f;
                hot = std::clamp(hot, 0.0f, 1.0f);
                Color c = hot < 0.25f ? Color{ (unsigned char)(30 + 160 * hot), (unsigned char)(10 + 20 * hot), 8, 255 }
                        : hot < 0.7f ? Color{ (unsigned char)(70 + 185 * (hot - 0.25f) / 0.45f), (unsigned char)(15 + 95 * (hot - 0.25f) / 0.45f), 10, 255 }
                        : Color{ 255, (unsigned char)(110 + 120 * (hot - 0.7f) / 0.3f), (unsigned char)(10 + 110 * (hot - 0.7f) / 0.3f), 255 };
                ImageDrawPixel(&lavaImg, x, y, c);
            }
        lavaTex = LoadTextureFromImage(lavaImg);
        UnloadImage(lavaImg);
        GenTextureMipmaps(&lavaTex);
        SetTextureFilter(lavaTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(lavaTex, TEXTURE_WRAP_REPEAT);
        // single leaf (white, tinted per leaf): pointed oval, midrib, side veins, darker rim, stem
        Image li = GenImageColor(64, 64, BLANK);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x) {
                float u = (x - 32) / 29.0f, v = (y - 32) / 29.0f;
                float wdt = 0.48f * std::pow(std::max(0.0f, 1 - u * u), 0.75f) * (1 + 0.08f * std::sin(u * 14));
                if (u < -0.82f && u > -1.05f && std::fabs(v) < 0.045f) { ImageDrawPixel(&li, x, y, { 150, 130, 100, 255 }); continue; }
                if (std::fabs(v) >= wdt || u < -0.9f) continue;
                float sh = 0.82f + 0.18f * (1 - std::fabs(v) / wdt);
                if (std::fabs(v) < 0.03f) sh *= 0.72f;
                else if (std::fabs(std::fmod(u * 3.5f + std::fabs(v) * 2.6f + 10, 1.0f) - 0.5f) < 0.05f) sh *= 0.84f;
                if (std::fabs(v) > wdt - 0.05f) sh *= 0.8f;
                unsigned char cv = (unsigned char)(255 * sh);
                ImageDrawPixel(&li, x, y, { cv, cv, cv, 255 });
            }
        {                                                     // ice crystal: 6-sided prism with a pointed tip
            MB cm;
            const int n = 6;
            for (int i = 0; i < n; ++i) {
                float a0 = 6.2832f * i / n, a1 = 6.2832f * (i + 1) / n;
                Vector3 b0 = { std::cos(a0), 0, std::sin(a0) }, b1 = { std::cos(a1), 0, std::sin(a1) };
                Vector3 m0 = { b0.x * 0.82f, 0.72f, b0.z * 0.82f }, m1 = { b1.x * 0.82f, 0.72f, b1.z * 0.82f };
                // Keep the existing faces; let the crown catch more light than the base.
                const Color face = Shade(WHITE, 0.64f + 0.25f * H(i, 73));
                QuadC(cm, b0, b1, m1, m0, Shade(face, 0.80f), Shade(face, 0.86f), face, face);
                TriC(cm, m0, m1, { 0, 1, 0 }, face, Mix(face, WHITE, 0.28f), WHITE);
            }
            crystalM = LoadModelFromMesh(cm.Build());
        }
        {                                                     // rune circle: rings, a hexagram and glyph strokes
            Image ri = GenImageColor(256, 256, BLANK);
            Color wc = { 255, 255, 255, 255 };
            for (int t = 0; t < 4; ++t) { ImageDrawCircleLines(&ri, 128, 128, 123 - t, wc); ImageDrawCircleLines(&ri, 128, 128, 113 - t, wc); ImageDrawCircleLines(&ri, 128, 128, 73 - t, wc); }
            for (int k = 0; k < 6; ++k) {
                float a0 = 6.2832f * k / 6, a1 = 6.2832f * (k + 2) / 6;
                for (int t = -2; t <= 2; ++t)
                    ImageDrawLine(&ri, 128 + (int)(std::cos(a0) * 111) + t, 128 + (int)(std::sin(a0) * 111), 128 + (int)(std::cos(a1) * 111) + t, 128 + (int)(std::sin(a1) * 111), wc);
            }
            for (int k = 0; k < 28; ++k) {                    // glyphs in the outer band
                float a = 6.2832f * k / 28;
                for (int q = 0; q < 3; ++q) {
                    float r0 = 98 + 10 * H(k, q, 1), r1 = 98 + 10 * H(k, q, 2), da = 0.06f * (H(k, q, 3) - 0.5f);
                    for (int t = 0; t < 2; ++t)
                        ImageDrawLine(&ri, 128 + (int)(std::cos(a) * r0) + t, 128 + (int)(std::sin(a) * r0), 128 + (int)(std::cos(a + da) * r1) + t, 128 + (int)(std::sin(a + da) * r1), wc);
                }
            }
            runeTex = LoadTextureFromImage(ri);
            UnloadImage(ri);
            GenTextureMipmaps(&runeTex);
            SetTextureFilter(runeTex, TEXTURE_FILTER_TRILINEAR);
        }
        leafOneTex = LoadTextureFromImage(li);
        UnloadImage(li);
        GenTextureMipmaps(&leafOneTex);
        SetTextureFilter(leafOneTex, TEXTURE_FILTER_TRILINEAR);
    }
    BuildWolfModel();
    BuildSpiderModels();
    BuildLizardModels();
    BuildRuinsEnemyModels();
    BuildGolemModels();
    locEnemyFill = GetShaderLocation(lit, "enemyFill");
    BuildCaveLedgeTextures();
    BuildRoadTextures();
    BuildBridgeTextures();
    for(int i=0;i<2;++i) {
        Shader shader=i?depthSh:lit;auto& u=bridgeUniforms[i];
        u.enabled=GetShaderLocation(shader,"uBridgeOn");u.span=GetShaderLocation(shader,"uBridgeSpan");
        u.loads=GetShaderLocation(shader,"uBridgeLoads[0]");u.clock=GetShaderLocation(shader,"uBridgeClock");u.sway=GetShaderLocation(shader,"uBridgeSway");
    }
    locRoadWater=GetShaderLocation(lit,"surfaceWater");
    locSurfaceGloss = GetShaderLocation(lit, "surfaceGloss");
    LoadHero();
    LoadCreatures();
    BuildHawkModels();
    BuildRuinsAnatomy();
    if(!ruinsWolfMeshes.empty()) {
        Mesh* original=wolfRig.m.meshes;wolfRig.m.meshes=ruinsWolfMeshes.data();
        BuildRuinsWolfCoat();wolfRig.m.meshes=original;
    } else BuildRuinsWolfCoat();
    {
        Image ci=GenCypressSprays();
        cypressTex=LoadTextureFromImage(ci);UnloadImage(ci);
        GenTextureMipmaps(&cypressTex);SetTextureFilter(cypressTex,TEXTURE_FILTER_ANISOTROPIC_4X);SetTextureWrap(cypressTex,TEXTURE_WRAP_CLAMP);
        Image la = GenLeafAtlas();
        leafTex = LoadTextureFromImage(la);
        UnloadImage(la);
        GenTextureMipmaps(&leafTex);
        SetTextureFilter(leafTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(leafTex, TEXTURE_WRAP_CLAMP);
        Image ba = GenBarkAtlas();
        barkTex = LoadTextureFromImage(ba);
        UnloadImage(ba);
        GenTextureMipmaps(&barkTex);
        SetTextureFilter(barkTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(barkTex, TEXTURE_WRAP_REPEAT);
        Image ga = GenGroundAtlas();
        groundTex = LoadTextureFromImage(ga);
        UnloadImage(ga);
        GenTextureMipmaps(&groundTex);
        SetTextureFilter(groundTex, TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(groundTex, TEXTURE_WRAP_CLAMP);
        groundSh = LoadShaderFromMemory(GROUND_VS, GROUND_FS);
        foliageSh = LoadShaderFromMemory(FOLIAGE_VS, FOLIAGE_FS);
        foliageDepth = LoadShaderFromMemory(FOLIAGE_DEPTH_VS, FOLIAGE_DEPTH_FS);
    }
}

void Renderer::FreeLevel() {
    throneWardBlend=0;
    guardianTurns.clear();
    hawkFlight.clear();
    for(auto& bridge:bridgeModels){bridge.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture={};bridge.model.materials[0].maps[MATERIAL_MAP_NORMAL].texture={};UnloadModel(bridge.model);}
    bridgeModels.clear();enemyBridgeOffsets.clear();bridgeActorOffset=playerBridgeOffset=Vector3{};
    for (auto& m : chunks) UnloadModel(m);
    for (auto& m : caveLedgeChunks) if (m.meshCount) UnloadModel(m);
    caveLedgeChunks.clear();
    for(auto* list:{&roadChunks,&roadWetChunks}) {
        for(auto& m:*list) if(m.meshCount) {
            // Road materials share persistent textures across chunks and level transitions.
            m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture={};
            m.materials[0].maps[MATERIAL_MAP_NORMAL].texture={};
            UnloadModel(m);
        }
        list->clear();
    }
    for (auto& m : waterChunks) UnloadModel(m);
    for (auto& m : fgChunks) if (m.meshCount) UnloadModel(m);
    for (auto& m : barkChunks) if (m.meshCount) { m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; UnloadModel(m); }
    for (auto& m : leafChunks) if (m.meshCount) { m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; UnloadModel(m); }
    for (auto& m : groundChunks) { m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; UnloadModel(m); }
    for(auto& m:cypressChunks)if(m.meshCount){m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture={};UnloadModel(m);}
    cypressChunks.clear();cypressTrees.clear();
    chunks.clear(); waterChunks.clear(); fgChunks.clear(); barkChunks.clear(); leafChunks.clear(); groundChunks.clear();
    mushrooms.clear(); pits.clear(); platformGlows.clear(); caveCrystals.clear(); caveCeil.clear(); lavaSpans.clear(); caveShafts.clear(); caveMoss.clear(); riverY.clear(); torches.clear(); doorGlows.clear();
    for (auto& m : crumbleModels) if (m.meshCount) { m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = Texture2D{}; UnloadModel(m); }
    crumbleModels.clear(); crumbleCenter.clear();
    for (auto& rp : remPieces) UnloadModel(rp.m);
    remPieces.clear();
    chunkX0.clear();
    if (far.meshCount) UnloadModel(far);
    far = {};
    if (entranceCliff.meshCount) {
        entranceCliff.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture={};
        entranceCliff.materials[0].maps[MATERIAL_MAP_NORMAL].texture={};
        UnloadModel(entranceCliff);
        entranceCliff={};
    }
    if (setPiece.meshCount) UnloadModel(setPiece);
    setPiece = Model{};
    built = false;
}

void Renderer::Unload() {
    for(int i=0;i<14;++i) if(kingModels[i].meshCount) {
        kingModels[i].materials[0].maps[MATERIAL_MAP_DIFFUSE].texture={}; kingModels[i].materials[0].maps[MATERIAL_MAP_NORMAL].texture={};
        UnloadModel(kingModels[i]);
    }
    if(kingSwordBlade.meshCount)UnloadModel(kingSwordBlade);
    if(kingSwordRunes.meshCount)UnloadModel(kingSwordRunes);
    if(kingClothTex.id)UnloadTexture(kingClothTex);
    for(auto& texture:kingMetalTextures)if(texture.id)UnloadTexture(texture);
    if(throneSky.id)UnloadShader(throneSky);
    if(throneSeal.meshCount)UnloadModel(throneSeal);
    if(throneRuneStone.meshCount) {
        throneRuneStone.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture={};
        throneRuneStone.materials[0].maps[MATERIAL_MAP_NORMAL].texture={};
        UnloadModel(throneRuneStone);
    }
    if(throneChevronGlow.meshCount)UnloadModel(throneChevronGlow);
    if(throneMasonry.meshCount) {
        throneMasonry.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture={};
        throneMasonry.materials[0].maps[MATERIAL_MAP_NORMAL].texture={};
        UnloadModel(throneMasonry);
    }
    if(kingBar.id) UnloadTexture(kingBar);
    FreeLevel();
    UnloadSprites();
    for(auto& m:wizardModels) UnloadModel(m);
    for (auto& m : pm) UnloadModel(m);
    for (auto& texture : wearableTextures) if (texture.id) UnloadTexture(texture);
    UnloadTexture(glowTex); UnloadTexture(fireTex); UnloadTexture(leafOneTex); UnloadTexture(runeTex); UnloadModel(crystalM);
    for (auto& m : wm) UnloadModel(m);
    UnloadModel(capeModel);
    for (auto& m : heroM) UnloadModel(m);
    UnloadRuinsAnatomy();
    UnloadHawkModels();
    for (Rig* r : { &wolfRig, &hawkRig }) if (r->ok) { UnloadModel(r->m); r->ok = false; }
    for (auto& m : goblinH.m) UnloadModel(m);
    UnloadTexture(bridgeTexture);UnloadTexture(bridgeNormal);
    UnloadTexture(cypressTex);
    UnloadTexture(leafTex); UnloadTexture(barkTex); UnloadTexture(groundTex); UnloadShader(groundSh);
    UnloadShader(foliageSh); UnloadShader(foliageDepth);
    for (auto& m : spiderAbdomen) UnloadModel(m);
    for (auto& m : spiderCarapace) UnloadModel(m);
    UnloadModel(spiderOrb); UnloadModel(spiderLeg); UnloadModel(spiderFuzz); UnloadModel(spiderLegFuzz);
    for (int f = 0; f < 3; ++f) for (int b = 0; b < 2; ++b) { UnloadTexture(spiderSkin[f][b]); UnloadTexture(spiderDetail[f][b]); }
    UnloadTexture(spiderLegSkin);
    UnloadTexture(caveLedgeTexture); UnloadTexture(caveLedgeDetail);
    for(auto& pair:roadTextures)for(auto& t:pair)UnloadTexture(t);
    for (auto& m : lizardHide) UnloadModel(m);
    for (auto& m : lizardBelly) UnloadModel(m);
    for (auto& m : lizardHead) UnloadModel(m);
    for (auto& m : lizardJaw) UnloadModel(m);
    UnloadModel(lizardTail); UnloadModel(lizardTooth);
    for (int f = 0; f < 3; ++f) for (int b = 0; b < 2; ++b) { UnloadTexture(lizardSkin[f][b]); UnloadTexture(lizardDetail[f][b]); }
    if(ruinsWolfCoat.meshCount) UnloadModel(ruinsWolfCoat);
    UnloadRuinsEnemyModels();
    UnloadGolemModels();
    UnloadModel(cube); UnloadModel(sphere); UnloadModel(ring); UnloadModel(guardianStone);
    UnloadShader(cliffShader);
    UnloadShader(lit); UnloadShader(depthSh); UnloadShader(postFull); UnloadShader(postLow); UnloadShader(fxaa);
    if (fxW) { UnloadRenderTexture(fxRT); fxW = fxH = 0; }
    if (outW) { UnloadRenderTexture(outRT); outW = outH = 0; }
    if (sceneW) UnloadScene();
    rlUnloadFramebuffer(shadow.id);
    rlUnloadTexture(shadow.depth.id);
}

void Renderer::LoadScene(int w, int h) {
    scene = RenderTexture2D{};
    scene.id = rlLoadFramebuffer();
    rlEnableFramebuffer(scene.id);
    scene.texture.id = rlLoadTexture(nullptr, w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    scene.texture.width = w; scene.texture.height = h;
    scene.texture.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8; scene.texture.mipmaps = 1;
    scene.depth.id = rlLoadTextureDepth(w, h, false);
    scene.depth.width = w; scene.depth.height = h; scene.depth.format = 19; scene.depth.mipmaps = 1;
    rlFramebufferAttach(scene.id, scene.texture.id, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferAttach(scene.id, scene.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    rlFramebufferComplete(scene.id);
    rlDisableFramebuffer();
    SetTextureFilter(scene.texture, TEXTURE_FILTER_BILINEAR);
    sceneW = w; sceneH = h;
}

void Renderer::UnloadScene() {
    rlUnloadFramebuffer(scene.id);
    rlUnloadTexture(scene.texture.id);
    rlUnloadTexture(scene.depth.id);
    sceneW = sceneH = 0;
}
