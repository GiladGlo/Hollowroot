// Hollowroot - renderer lifecycle, shaders, frame setup, sky, world pass, HUD-in-world, Draw()
#include "R3DInternal.h"

#include "R3DShaders.h"

// ================================================================== lifecycle

void Renderer::Init() {
    lit = LoadShaderFromMemory(LIT_VS, LIT_FS);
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
    chunkX0.clear();
    if (built) UnloadModel(far);
    if (setPiece.meshCount) UnloadModel(setPiece);
    setPiece = Model{};
    built = false;
}

void Renderer::Unload() {
    FreeLevel();
    UnloadSprites();
    for (auto& m : pm) UnloadModel(m);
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
    UnloadShader(lit); UnloadShader(depthSh); UnloadShader(postFull); UnloadShader(postLow); UnloadShader(fxaa);
    if (fxW) { UnloadRenderTexture(fxRT); fxW = fxH = 0; }
    if (sceneW) UnloadScene();
    rlUnloadFramebuffer(shadow.id);
    rlUnloadTexture(shadow.depth.id);
}

Vector3 Renderer::W(float px, float py, float z) const {
    return Vector3Add({ px / world::TILE, levelRows - py / world::TILE, z },bridgeActorOffset);
}

void Renderer::ApplyShader(Shader s) {
    for (auto& m : ruinsEnemyMesh) if(m.meshCount) m.materials[0].shader = s;
    if(ruinsWolfCoat.meshCount) ruinsWolfCoat.materials[0].shader = s;
    for(auto& m:trollLimbs)if(m.meshCount)m.materials[0].shader=s;
    for(auto& bridge:bridgeModels)bridge.model.materials[0].shader=s;
    cube.materials[0].shader = s;
    sphere.materials[0].shader = s;
    for (auto& m : spiderAbdomen) m.materials[0].shader = s;
    for (auto& m : spiderCarapace) m.materials[0].shader = s;
    for (Model* m : { &spiderOrb, &spiderLeg, &spiderFuzz, &spiderLegFuzz }) m->materials[0].shader = s;
    for (auto& m : lizardHide) m.materials[0].shader = s;
    for (auto& m : lizardBelly) m.materials[0].shader = s;
    for (auto& m : lizardHead) m.materials[0].shader = s;
    for (auto& m : lizardJaw) m.materials[0].shader = s;
    lizardTail.materials[0].shader = s; lizardTooth.materials[0].shader = s;
    guardianStone.materials[0].shader = s;
    for(auto& m:hawkModels)if(m.meshCount)m.materials[0].shader=s;
    for(auto& m:golemRock)m.materials[0].shader=s;
    for(auto& m:golemFault)m.materials[0].shader=s;
    golemQuartz.materials[0].shader=s;
    ring.materials[0].shader = s;
    if (crystalM.meshCount) crystalM.materials[0].shader = s;
    for (auto& m : pm) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : wm) if (m.meshCount) m.materials[0].shader = s;
    if (capeModel.meshCount) capeModel.materials[0].shader = s;
    for (auto& m : heroM) for (int i = 0; i < m.materialCount; ++i) m.materials[i].shader = s;
    for (Rig* r : { &wolfRig, &hawkRig }) if (r->ok) for (int i = 0; i < r->m.materialCount; ++i) r->m.materials[i].shader = s;
    for (auto& m : goblinH.m) for (int i = 0; i < m.materialCount; ++i) m.materials[i].shader = s;
    if (built) far.materials[0].shader = s;
    for (auto& m : chunks) m.materials[0].shader = s;
    for (auto& m : caveLedgeChunks) if (m.meshCount) m.materials[0].shader = s;
    for(auto* list:{&roadChunks,&roadWetChunks})for(auto& m:*list)if(m.meshCount)m.materials[0].shader=s;
    for (auto& m : waterChunks) m.materials[0].shader = s;
    for (auto& m : fgChunks) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : barkChunks) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : crumbleModels) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : groundChunks) m.materials[0].shader = (s.id == depthSh.id) ? depthSh : groundSh;
    for (auto& m : leafChunks) if (m.meshCount) m.materials[0].shader = (s.id == depthSh.id) ? foliageDepth : foliageSh;
    for(auto& m:cypressChunks)if(m.meshCount)m.materials[0].shader=(s.id==depthSh.id)?foliageDepth:foliageSh;
}

void Renderer::Part(Model& m, const Matrix& t, Color c, float emissive) {
    if (shadowPass && emissive > 0) return;
    if (!shadowPass && emissive != curEmissive) {
        SetShaderValue(lit, locEmissive, &emissive, SHADER_UNIFORM_FLOAT);
        curEmissive = emissive;
    }
    m.transform = t;
    DrawModel(m, { 0, 0, 0 }, 1.0f, c);
}

// ================================================================== characters

void Renderer::DrawPlayer(const Game& g) {
    const Player& p = g.pl;
    if (!shadowPass && p.invuln > 0 && p.rollT <= 0 && std::fmod(g.time, 0.12f) < 0.06f) return;
    const bool hurt = p.hurtFlash > 0;
    if (useSprites && sPlayer.ok) {
        Vector3 ft = W(p.box.x + p.box.w / 2, p.box.y + p.box.h);
        if (hurt) DrawSprite(sPlayer, "hurt", 0, true, g.time, ft, p.facing, 0.6f);
        else if (p.rollT > 0) DrawSprite(sPlayer, "roll", 1.0f - p.rollT / 0.30f, false, 0, ft, p.facing, 0);
        else if (p.attackT > 0) {
            const char* n = p.combo == 3 ? "attack3" : p.combo == 2 ? "attack2" : "attack1";
            DrawSprite(sPlayer, n, 1.0f - p.attackT / (p.combo == 3 ? 0.36f : 0.28f), false, 0, ft, p.facing, 0);
        } else if (p.bowAnim > 0) DrawSprite(sPlayer, "bow", 1.0f - p.bowAnim / BOW_ANIM, false, 0, ft, p.facing, 0);
        else if (!p.onGround) DrawSprite(sPlayer, "jump", p.vel.y < 0 ? 0.25f : 0.75f, false, 0, ft, p.facing, 0);
        else if (std::fabs(p.vel.x) > 20) DrawSprite(sPlayer, "run", std::fmod(runPhase / (2 * PI), 1.0f), false, 0, ft, p.facing, 0);
        else DrawSprite(sPlayer, "idle", 0, true, g.time, ft, p.facing, 0);
        return;
    }
    if (heroOk && useHero) DrawHero(g);
    else DrawPlayerHD(g);
}

