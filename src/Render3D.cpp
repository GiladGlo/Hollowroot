// Hollowroot - shaders, frame setup, sky, world pass, HUD-in-world, Draw() (lifecycle: R3DLifecycle.cpp)
#include "R3DInternal.h"
#include "ThroneMagic.h"
#include <cstdlib>


// ================================================================== lifecycle

Vector3 Renderer::W(float px, float py, float z) const {
    return Vector3Add({ px / world::TILE, levelRows - py / world::TILE, z },bridgeActorOffset);
}

void Renderer::ApplyShader(Shader s) {
    for(auto& m:kingModels) if(m.meshCount) m.materials[0].shader=s;
    if(throneSeal.meshCount)throneSeal.materials[0].shader=s;
    if(throneMasonry.meshCount)throneMasonry.materials[0].shader=s;
    for(Model* m:{&throneRuneStone,&throneChevronGlow})if(m->meshCount)m->materials[0].shader=s;
    for(Model* m:{&kingSwordBlade,&kingSwordRunes})if(m->meshCount)m->materials[0].shader=s;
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
    for(auto& m:wizardModels)m.materials[0].shader=s;
    for (auto& m : pm) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : wm) if (m.meshCount) m.materials[0].shader = s;
    if (capeModel.meshCount) capeModel.materials[0].shader = s;
    for (auto& m : heroM) for (int i = 0; i < m.materialCount; ++i) m.materials[i].shader = s;
    for (Rig* r : { &wolfRig, &hawkRig }) if (r->ok) for (int i = 0; i < r->m.materialCount; ++i) r->m.materials[i].shader = s;
    for (auto& m : goblinH.m) for (int i = 0; i < m.materialCount; ++i) m.materials[i].shader = s;
    if (built && far.meshCount) far.materials[0].shader = s;
    for (auto& m : chunks) m.materials[0].shader = s;
    for (auto& m : caveLedgeChunks) if (m.meshCount) m.materials[0].shader = s;
    for(auto* list:{&roadChunks,&roadWetChunks})for(auto& m:*list)if(m.meshCount)m.materials[0].shader=s;
    for (auto& m : waterChunks) m.materials[0].shader = s;
    for (auto& m : fgChunks) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : barkChunks) if (m.meshCount) m.materials[0].shader = s;
    for (auto& m : crumbleModels) if (m.meshCount) m.materials[0].shader = s;
    for (auto& rp : remPieces) rp.m.materials[0].shader = s;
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
    throneWardBlend+=((g.lvl.throneTerrace && g.throne.ward?1.f:0.f)-throneWardBlend)*std::min(1.f,std::max(0.f,frameDt)*2.f);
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
    if(g.lvl.throneTerrace) {
        skyTop={12,23,42,255};skyHor={65,89,121,255};
        sunCol={.55f,.70f,.95f};sky={.21f,.28f,.40f};gnd={.085f,.105f,.15f};
    }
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
    if(g.lvl.throneTerrace) {
        cam.position=Vector3Add(target,{1.1f,2.4f,14.5f});
        cam.fovy=42;
    }
    if (creatureCloseup) for (const auto& e : g.enemies) if (e.alive) {
        target = W(e.box.x + e.box.w * 0.5f, e.box.y + e.box.h, 0);
        target.y += (e.kind >= 4 ? 1.45f : e.kind == 1 || e.kind == 3 ? 0.95f : 0.30f) * e.scale;
        if(e.flying)target=W(e.box.x+e.box.w*.5f,e.box.y+e.box.h*.5f,0.15f);
        cam.target = target;
        cam.position = Vector3Add(target, { -0.90f * e.facing, e.kind == 3 ? 0.40f : 0.85f, (e.kind >= 4 ? 6.6f : e.kind == 1 || e.kind == 3 ? 3.6f : 2.8f) * e.scale });
        if(e.flying)cam.position=Vector3Add(target,{-1.1f*e.facing,1.25f,3.4f});
        cam.fovy = 36;
        if(e.kind==HollowKing) {
            cam.target=Vector3Add(W(e.box.x+e.box.w*.5f,e.box.y+e.box.h),{0,1.8f,0});
            cam.position=Vector3Add(cam.target,{-1.1f*e.facing,.55f,8.2f});cam.fovy=38;
            if(std::getenv("HOLLOWROOT_KING_FEET_PREVIEW")) {
                cam.target=Vector3Add(W(e.box.x+e.box.w*.5f,e.box.y+e.box.h),{0,.28f,0});
                cam.position=Vector3Add(cam.target,{e.facing*.75f,.65f,2.75f});cam.fovy=38;
            }
            if(std::getenv("HOLLOWROOT_KING_SWORD_PREVIEW")) {
                cam.target=Vector3Add(W(e.box.x+e.box.w*.5f,e.box.y+e.box.h),{e.facing*1.2f,.9f,.4f});
                cam.position=Vector3Add(cam.target,{-e.facing*.2f,.6f,4.5f});cam.fovy=38;
            }
            if(std::getenv("HOLLOWROOT_RUNE_STONE_PREVIEW") && !throneRuneStones.empty()) {
                const Vector4* selected=&throneRuneStones.front();
                for(const auto& stone:throneRuneStones)if(std::fabs(stone.x-40)<std::fabs(selected->x-40))selected=&stone;
                cam.target={selected->x,levelRows-20+selected->y,selected->z};
                cam.position=Vector3Add(cam.target,{.55f,.25f,1.9f});cam.fovy=38;
            }
        }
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
        if(g.lvl.throneTerrace) {
            const float floor=float(g.lvl.h-20);
            for(int i=0;i<4;++i) {
                Vector3 p=throne_magic::Orb(i,floor,g.time,throneWardBlend,g.throne.phase==3);
                if(std::fabs(p.x-cam.target.x)<18)lights.push_back({p,5.2f,{.26f,.56f,1.f},g.throne.won?.15f:g.throne.ward?1.1f:.65f});
            }
            auto arc=throne_magic::SampleArc(g.time,g.throne.phase);
            if(arc.power>0 && !g.throne.won)for(int pillar:{arc.from,arc.to})
                lights.push_back({throne_magic::Anchor(pillar,floor),4.5f,{.35f,.62f,1.f},2.0f*arc.power});
        }
        if(g.lvl.throneTerrace)for(const auto& king:g.enemies)if(king.kind==HollowKing) {
            const float x=king.box.x+king.box.w*.5f;
            lights.push_back({W(x-70,king.box.y-55,-3.5f),10,{.43f,.64f,1.f},2.6f+g.flashT*8});
            lights.push_back({W(x+80,king.box.y+40,3.5f),8,{.66f,.76f,.91f},.55f});
            lights.push_back({W(x,king.box.y+50,.5f),3.8f,{1.f,.28f,.07f},g.throne.phase==3?1.5f:.25f});
        }
        { int ug = world::Underground(g.depth) ? 1 : 0; SetShaderValue(groundSh, GetShaderLocation(groundSh, "underground"), &ug, SHADER_UNIFORM_INT); }
        if (g.remainsOk && !g.remainsFound)                   // the wisp's cold light just picks out the bones
            lights.push_back({ W(g.remains.x, g.remains.y - 26, -0.7f), 3.2f, { 0.6f, 0.8f, 1.0f }, 0.55f + 0.2f * std::sin(g.time * 1.7f) });
        if (g.remainsOk && g.releaseT >= 0) {                 // the released soul lights its surroundings; the beam warms them
            const float t = g.releaseT, rise = std::max(0.0f, t - 2.2f);
            const float k = std::clamp(t * 2, 0.0f, 1.0f) * (1 - std::clamp((t - 6.3f) / 1.0f, 0.0f, 1.0f));
            lights.push_back({ W(g.remains.x, g.remains.y - 30 - 18 * std::min(rise, 1.6f) - 80 * std::pow(std::max(0.0f, rise - 1.6f), 1.55f), -0.6f), 4.0f, { 0.6f, 0.8f, 1.0f }, 1.3f * k });
            if (t > 2.9f && t < 7.8f) lights.push_back({ W(g.remains.x, g.remains.y - 40, 0.2f), 5.0f, { 1.0f, 0.85f, 0.6f },
                                                         1.1f * std::clamp((t - 2.9f) / 0.7f, 0.0f, 1.0f) * (1 - std::clamp((t - 6.9f) / 0.9f, 0.0f, 1.0f)) });
        }
        lights.push_back({ W(g.campfire.x, g.campfire.y - 20, 0.2f), 7.0f, { 1.0f, 0.6f, 0.25f },
                           2.2f + 0.35f * std::sin(g.time * 17) + 0.2f * std::sin(g.time * 29) });   // flickering campfire
        Vector3 pp = Vector3Add(W(g.pl.box.x + g.pl.box.w / 2, g.pl.box.y),playerBridgeOffset);
        lights.push_back({ Vector3Add(pp, { 0.3f, 0.4f, 1.2f }), under ? 7.5f : 6.0f, { 1.0f, 0.75f, 0.45f }, 0.25f + 0.9f * night + (under ? 0.35f : 0.0f) });   // the hero's lantern (stronger underground)
        if (g.pl.swordTier) lights.push_back({ Vector3Add(pp, { 0.25f * g.pl.facing, 0.5f, 0.4f }), 3.5f, { 1.0f, 0.5f, 0.18f }, 0.9f + 0.15f * std::sin(g.time * 23) });   // the Flame Blade's glow
        for (const auto& a : g.arrows)                        // fire arrows carry their light
            if (a.fire && !a.stuck && lights.size() < 12) lights.push_back({ W(a.pos.x, a.pos.y, 0.3f), 3.5f, { 1.0f, 0.5f, 0.15f }, 1.6f });
        if (g.GolemWaiting() && lights.size() < 12) {                // crystal light welling up out of the golem's sinkhole
            const auto& lr = g.lvl.lair; const float cx = (lr.x0 + lr.x1 + 1) * 0.5f * world::TILE;
            lights.push_back({ W(cx, (lr.bankRow + 4.0f) * world::TILE, 0.4f), 9.0f, { 0.45f, 0.75f, 1.0f }, 1.6f + 0.4f * std::sin(g.time * 1.6f) });
        }
        for (const auto& b : g.bolts) {                       // flickering firelight that travels with the bolt
            float fl = 0.8f + 0.2f * std::sin(g.time * 41 + b.pos.x) + 0.12f * std::sin(g.time * 67), rs = RankS(b.shard ? 0 : b.rank);
            if (lights.size() < 12) lights.push_back({ W(b.pos.x, b.pos.y, 0.5f), 4.0f + 2.5f * rs, { 1.0f, 0.45f + 0.1f * rs, 0.12f + 0.08f * rs }, 3.4f * fl * rs * b.fade });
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
    if (entranceCliff.meshCount && std::fabs(cam.target.x-g.lvl.apron)<36.f)
        SetFrameUniforms(cliffShader,&sunDir.x,&sunCol.x,&sky.x,&gnd.x,&fogCol.x,fogNear,fogFar,texel,nl,lp,lc);
    SetFrameUniforms(spriteSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetFrameUniforms(groundSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetFrameUniforms(foliageSh, &sunDir.x, &sunCol.x, &sky.x, &gnd.x, &fogCol.x, fogNear, fogFar, texel, nl, lp, lc);
    SetShaderValue(foliageSh, GetShaderLocation(foliageSh, "uTime"), &tm, SHADER_UNIFORM_FLOAT);
    SetShaderValue(foliageDepth, GetShaderLocation(foliageDepth, "uTime"), &tm, SHADER_UNIFORM_FLOAT);
}

void Renderer::DrawSky(const Game& g) {
    if(g.lvl.throneTerrace) { DrawThroneSky(g); return; }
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
    if (g.lvl.throneTerrace) DrawThroneTerrace(g);
    // The opaque roadside face hides a large patch of forest or cavern beyond it.
    if (entranceCliff.meshCount && std::fabs(cam.target.x-g.lvl.apron)<36.f) {
        entranceCliff.materials[0].shader=shadowPass?depthSh:cliffShader;
        DrawModel(entranceCliff,{0,0,0},1,WHITE);
    }
    if (!shadowPass) {                                       // far scenery: gentle aerial haze instead of the full gameplay fog
        float fn = 40.0f, ff = 520.0f;
        SetShaderValue(lit, locFogNear, &fn, SHADER_UNIFORM_FLOAT); SetShaderValue(lit, locFogFar, &ff, SHADER_UNIFORM_FLOAT);
    }
    // The forest ridge starts beyond z=-72. Sunlight travels farther into the
    // background, so this self-lit mesh cannot cast a shadow on the forest.
    if (!shadowPass || g.depth > 3 || sunDir.z > 0.0f) {
        const float backdropLight = under ? 0.25f : (region == 2 && night > 0.3f) ? 0.3f : g.depth == 3 ? 0.50f : 0.8f;
        if (far.meshCount) Part(far, MatrixIdentity(), WHITE, shadowPass ? 0.0f : backdropLight);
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
        } else if (tr > 0) { const float hold = i < g.lvl.crumbles.size() ? g.lvl.crumbles[i].hold : 0.55f;
                             m = MatrixTranslate(std::sin(g.time * 70) * 0.035f * (0.3f + tr / hold), -0.04f * tr / hold, 0); }
        Part(crumbleModels[i], m, WHITE);
    }
    DrawRemains(g);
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
    if (!shadowPass && g.lvl.throneTerrace) DrawThroneMagic(g);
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
        else if (e.kind==HollowKing) DrawHollowKing(g,e);
        else if (e.kind == 4) DrawGolem(g, e);
        else if (e.kind==SkeletonWizard) DrawWizard(g,e);
        else if (e.kind == 5) DrawSentinel(g, e);
        else if (e.kind == 6) DrawTroll(g, e);
        else DrawWolf(g, e);
    }
    bridgeActorOffset={};
    if (g.lvl.throneTerrace && !shadowPass) DrawThroneSignals(g);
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
    DrawSoulText(g, s, offX, offY);
    auto ToHud = [&](Vector3 p) {
        Vector2 v = GetWorldToScreenEx(p, cam, curW, curH);
        return Vector2{ (v.x - offX) / s, (v.y - offY) / s };
    };
    auto ActorOffset=[&](int uid){auto it=enemyBridgeOffsets.find(uid);return it==enemyBridgeOffsets.end()?Vector3{}:it->second;};
    if (g.state == State::Playing && g.banner <= 0 && (!g.heavyHint[0] || !g.heavyHint[1])) {
        for (const Enemy& e : g.enemies) {
            if (!e.alive || (e.kind != 5 && e.kind != 6) || g.heavyHint[e.kind - 5]) continue;
            Vector3 center = Vector3Add(W(e.box.x + e.box.w * 0.5f, e.box.y + e.box.h * 0.5f), ActorOffset(e.uid));
            Vector2 screen = GetWorldToScreenEx(center, cam, curW, curH);
            if (screen.x < 0 || screen.x >= curW || screen.y < 0 || screen.y >= curH) continue;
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
        if(e.kind==HollowKing) continue; // The king owns the painted phase bar.
        if (e.hp >= e.maxHp) continue;
        Vector2 a = ToHud(Vector3Add(W(e.box.x, e.box.y - 10, 0),ActorOffset(e.uid))), b = ToHud(Vector3Add(W(e.box.x + e.box.w, e.box.y - 10, 0),ActorOffset(e.uid)));
        float w = std::max(14.0f, b.x - a.x);
        DrawRectangle((int)a.x, (int)a.y, (int)w, 3, { 30, 10, 10, 200 });
        DrawRectangle((int)a.x, (int)a.y, (int)(w * std::max(0.0f, e.hp / e.maxHp)), 3, e.elite ? Color{ 255, 200, 60, 255 } : Color{ 230, 60, 60, 255 });
    }
    for (const auto& l : g.loot) {                        // names over gear near the hero, in the rarity colour
        if(g.lvl.throneTerrace && g.throne.active) continue;
        if (std::fabs(l.pos.x - (g.pl.box.x + g.pl.box.w / 2)) > 230 || std::fabs(l.pos.y - g.pl.box.y) > 130 || l.age < 0.4f) continue;
        Vector2 p = ToHud(W(l.pos.x, l.pos.y - 34, 0.25f));
        const std::string n = items::Name(l.it);
        const int w = ui::Measure(n.c_str(), 10);
        DrawRectangle((int)p.x - w / 2 - 3, (int)p.y - 2, w + 6, 13, { 0, 0, 0, 150 });
        ui::Text(n.c_str(), (int)p.x - w / 2, (int)p.y, 10, items::RarityColor(l.it.rarity));
    }
    for (const auto& t : g.texts) {
        Vector2 p = ToHud(W(t.pos.x, t.pos.y, 0.5f));
        Color col = t.col; col.a = (unsigned char)(255 * std::clamp(1.0f - t.t, 0.0f, 1.0f));
        int w = ui::Measure(t.text.c_str(), 10, ui::Number);
        const Color ol = { 0, 0, 0, (unsigned char)(col.a * 0.75f) };   // bold numbers with a dark outline: readable mid-fight
        for (int k = 0; k < 4; ++k) ui::Text(t.text.c_str(), (int)p.x - w / 2 + (k == 0 ? 1 : k == 1 ? -1 : 0), (int)p.y + (k == 2 ? 1 : k == 3 ? -1 : 0), 10, ol, ui::Number);
        ui::Text(t.text.c_str(), (int)p.x - w / 2, (int)p.y, 10, col, ui::Number);
    }
}

void Renderer::Draw(Game& g) {
    frameDt = GetFrameTime();
    if (g.reqToggle & 1) { useSprites = !useSprites; g.reqToggle &= ~1; }   // console: /sprites
    if (!built || g.lvl.seed != builtSeed || g.lvl.depth != builtDepth) { Build(g); if (levelHashPath) WriteLevelHash(); }
    UpdateGuardianTurns(g);
    UpdateBridges(g);
    const int fbW = GetRenderWidth(), fbH = GetRenderHeight();   // real framebuffer size (Windows display scaling)
    int sw = fbW, sh = fbH;
    int gw = 0, gh = 0;
    const bool view = g.GameResolution(gw, gh);                  // Fullscreen / Borderless below the screen size: draw the frame at the game resolution
    const float dpi = (float)fbW / std::max(1, GetScreenWidth());
    if (view) {
        sw = std::max(64, (int)std::lround(gw * dpi)); sh = std::max(36, (int)std::lround(gh * dpi));
        const bool stretch = g.displayMode == DisplayMode::Fullscreen;
        const float scrW = (float)GetScreenWidth(), scrH = (float)GetScreenHeight();
        if (stretch) { const float k = std::min(scrW / gw, scrH / gh); gViewRect = { (scrW - gw * k) / 2, (scrH - gh * k) / 2, gw * k, gh * k }; }
        else gViewRect = { std::floor((scrW - gw) / 2), std::floor((scrH - gh) / 2), (float)gw, (float)gh };
        if (sw != outW || sh != outH) {
            if (outW) UnloadRenderTexture(outRT);
            outRT = LoadRenderTexture(sw, sh); SetTextureFilter(outRT.texture, TEXTURE_FILTER_BILINEAR);
            outW = sw; outH = sh;
        }
    } else gViewRect = {};
    curW = sw; curH = sh;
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
    if (g.reqToggle & 2) { useHero = !useHero; g.reqToggle &= ~2; }         // console: /hero
    if (heroOk && useHero && g.state != State::Title) UpdateHero(g);
    bridgeActorOffset={};
    if (useHero) UpdateCreatures(g);

    SetupFrame(g);
    // Project the view corners onto a slab enclosing the gameplay lane and its shadows.
    // Recompute offsets only if the camera geometry or aspect changes.
    static Camera3D previous{};
    static float aspectBefore=0,leftOffset=0,rightOffset=0;
    const float aspect=float(sw)/sh;
    Vector3 arm=Vector3Subtract(cam.position,cam.target);
    if(std::fabs(aspect-aspectBefore)>.0001f || cam.fovy!=previous.fovy ||
       Vector3DistanceSqr(arm,Vector3Subtract(previous.position,previous.target))>.00001f ||
       std::fabs(cam.target.z-previous.target.z)>.001f) {
        leftOffset=1e9f; rightOffset=-1e9f;
        for(int x:{0,sw})for(int y:{0,sh}){
            Ray ray=GetScreenToWorldRayEx({float(x),float(y)},cam,sw,sh);
            for(float z:{-1.5f,1.5f}){
                float dx=ray.position.x+(z-ray.position.z)*ray.direction.x/ray.direction.z-cam.target.x;
                leftOffset=std::min(leftOffset,dx); rightOffset=std::max(rightOffset,dx);
            }
        }
        previous=cam; aspectBefore=aspect;
    }
    g.pursuitCamera=cam; g.pursuitWidth=sw; g.pursuitHeight=sh;
    g.pursuitLeft=(cam.target.x+leftOffset)*world::TILE;
    g.pursuitRight=(cam.target.x+rightOffset)*world::TILE;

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

    // 3) post-process to screen, then HUD (virtual 640x360 scaled up); at a lower game resolution into outRT, then onto the screen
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
        if (g.reqToggle & 4) { rtFx = !rtFx; g.reqToggle &= ~4; }          // console: /haze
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
    if (view) { BeginTextureMode(outRT); ClearBackground(BLACK); }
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
    g.DrawConsole();
    if (g.state==State::Playing) g.DrawKingHud(kingBar);
    EndMode2D();
    if (view) {                                                   // the game picture onto the screen: stretched (Fullscreen) or centred 1:1 (Borderless)
        EndTextureMode();
        ClearBackground(BLACK);
        const Rectangle d = { gViewRect.x * dpi, gViewRect.y * dpi, gViewRect.width * dpi, gViewRect.height * dpi };
        DrawTexturePro(outRT.texture, { 0, 0, (float)sw, -(float)sh }, d, { 0, 0 }, 0, WHITE);
        rlDrawRenderBatchActive();                                // flush before a screenshot reads the screen
    }
    if (shotPath) {                                      // own capture: TakeScreenshot over-reads on scaled Windows displays
        Image im = { rlReadScreenPixels(fbW, fbH), fbW, fbH, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        ImageFormat(&im, PIXELFORMAT_UNCOMPRESSED_R8G8B8);
        ExportImage(im, shotPath);
        UnloadImage(im);
        shotPath = nullptr;
    }
    EndDrawing();
}