void Renderer::DrawWolf(const Game& g, const Enemy& e) {
    if (e.flying) { DrawBird(g, e); return; }
    static const Color body[3] = { { 136, 124, 112, 255 }, { 84, 74, 96, 255 }, { 46, 36, 70, 255 } };
    static const Color belly[3] = { { 196, 186, 170, 255 }, { 130, 116, 136, 255 }, { 86, 60, 120, 255 } };
    static const Color eye[3] = { { 255, 220, 110, 255 }, { 255, 140, 50, 255 }, { 255, 40, 90, 255 } };
    const bool flash = e.hurtT > 0 || (e.ai == Enemy::Windup && std::fmod(g.time, 0.1f) < 0.05f);
    if (useSprites && sWolf[e.form].ok) {
        const Sheet& sh = sWolf[e.form];
        Vector3 ft = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
        float fl = flash ? 0.6f : 0;
        if (e.hurtT > 0) DrawSprite(sh, "hurt", 0, true, g.time, ft, e.facing, fl, e.scale);
        else if (e.ai == Enemy::Windup) DrawSprite(sh, "windup", 1.0f - e.aiT / 0.35f, false, 0, ft, e.facing, fl, e.scale);
        else if (e.ai == Enemy::Lunge) DrawSprite(sh, "lunge", 1.0f - e.aiT / 0.3f, false, 0, ft, e.facing, fl, e.scale);
        else if (std::fabs(e.vel.x) > 20) DrawSprite(sh, "run", 0, true, g.time + e.box.x * 0.01f, ft, e.facing, fl, e.scale);
        else DrawSprite(sh, "idle", 0, true, g.time + e.box.x * 0.01f, ft, e.facing, fl, e.scale);
        if (!shadowPass && e.elite) glows.push_back({ Vector3Add(ft, { 0, 0.45f * e.scale, 0 }), 0.9f * e.scale, { 255, 200, 60, (unsigned char)(50 + 25 * std::sin(g.time * 5)) } });
        return;
    }
    DrawWolfHD(g, e);
}

// ================================================================== frame

void Renderer::SetupFrame(const Game& g) {
    const int d = g.depth;
    // palette: depth 1 day, 2 golden, 3 dusk, 4+ night (Rootways)
    struct Key { Color top, hor, glow; Vector3 sun, sky, gnd, dir; };
    const Key keys[4] = {
        { { 88, 146, 214, 255 }, { 222, 226, 206, 255 }, { 255, 244, 214, 255 }, { 1.05f, 0.95f, 0.80f }, { 0.44f, 0.50f, 0.62f }, { 0.30f, 0.26f, 0.20f }, { 0.45f, -0.85f, -0.40f } },
        { { 84, 120, 196, 255 }, { 250, 206, 150, 255 }, { 255, 214, 150, 255 }, { 1.10f, 0.86f, 0.62f }, { 0.42f, 0.44f, 0.58f }, { 0.30f, 0.22f, 0.16f }, { 0.60f, -0.65f, -0.45f } },
        { { 58, 46, 104, 255 }, { 246, 140, 92, 255 }, { 255, 150, 90, 255 }, { 1.05f, 0.62f, 0.40f }, { 0.36f, 0.32f, 0.50f }, { 0.26f, 0.16f, 0.16f }, { 0.78f, -0.42f, -0.45f } },
        { { 10, 14, 34, 255 }, { 38, 52, 86, 255 }, { 190, 210, 255, 255 }, { 0.42f, 0.52f, 0.78f }, { 0.16f, 0.19f, 0.30f }, { 0.08f, 0.08f, 0.12f }, { -0.40f, -0.80f, -0.45f } },
    };
    // Whispering Forest: depth step 0 day, 1 dusk, 2 night. Crystal Caves: dark, cold crystal light, no sky.
    const Key caveKey = { { 6, 10, 18, 255 }, { 14, 24, 34, 255 }, { 120, 200, 255, 255 }, { 0.31f, 0.41f, 0.55f }, { 0.27f, 0.35f, 0.47f }, { 0.07f, 0.08f, 0.10f }, { 0.25f, -0.95f, -0.2f } };
    const Key ruinKey = { { 10, 7, 6, 255 }, { 32, 22, 16, 255 }, { 255, 170, 90, 255 }, { 0.34f, 0.24f, 0.16f }, { 0.28f, 0.29f, 0.32f }, { 0.12f, 0.115f, 0.12f }, { 0.30f, -0.92f, -0.25f } };
    region = world::Region(d);
    under = world::Underground(d);
    const int step = world::RegionStep(d);
    float t = region == 0 ? (step == 0 ? 0.0f : step == 1 ? 2.0f : 3.0f) : 3.0f;
    int k0 = std::min(2, (int)t);
    float f = t - k0;
    // Ruins Deep: 7 dawn over the mountainside city, 8 the catacombs (torchlight), 9 a storm over the summit citadel
    const Key dawnKey = { { 92, 104, 172, 255 }, { 255, 186, 150, 255 }, { 255, 204, 150, 255 }, { 1.15f, 0.82f, 0.62f }, { 0.48f, 0.44f, 0.58f }, { 0.30f, 0.22f, 0.18f }, { -0.78f, -0.38f, -0.50f } };
    const Key stormKey = { { 30, 34, 46, 255 }, { 80, 86, 104, 255 }, { 170, 190, 230, 255 }, { 0.42f, 0.46f, 0.58f }, { 0.30f, 0.32f, 0.40f }, { 0.13f, 0.13f, 0.15f }, { 0.30f, -0.90f, -0.32f } };
    const Key& ruinSel = !under ? (step == 0 ? dawnKey : stormKey) : ruinKey;
    const Key &A = region == 1 ? caveKey : region == 2 ? ruinSel : keys[k0], &B = region == 1 ? caveKey : region == 2 ? ruinSel : keys[k0 + 1];
    skyTop = Mix(A.top, B.top, f);
    skyHor = Mix(A.hor, B.hor, f);
    sunGlow = Mix(A.glow, B.glow, f);
    night = t >= 3 ? 1.0f : std::max(0.0f, t - 2.0f);
    if (region == 2 && !under) night = step == 0 ? 0.0f : 0.55f;
    Vector3 sunCol = Lerp3(A.sun, B.sun, f), sky = Lerp3(A.sky, B.sky, f), gnd = Lerp3(A.gnd, B.gnd, f);
    if (region == 2 && !under && g.flashT > 0) {                       // lightning: the whole summit lights up for a moment
        const float k = std::pow(g.flashT / 0.45f, 1.5f) * (0.6f + 0.4f * std::sin(g.flashT * 70));
        sunCol = Vector3Add(sunCol, Vector3Scale({ 0.9f, 0.95f, 1.1f }, 2.2f * k));
        sky = Vector3Add(sky, Vector3Scale({ 0.5f, 0.55f, 0.7f }, 1.2f * k));
        skyTop = Mix(skyTop, { 190, 200, 235, 255 }, 0.7f * k); skyHor = Mix(skyHor, { 220, 225, 245, 255 }, 0.6f * k);
    }
    sunDir = Vector3Normalize(Lerp3(A.dir, B.dir, f));
    fogCol = Vector3Lerp(V3(skyHor), V3(skyTop), 0.25f);

    // camera: slightly above and to the side of the gameplay plane
    Vector3 target = W(g.cam.x, g.cam.y, 0);
    target.y += 0.9f;
    if (g.shake > 0) { target.x += (H((int)(g.time * 60), 1) - 0.5f) * 0.18f; target.y += (H((int)(g.time * 60), 2) - 0.5f) * 0.18f; }
    cam.target = target;
    cam.position = Vector3Add(target, { 1.6f, 2.1f, 11.5f });
    cam.up = { 0, 1, 0 };
    cam.fovy = 40;
    cam.projection = CAMERA_PERSPECTIVE;
    if (creatureCloseup) for (const auto& e : g.enemies) if (e.alive) {
        target = W(e.box.x + e.box.w * 0.5f, e.box.y + e.box.h, 0);
        target.y += (e.kind >= 4 ? 1.45f : e.kind == 1 || e.kind == 3 ? 0.95f : 0.30f) * e.scale;
        if(e.flying)target=W(e.box.x+e.box.w*.5f,e.box.y+e.box.h*.5f,0.15f);
        cam.target = target;
        cam.position = Vector3Add(target, { -0.90f * e.facing, e.kind == 3 ? 0.40f : 0.85f, (e.kind >= 4 ? 6.6f : e.kind == 1 || e.kind == 3 ? 3.6f : 2.8f) * e.scale });
        if(e.flying)cam.position=Vector3Add(target,{-1.1f*e.facing,1.25f,3.4f});
        cam.fovy = 36;
        break;
    }

    if(cypressCloseup&&!cypressTrees.empty()) {
        const Vector4* selected=&cypressTrees.front();float best=1e9f;
        for(const auto& tree:cypressTrees){float score=tree.z>0?-100000.0f:std::fabs(tree.x-target.x)+std::fabs(tree.z+3.3f)*0.5f;if(score<best){best=score;selected=&tree;}}
        const auto& tree=*selected;
        target={tree.x,tree.y+tree.w*0.52f,tree.z};cam.target=target;
        cam.position=Vector3Add(target,{tree.w*0.10f,tree.w*0.015f,tree.w*1.72f});cam.fovy=36;
    }
    lightCam.target = target;
    lightCam.position = Vector3Subtract(target, Vector3Scale(sunDir, 60));
    lightCam.up = { 0, 1, 0 };
    lightCam.fovy = 36;
    lightCam.projection = CAMERA_ORTHOGRAPHIC;

    SetShaderValue(lit, locSunDir, &sunDir, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSunCol, &sunCol, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSkyAmb, &sky, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locGndAmb, &gnd, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locView, &cam.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locFog, &fogCol, SHADER_UNIFORM_VEC3);
    float fogNear = 16, fogFar = night > 0.5f ? 110.0f : 175.0f, texel = 1.0f / SHADOW_RES, tm = g.time;
    SetShaderValue(lit, locFogNear, &fogNear, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locFogFar, &fogFar, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locShadowTexel, &texel, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locTime, &tm, SHADER_UNIFORM_FLOAT);
    SetShaderValue(depthSh, locDepthTime, &tm, SHADER_UNIFORM_FLOAT);

    // point lights
    lights.clear();
    if (g.state != State::Title) {
        if (g.lvl.exitKind != 1 && g.lvl.exitKind != 2) lights.push_back({ Vector3Add(W(g.lvl.exit.x, g.lvl.exit.y), { 0, 1.1f, 0.6f }), 7.5f, { 0.65f, 0.4f, 1.0f }, 1.8f });
        if (world::Underground(g.depth)) CaveLights(g);
        if (region == 2) RuinLights(g);
        { int ug = world::Underground(g.depth) ? 1 : 0; SetShaderValue(groundSh, GetShaderLocation(groundSh, "underground"), &ug, SHADER_UNIFORM_INT); }
        if (g.remainsOk && !g.remainsFound)                   // the wisp's cold light just picks out the bones
            lights.push_back({ W(g.remains.x, g.remains.y - 26, -0.7f), 3.2f, { 0.6f, 0.8f, 1.0f }, 0.55f + 0.2f * std::sin(g.time * 1.7f) });
        lights.push_back({ W(g.campfire.x, g.campfire.y - 20, 0.2f), 7.0f, { 1.0f, 0.6f, 0.25f },
                           2.2f + 0.35f * std::sin(g.time * 17) + 0.2f * std::sin(g.time * 29) });   // flickering campfire
        Vector3 pp = Vector3Add(W(g.pl.box.x + g.pl.box.w / 2, g.pl.box.y),playerBridgeOffset);
        lights.push_back({ Vector3Add(pp, { 0.3f, 0.4f, 1.2f }), under ? 7.5f : 6.0f, { 1.0f, 0.75f, 0.45f }, 0.25f + 0.9f * night + (under ? 0.35f : 0.0f) });   // the hero's lantern (stronger underground)
        if (g.pl.swordTier) lights.push_back({ Vector3Add(pp, { 0.25f * g.pl.facing, 0.5f, 0.4f }), 3.5f, { 1.0f, 0.5f, 0.18f }, 0.9f + 0.15f * std::sin(g.time * 23) });   // the Flame Blade's glow
        for (const auto& a : g.arrows)                        // fire arrows carry their light
            if (a.fire && !a.stuck && lights.size() < 12) lights.push_back({ W(a.pos.x, a.pos.y, 0.3f), 3.5f, { 1.0f, 0.5f, 0.15f }, 1.6f });
        for (const auto& b : g.bolts) {                       // flickering firelight that travels with the bolt
            float fl = 0.8f + 0.2f * std::sin(g.time * 41 + b.pos.x) + 0.12f * std::sin(g.time * 67), rs = RankS(b.shard ? 0 : b.rank);
            if (lights.size() < 12) lights.push_back({ W(b.pos.x, b.pos.y, 0.5f), 4.0f + 2.5f * rs, { 1.0f, 0.45f + 0.1f * rs, 0.12f + 0.08f * rs }, 3.4f * fl * rs });
        }
        for (const auto& e : g.enemies)
            if (e.burnT > 0 && lights.size() < 12) lights.push_back({ W(e.box.x + e.box.w / 2, e.box.y, 0.5f), 3.5f, { 1.0f, 0.45f, 0.12f }, 1.6f + 0.4f * std::sin(g.time * 30 + e.box.x) });
        for (size_t i = 0; i < g.lvl.climbs.size() && i < g.cacheOpen.size(); ++i)
            if (!g.cacheOpen[i] && lights.size() < 14) { Vector2 c{ g.lvl.climbs[i].cache.x, g.lvl.climbs[i].cache.y }; if (std::fabs(c.x / world::TILE - g.cam.x / world::TILE) < 24) lights.push_back({ W(c.x, c.y - 20, 0.6f), 4.0f, { 1.0f, 0.82f, 0.4f }, 1.8f }); }
        for (const auto& f : g.fx) {
            if (lights.size() >= 14) break;
            float k = 1.0f - f.t / f.life;
            const float rs = RankS(f.rank);
            if (f.kind == FX_EXPLODE) lights.push_back({ W(f.a.x, f.a.y, 0.6f), 5.0f + 4.0f * rs, { 1.0f, 0.55f, 0.2f }, 6.0f * k * k * (0.5f + 0.5f * rs) });
            else if (f.kind == SP_FROST) lights.push_back({ W(f.a.x, f.a.y - 20, 0.6f), 7.0f + 4.0f * rs, { 0.5f, 0.82f, 1.0f }, 4.5f * k * (0.6f + 0.4f * rs) });
            else if (f.kind == SP_LIGHTNING && !f.pts.empty()) lights.push_back({ W(f.pts.back().x, f.pts.back().y, 0.5f), 5.0f + 3.0f * rs, { 0.85f, 0.9f, 1.0f }, 3.0f * k * rs });
            else if (f.kind == FX_FIREFIELD) lights.push_back({ W(f.a.x, f.a.y - 12, 0.4f), 5.0f, { 1.0f, 0.5f, 0.15f }, (1.6f + 0.4f * std::sin(g.time * 23 + f.a.x)) * std::min(1.0f, k * 4) });
        }
        for (const auto& l : g.loot)
            if (lights.size() < 14 && l.it.rarity >= items::R_MAGIC) { Color c = items::RarityColor(l.it.rarity); lights.push_back({ W(l.pos.x, l.pos.y - 10, 0.4f), 3.0f, { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f }, 0.8f + 0.3f * l.it.rarity }); }
        for (const auto& sc : g.scrolls)
            if (lights.size() < 14) { Color c = SPELLS[sc.spell].col; lights.push_back({ W(sc.pos.x, sc.pos.y - 10, 0.4f), 3.5f, { c.r / 255.0f, c.g / 255.0f, c.b / 255.0f }, 1.3f }); }
        int n = 0;
        for (const auto& o : g.orbs) {
            if (n++ >= 6) break;
            lights.push_back({ W(o.pos.x, o.pos.y, 0.2f), 2.6f, o.heal ? Vector3{ 0.4f, 1.0f, 0.5f } : Vector3{ 0.75f, 0.5f, 1.0f }, 1.2f });
        }
    }
    Vector4 lp[16], lc[16];
    int nl = (int)std::min<size_t>(16, lights.size());
    for (int i = 0; i < nl; ++i) {
        lp[i] = { lights[i].p.x, lights[i].p.y, lights[i].p.z, lights[i].radius };
        lc[i] = { lights[i].col.x, lights[i].col.y, lights[i].col.z, lights[i].power };
    }
    SetShaderValue(lit, locNumLights, &nl, SHADER_UNIFORM_INT);
    if (nl) {
        SetShaderValueV(lit, locLightPos, lp, SHADER_UNIFORM_VEC4, nl);
        SetShaderValueV(lit, locLightCol, lc, SHADER_UNIFORM_VEC4, nl);
    }
    SetFrameUniforms(spriteSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetFrameUniforms(groundSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetFrameUniforms(foliageSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetShaderValue(foliageSh, GetShaderLocation(foliageSh, "uTime"), &tm, SHADER_UNIFORM_FLOAT);
    SetShaderValue(foliageDepth, GetShaderLocation(foliageDepth, "uTime"), &tm, SHADER_UNIFORM_FLOAT);
}

void Renderer::DrawSky(const Game& g) {
    DrawRectangleGradientV(0, 0, sceneW, (int)(sceneH * 0.75f), skyTop, skyHor);
    DrawRectangle(0, (int)(sceneH * 0.75f) - 1, sceneW, sceneH, skyHor);
    if (under) { sunScreen = { 0.78f, 0.8f }; return; }        // underground: no sky, sun or clouds
    if (region == 2) { DrawRuinSky(g); return; }
    float sx = sceneW * 0.78f, sy = sceneH * (0.16f + 0.14f * std::min(1.0f, (g.depth - 1) / 2.0f));
    sunScreen = { sx / sceneW, 1.0f - sy / sceneH };
    if (night < 0.5f) {
        DrawCircleGradient((int)sx, (int)sy, sceneH * 0.45f, Color{ sunGlow.r, sunGlow.g, sunGlow.b, 120 }, Color{ sunGlow.r, sunGlow.g, sunGlow.b, 0 });
        DrawCircle((int)sx, (int)sy, sceneH * 0.045f, Color{ 255, 250, 235, 255 });
    } else {
        for (int i = 0; i < 160; ++i) {
            unsigned char a = (unsigned char)(120 + 120 * std::sin(g.time * 2 + i));
            DrawCircle((int)(H(i, 1) * sceneW), (int)(H(i, 2) * sceneH * 0.6f), 1.0f + H(i, 3) * 1.2f, { 230, 236, 255, a });
        }
        DrawCircleGradient((int)sx, (int)sy, sceneH * 0.2f, { 180, 200, 255, 70 }, { 180, 200, 255, 0 });
        DrawCircle((int)sx, (int)sy, sceneH * 0.04f, { 235, 240, 255, 255 });
    }
    // soft clouds drifting with parallax (stacks of radial-gradient puffs)
    for (int i = 0; i < 6; ++i) {
        float span = sceneW * 1.8f;
        float cx = std::fmod(H(i, 4) * span - g.cam.x * 0.06f + g.time * 5 * (0.5f + H(i, 5)), span);
        if (cx < 0) cx += span;
        cx -= sceneW * 0.4f;
        float cy = sceneH * (0.06f + 0.2f * H(i, 6)), s = sceneH * (0.06f + 0.05f * H(i, 7));
        Color in = night > 0.5f ? Color{ 70, 80, 120, 30 } : Color{ 255, 252, 248, 70 };
        Color out = in; out.a = 0;
        for (int j = 0; j < 9; ++j) {
            float ox = (j - 4) * s * 0.55f, oy = std::sin(j * 1.3f + i) * s * 0.18f - (4 - std::abs(j - 4)) * s * 0.08f;
            DrawCircleGradient((int)(cx + ox), (int)(cy + oy), s * (0.7f + 0.5f * H(i, j)), in, out);
        }
    }
}

void Renderer::DrawWorld(const Game& g) {
    if (!shadowPass) {                                       // far scenery: gentle aerial haze instead of the full gameplay fog
        float fn = 40.0f, ff = 520.0f;
        SetShaderValue(lit, locFogNear, &fn, SHADER_UNIFORM_FLOAT); SetShaderValue(lit, locFogFar, &ff, SHADER_UNIFORM_FLOAT);
    }
    // The forest ridge starts beyond z=-72. Sunlight travels farther into the
    // background, so this self-lit mesh cannot cast a shadow on the forest.
    if (!shadowPass || g.depth > 3 || sunDir.z > 0.0f) {
        const float backdropLight = under ? 0.25f : (region == 2 && night > 0.3f) ? 0.3f : g.depth == 3 ? 0.50f : 0.8f;
        Part(far, MatrixIdentity(), WHITE, shadowPass ? 0.0f : backdropLight);
    }
    if (!shadowPass) {
        float fn = 16.0f, ff = night > 0.5f ? 110.0f : 175.0f;
        SetShaderValue(lit, locFogNear, &fn, SHADER_UNIFORM_FLOAT); SetShaderValue(lit, locFogFar, &ff, SHADER_UNIFORM_FLOAT);
    }
    float cx = cam.target.x;
    for (size_t i = 0; i < chunks.size(); ++i)
        if (chunkX0[i] + world::CHUNK_W > cx - 45 && chunkX0[i] < cx + 45) {
            Part(chunks[i], MatrixIdentity(), WHITE);
            if (caveLedgeChunks[i].meshCount) {
                if (!shadowPass) { const float on=2; SetShaderValue(lit,locSurfaceDetail,&on,SHADER_UNIFORM_FLOAT); }
                Part(caveLedgeChunks[i],MatrixIdentity(),WHITE);
                if (!shadowPass) { const float off=0; SetShaderValue(lit,locSurfaceDetail,&off,SHADER_UNIFORM_FLOAT); }
            }
            groundChunks[i].transform = MatrixIdentity();
            DrawModel(groundChunks[i], { 0, 0, 0 }, 1.0f, WHITE);
            if(roadChunks[i].meshCount) {
                if(!shadowPass) {
                    float detail=2,gloss=world::RegionStep(g.depth)==2?0.95f:world::RegionStep(g.depth)==1?0.28f:0.04f;
                    SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);
                    SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);
                }
                Part(roadChunks[i],MatrixIdentity(),WHITE);
                if(roadWetChunks[i].meshCount) {
                    if(!shadowPass){float gloss=1.6f,water=1;SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locRoadWater,&water,SHADER_UNIFORM_FLOAT);}
                    Part(roadWetChunks[i],MatrixIdentity(),WHITE);
                }
                if(!shadowPass){float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locRoadWater,&zero,SHADER_UNIFORM_FLOAT);}
            }
            if (barkChunks[i].meshCount) Part(barkChunks[i], MatrixIdentity(), WHITE);
        }
    for (size_t i = 0; i < crumbleModels.size(); ++i) {           // rotten branches: tremble when stood on, snap and fall, then regrow
        if (!crumbleModels[i].meshCount || std::fabs(crumbleCenter[i].x - cx) > 30) continue;
        float tr = i < g.crumbleT.size() ? g.crumbleT[i] : 0, gone = i < g.crumbleGone.size() ? g.crumbleGone[i] : 0;
        Vector3 c = crumbleCenter[i];
        Matrix m = MatrixIdentity();
        if (gone > 0) {
            float ft = 4.0f - gone;
            if (ft > 1.4f && gone > 0.6f) continue;                  // fallen out of sight; regrows during the last 0.6 s
            if (gone <= 0.6f) { float k = 1.0f - gone / 0.6f; m = MatrixMultiply(MatrixMultiply(MatrixTranslate(-c.x, -c.y, -c.z), MatrixScale(k, k, k)), MatrixTranslate(c.x, c.y, c.z)); }
            else m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(-c.x, -c.y, -c.z), MatrixRotateZ(ft * 1.6f * (H((int)i, 3) < 0.5f ? 1 : -1))), MatrixRotateX(ft * 0.7f)),
                                    MatrixTranslate(c.x, c.y - 4.5f * ft * ft, c.z));
        } else if (tr > 0) m = MatrixTranslate(std::sin(g.time * 70) * 0.035f * (0.3f + tr / 0.55f), -0.04f * tr / 0.55f, 0);
        Part(crumbleModels[i], m, WHITE);
    }
    DrawBridges();
    if (setPiece.meshCount) Part(setPiece, MatrixIdentity(), WHITE);
    rlDisableBackfaceCulling();
    for (size_t i = 0; i < leafChunks.size(); ++i)
        if (leafChunks[i].meshCount && chunkX0[i] + world::CHUNK_W > cx - 45 && chunkX0[i] < cx + 45) {
            leafChunks[i].transform = MatrixIdentity();
            DrawModel(leafChunks[i], { 0, 0, 0 }, 1.0f, WHITE);
        }
    for(size_t i=0;i<cypressChunks.size();++i)if(cypressChunks[i].meshCount&&chunkX0[i]+world::CHUNK_W>cx-45&&chunkX0[i]<cx+45) {
        cypressChunks[i].transform=MatrixIdentity();DrawModel(cypressChunks[i],{0,0,0},1,WHITE);
    }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    if (!caveCrystals.empty()) DrawCaveCrystals(g);
    for (const auto& m : mushrooms) {
        if (std::fabs(m.p.x - cx) > 22) continue;
        float s = m.s;
        Part(sphere, Box({ s * 0.26f, s * 1.9f, s * 0.26f }, { m.p.x, m.p.y + s * 0.45f, m.p.z }), { 214, 226, 230, 255 }, night > 0.2f ? 0.25f * night : 0.0f);
        float em = (m.glow && night > 0.2f) ? 0.5f + 1.1f * night : 0.25f;
        Part(sphere, Box({ s * 1.5f, s * 0.7f, s * 1.5f }, { m.p.x, m.p.y + s * 0.95f, m.p.z }), m.cap, em);
        Part(sphere, Box({ s * 1.3f, s * 0.25f, s * 1.3f }, { m.p.x, m.p.y + s * 0.82f, m.p.z }), Shade(m.cap, 1.4f), em * 1.3f);
        if (!shadowPass && night > 0.2f) glows.push_back({ { m.p.x, m.p.y + s, m.p.z }, s * 2.4f, { m.cap.r, m.cap.g, m.cap.b, (unsigned char)(55 * night) } });
    }
    if (!shadowPass) {
        Color wt = region == 1 ? Color{ 40, 90, 110, 255 } : under ? Color{ 46, 84, 74, 255 } : Mix(skyHor, skyTop, 0.35f);
        wt.a = 215;
        for (size_t i = 0; i < chunks.size(); ++i) {
            if (chunkX0[i] + world::CHUNK_W <= cx - 45 || chunkX0[i] >= cx + 45) continue;
            Part(waterChunks[i], MatrixIdentity(), wt, 0.95f);
            if (fgChunks[i].meshCount) Part(fgChunks[i], MatrixIdentity(), WHITE);
        }
    }
    if (!shadowPass) DrawLava(g);
    if (!shadowPass && under) DrawCaveAtmos(g);
    if (!shadowPass && region == 2) DrawRuinAtmos(g);
    if (g.state == State::Title) return;
    // Side planes from the active pass: the sun sees a different volume than the player.
    const Matrix vp = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    const Vector4 planes[] = {
        {vp.m3 + vp.m0, vp.m7 + vp.m4, vp.m11 + vp.m8, vp.m15 + vp.m12},
        {vp.m3 - vp.m0, vp.m7 - vp.m4, vp.m11 - vp.m8, vp.m15 - vp.m12},
        {vp.m3 + vp.m1, vp.m7 + vp.m5, vp.m11 + vp.m9, vp.m15 + vp.m13},
        {vp.m3 - vp.m1, vp.m7 - vp.m5, vp.m11 - vp.m9, vp.m15 - vp.m13}
    };
    float lengths[4];
    for (int i = 0; i < 4; ++i) lengths[i] = Vector3Length({planes[i].x, planes[i].y, planes[i].z});
    for (const auto& e : g.enemies) {
        bridgeActorOffset=enemyBridgeOffsets[e.uid];
        const Vector3 center = W(e.box.x + e.box.w * 0.5f, e.box.y + e.box.h * 0.5f);
        // Enclose the animated silhouette, including wings, weapons and attached glows.
        const float radius = (e.kind >= 4 ? 6.0f : 3.5f) * std::max(1.0f, e.scale);
        bool outside = false;
        for (int i = 0; i < 4; ++i) {
            const Vector4& p = planes[i];
            if (p.x * center.x + p.y * center.y + p.z * center.z + p.w < -radius * lengths[i]) { outside = true; break; }
        }
        if (outside) continue;
        auto it = canim.find(e.uid);
        if (useHero && e.kind == 0 && it != canim.end() && it->second.cur >= 0 && (e.flying ? hawkRig.ok : wolfRig.ok)) {
            if (e.flying) DrawHawkRig(g, e, it->second); else DrawWolfRig(g, e, it->second);
        } else if (useHero && e.kind == 1 && goblinH.ok && it != canim.end() && it->second.cur >= 0) DrawGoblinRig(g, e, it->second);
        else if (useHero && e.kind == 3 && goblinH.ok && it != canim.end() && it->second.cur >= 0) DrawLizardRig(g, e, it->second);
        else if (e.kind == 2 && it != canim.end()) DrawSpider(g, e, it->second);
        else if (e.kind == 4) DrawGolem(g, e);
        else if (e.kind == 5) DrawSentinel(g, e);
        else if (e.kind == 6) DrawTroll(g, e);
        else DrawWolf(g, e);
    }
    bridgeActorOffset={};
    if (useHero) DrawCorpses(g);
    DrawRocks(g);
    DrawShocks(g);
    bridgeActorOffset=playerBridgeOffset;DrawPlayer(g);bridgeActorOffset={};
    DrawArrows(g);
}

float Renderer::GroundAt(const Game& g, float x, float z) const {      // top of the walkable ground under (x, z), or far below
    if (z < ZB - 0.1f || z > ZF + 0.4f) return -100.0f;
    int col = (int)std::floor(x);
    if (col < 0 || col >= g.lvl.w || g.lvl.surf[col] < 0) return -100.0f;
    return (float)(levelRows - g.lvl.surf[col]);
}

void Renderer::DrawHudWorld(Game& g, float s, float offX, float offY) {
    if (g.state == State::Title) return;
    auto ToHud = [&](Vector3 p) {
        Vector2 v = GetWorldToScreenEx(p, cam, GetRenderWidth(), GetRenderHeight());
        return Vector2{ (v.x - offX) / s, (v.y - offY) / s };
    };
    auto ActorOffset=[&](int uid){auto it=enemyBridgeOffsets.find(uid);return it==enemyBridgeOffsets.end()?Vector3{}:it->second;};
    if (g.state == State::Playing && g.banner <= 0 && (!g.heavyHint[0] || !g.heavyHint[1])) {
        for (const Enemy& e : g.enemies) {
            if (!e.alive || (e.kind != 5 && e.kind != 6) || g.heavyHint[e.kind - 5]) continue;
            Vector3 center = Vector3Add(W(e.box.x + e.box.w * 0.5f, e.box.y + e.box.h * 0.5f), ActorOffset(e.uid));
            Vector2 screen = GetWorldToScreenEx(center, cam, GetRenderWidth(), GetRenderHeight());
            if (screen.x < 0 || screen.x >= GetRenderWidth() || screen.y < 0 || screen.y >= GetRenderHeight()) continue;
            g.ShowHeavyHint(e);
            break;
        }
    }
    for (const auto& e : g.enemies) {                    // auto-aim target: corner brackets (gold = locked with Tab)
        if (e.uid != g.curTarget || !e.alive) continue;
        Vector2 a = ToHud(Vector3Add(W(e.box.x - 4, e.box.y - 4, 0),ActorOffset(e.uid))), b = ToHud(Vector3Add(W(e.box.x + e.box.w + 4, e.box.y + e.box.h + 4, 0),ActorOffset(e.uid)));
        float x0 = std::min(a.x, b.x), x1 = std::max(a.x, b.x), y0 = std::min(a.y, b.y), y1 = std::max(a.y, b.y);
        float k = 4 + 1.5f * std::sin(g.time * 8);
        x0 -= k * 0.3f; x1 += k * 0.3f; y0 -= k * 0.3f; y1 += k * 0.3f;
        Color c = g.lockUid == e.uid ? Color{ 255, 210, 80, 230 } : Color{ 240, 240, 240, 170 };
        float L = 5;
        DrawLineEx({ x0, y0 }, { x0 + L, y0 }, 1.2f, c); DrawLineEx({ x0, y0 }, { x0, y0 + L }, 1.2f, c);
        DrawLineEx({ x1, y0 }, { x1 - L, y0 }, 1.2f, c); DrawLineEx({ x1, y0 }, { x1, y0 + L }, 1.2f, c);
        DrawLineEx({ x0, y1 }, { x0 + L, y1 }, 1.2f, c); DrawLineEx({ x0, y1 }, { x0, y1 - L }, 1.2f, c);
        DrawLineEx({ x1, y1 }, { x1 - L, y1 }, 1.2f, c); DrawLineEx({ x1, y1 }, { x1, y1 - L }, 1.2f, c);
    }
    for (const auto& e : g.enemies) {
        if (e.hp >= e.maxHp) continue;
        Vector2 a = ToHud(Vector3Add(W(e.box.x, e.box.y - 10, 0),ActorOffset(e.uid))), b = ToHud(Vector3Add(W(e.box.x + e.box.w, e.box.y - 10, 0),ActorOffset(e.uid)));
        float w = std::max(14.0f, b.x - a.x);
        DrawRectangle((int)a.x, (int)a.y, (int)w, 3, { 30, 10, 10, 200 });
        DrawRectangle((int)a.x, (int)a.y, (int)(w * std::max(0.0f, e.hp / e.maxHp)), 3, e.elite ? Color{ 255, 200, 60, 255 } : Color{ 230, 60, 60, 255 });
    }
    for (const auto& l : g.loot) {                        // names over gear near the hero, in the rarity colour
        if (std::fabs(l.pos.x - (g.pl.box.x + g.pl.box.w / 2)) > 230 || std::fabs(l.pos.y - g.pl.box.y) > 130 || l.age < 0.4f) continue;
        Vector2 p = ToHud(W(l.pos.x, l.pos.y - 34, 0.25f));
        const std::string n = items::Name(l.it);
        const int w = MeasureText(n.c_str(), 10);
        DrawRectangle((int)p.x - w / 2 - 3, (int)p.y - 2, w + 6, 13, { 0, 0, 0, 150 });
        DrawText(n.c_str(), (int)p.x - w / 2, (int)p.y, 10, items::RarityColor(l.it.rarity));
    }
    for (const auto& t : g.texts) {
        Vector2 p = ToHud(W(t.pos.x, t.pos.y, 0.5f));
        Color col = t.col; col.a = (unsigned char)(255 * std::clamp(1.0f - t.t, 0.0f, 1.0f));
        int w = MeasureText(t.text.c_str(), 10);
        DrawText(t.text.c_str(), (int)p.x - w / 2 + 1, (int)p.y + 1, 10, { 0, 0, 0, (unsigned char)(col.a * 0.7f) });
        DrawText(t.text.c_str(), (int)p.x - w / 2, (int)p.y, 10, col);
    }
}

void Renderer::Draw(Game& g) {
    frameDt = GetFrameTime();
    if (IsKeyPressed(KEY_F3)) useSprites = !useSprites;
    if (!built || g.lvl.seed != builtSeed || g.lvl.depth != builtDepth) Build(g);
    UpdateGuardianTurns(g);
    UpdateBridges(g);
    int sw = GetRenderWidth(), sh = GetRenderHeight();   // real framebuffer size (Windows display scaling)
    // supersampling by graphics quality: Low 1x, High up to 2x within ~4K internally, Ultra 2x (up to ~6K)
    const int q = std::clamp(g.gfxQuality, 0, 2);
    float ss = q == 0 ? 1.0f : q == 1 ? std::clamp(3840.0f / std::max(sw, 1), 1.0f, 2.0f) : std::clamp(5760.0f / std::max(sw, 1), 1.0f, 2.0f);
    ssUsed = ss;
    if (sw != fxW || sh != fxH) {                                 // screen-size target for the FXAA pass
        if (fxW) UnloadRenderTexture(fxRT);
        fxRT = LoadRenderTexture(sw, sh); SetTextureFilter(fxRT.texture, TEXTURE_FILTER_BILINEAR);
        fxW = sw; fxH = sh;
    }
    int rw = (int)(sw * ss), rh = (int)(sh * ss);
    if (rw != sceneW || rh != sceneH) {
        if (sceneW) UnloadScene();
        LoadScene(rw, rh);
    }
    const Player& p = g.pl;
    if (p.onGround) runPhase += std::fabs(p.vel.x) * frameDt * 0.055f;
    bridgeActorOffset=playerBridgeOffset;
    if (g.state != State::Title) UpdateCape(g);
    if (IsKeyPressed(KEY_F4)) useHero = !useHero;
    if (heroOk && useHero && g.state != State::Title) UpdateHero(g);
    bridgeActorOffset={};
    if (useHero) UpdateCreatures(g);

    SetupFrame(g);

    // 1) shadow map from the sun
    shadowPass = true;
    ApplyShader(depthSh);
    quad.materials[0].shader = spriteDepth;
    BeginTextureMode(shadow);
    ClearBackground(WHITE);
    rlSetClipPlanes(1.0, 140.0);
    BeginMode3D(lightCam);
    Matrix lv = rlGetMatrixModelview(), lpj = rlGetMatrixProjection();
    DrawWorld(g);
    EndMode3D();
    EndTextureMode();
    Matrix lightVP = MatrixMultiply(lv, lpj);
    glows.clear();

    // 2) lit scene
    shadowPass = false;
    ApplyShader(lit);
    quad.materials[0].shader = spriteSh;
    curEmissive = -1;
    SetShaderValueMatrix(lit, locLightVP, lightVP);
    BeginTextureMode(scene);
    ClearBackground(skyHor);
    DrawSky(g);
    rlSetClipPlanes(0.1, 600.0);
    BeginMode3D(cam);
    Matrix camVP = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    rlEnableShader(lit.id);
    int slot = 10;
    rlActiveTextureSlot(slot);
    rlEnableTexture(shadow.depth.id);
    rlSetUniform(locShadowMap, &slot, SHADER_UNIFORM_INT, 1);
    for (Shader sh : { spriteSh, foliageSh, groundSh }) {
        rlEnableShader(sh.id);
        rlSetUniform(GetShaderLocation(sh, "shadowMap"), &slot, SHADER_UNIFORM_INT, 1);
        SetShaderValueMatrix(sh, GetShaderLocation(sh, "lightVP"), lightVP);
    }
    rlActiveTextureSlot(0);
    DrawWorld(g);
    DrawFx(g);
    EndMode3D();
    EndTextureMode();
    rlActiveTextureSlot(slot);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    rlSetClipPlanes(RL_CULL_DISTANCE_NEAR, RL_CULL_DISTANCE_FAR);

    // 3) post-process to screen, then HUD (virtual 640x360 scaled up)
    BeginDrawing();
    ClearBackground(BLACK);
    Vector2 texel = { 1.0f / sw, 1.0f / sh };
    const Shader post = q == 0 ? postLow : postFull;
    SetShaderValue(post, GetShaderLocation(post, "texel"), &texel, SHADER_UNIFORM_VEC2);
    {
        auto U = [&](const char* n, const void* v, int t) { SetShaderValue(post, GetShaderLocation(post, n), v, t); };
        float focus = Vector3Distance(cam.position, cam.target), nearP = 0.1f, farP = 600.0f, blurPx = 11.0f * sh / 720.0f;
        float rayStrength = under ? 0.0f : region == 2 ? (world::RegionStep(builtDepth) == 0 ? 0.7f : 0.05f) : night > 0.5f ? 0.12f : 0.55f;
        Vector3 rc = V3(sunGlow);
        U("focus", &focus, SHADER_UNIFORM_FLOAT); U("nearP", &nearP, SHADER_UNIFORM_FLOAT); U("farP", &farP, SHADER_UNIFORM_FLOAT);
        U("blurPx", &blurPx, SHADER_UNIFORM_FLOAT); U("sunUV", &sunScreen, SHADER_UNIFORM_VEC2);
        U("rayCol", &rc, SHADER_UNIFORM_VEC3); U("rayStrength", &rayStrength, SHADER_UNIFORM_FLOAT);
        hazes.clear();
        auto AddHaze = [&](Vector3 p, float r, float str) {
            if (hazes.size() >= 6 || str <= 0.01f) return;
            Vector2 a = GetWorldToScreenEx(p, cam, sceneW, sceneH), b = GetWorldToScreenEx(Vector3Add(p, { r, 0, 0 }), cam, sceneW, sceneH);
            hazes.push_back({ a.x / sceneW, 1.0f - a.y / sceneH, std::max(0.01f, std::fabs(b.x - a.x) / sceneH), str });
        };
        if (g.state != State::Title) {
            for (const auto& h2 : heat) AddHaze(Vector3Add(h2.p, { 0, 0.6f, 0 }), 1.8f, 1.0f - h2.age);
            for (const auto& b : g.bolts) AddHaze(W(b.pos.x, b.pos.y - 6, 0.25f), 0.6f, 0.6f);
            for (const auto& e : g.enemies) if (e.burnT > 0) AddHaze(W(e.box.x + e.box.w / 2, e.box.y - 4, 0), 0.6f, 0.4f);
        }
        if (IsKeyPressed(KEY_F6)) rtFx = !rtFx;
        int rt = rtFx ? 1 : 0;
        U("rtOn", &rt, SHADER_UNIFORM_INT);
        float fa = frostFlash * frostFlash;
        U("frostAmt", &fa, SHADER_UNIFORM_FLOAT);
        SetShaderValueMatrix(post, GetShaderLocation(post, "VP"), camVP);
        SetShaderValueMatrix(post, GetShaderLocation(post, "invVP"), MatrixInvert(camVP));
        Vector3 sunL = Vector3Negate(sunDir), sc = V3(skyHor);
        U("camPos", &cam.position, SHADER_UNIFORM_VEC3); U("sunL", &sunL, SHADER_UNIFORM_VEC3); U("skyC", &sc, SHADER_UNIFORM_VEC3);
        int hn = (int)hazes.size(); float pt = g.time;
        U("hazeN", &hn, SHADER_UNIFORM_INT); U("ptime", &pt, SHADER_UNIFORM_FLOAT);
        if (hn) SetShaderValueV(post, GetShaderLocation(post, "haze"), hazes.data(), SHADER_UNIFORM_VEC4, hn);
        rlEnableShader(post.id);
        int dslot = 11;
        rlActiveTextureSlot(dslot);
        rlEnableTexture(scene.depth.id);
        rlSetUniform(GetShaderLocation(post, "depthTex"), &dslot, SHADER_UNIFORM_INT, 1);
        rlActiveTextureSlot(0);
    }
    BeginTextureMode(fxRT);                                       // post effects -> screen-size image
    BeginShaderMode(post);
    DrawTexturePro(scene.texture, { 0, 0, (float)sceneW, -(float)sceneH }, { 0, 0, (float)sw, (float)sh }, { 0, 0 }, 0, WHITE);
    EndShaderMode();
    EndTextureMode();
    rlActiveTextureSlot(11);
    rlDisableTexture();
    rlActiveTextureSlot(0);
    {                                                             // FXAA -> screen
        Vector2 tx = { 1.0f / sw, 1.0f / sh };
        SetShaderValue(fxaa, GetShaderLocation(fxaa, "texel"), &tx, SHADER_UNIFORM_VEC2);
        BeginShaderMode(fxaa);
        DrawTexturePro(fxRT.texture, { 0, 0, (float)sw, -(float)sh }, { 0, 0, (float)sw, (float)sh }, { 0, 0 }, 0, WHITE);
        EndShaderMode();
    }
    float s = std::min((float)sw / VW, (float)sh / VH);
    float offX = (sw - VW * s) / 2, offY = (sh - VH * s) / 2;
    Camera2D hud{};
    hud.offset = { offX, offY };
    hud.zoom = s;
    BeginMode2D(hud);
    DrawHudWorld(g, s, offX, offY);
    g.DrawOverlay();
    EndMode2D();
    if (shotPath) {                                      // own capture: TakeScreenshot over-reads on scaled Windows displays
        Image im = { rlReadScreenPixels(sw, sh), sw, sh, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        ExportImage(im, shotPath);
        UnloadImage(im);
        shotPath = nullptr;
    }
    EndDrawing();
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
