#include "R3DInternal.h"

// Creature3D.inl — skinned wolves (Quaternius "Wolf", CC0) and the nest hawk ("Hawk Lp Rigged" by Sherkiz, CC-BY 4.0).
// raylib loads the glTF clips; per enemy we keep a clip state (crossfaded), sample + blend into a scratch pose and
// CPU-skin right before each draw. Dead wolves stay a moment as a renderer-side corpse playing the Death clip.
// Included from Render3D.cpp.

bool Renderer::LoadRig(Rig& r, const char* file) {
    std::string path;
    for (std::string b : { std::string(GetApplicationDirectory()) + "assets/creatures/", std::string("assets/creatures/") })
        if (FileExists((b + file).c_str())) { path = b + file; break; }
    if (path.empty()) return false;
    r.m = LoadModel(path.c_str());
    if (r.m.meshCount == 0 || r.m.boneCount == 0) { UnloadModel(r.m); r.m = {}; return false; }
    // clips baked by tools/retarget/bake_anims.py (world-space TRS, raylib bone order) — raylib's own glTF clip loader
    // drops the armature transform (scale 100 on these exports) and collapses the mesh
    std::string bin = path.substr(0, path.size() - 4) + "_anims.bin";
    FILE* f = std::fopen(bin.c_str(), "rb");
    if (!f) { UnloadModel(r.m); r.m = {}; return false; }
    char magic[4]; int nb = 0, na = 0;
    bool ok = std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "HRA1", 4) == 0 && std::fread(&nb, 4, 1, f) == 1 && std::fread(&na, 4, 1, f) == 1 && nb == r.m.boneCount;
    std::vector<std::string> names(ok ? nb : 0);
    for (int i = 0; i < (int)names.size() && ok; ++i) { char n[32]; ok = std::fread(n, 1, 32, f) == 32; n[31] = 0; names[i] = n; }
    for (int a = 0; a < na && ok; ++a) {
        RigClip c; char n[32]; int fr = 0; float fps = 30;
        ok = std::fread(n, 1, 32, f) == 32 && std::fread(&fr, 4, 1, f) == 1 && std::fread(&fps, 4, 1, f) == 1 && fr > 0;
        if (!ok) break;
        n[31] = 0; c.name = n; c.frames = fr; c.fps = fps;
        std::vector<float> raw((size_t)fr * nb * 10);
        ok = std::fread(raw.data(), 4, raw.size(), f) == raw.size();
        c.pose.resize((size_t)fr * nb);
        for (size_t k = 0; k < c.pose.size(); ++k) { const float* q = &raw[k * 10]; c.pose[k] = { { q[0], q[1], q[2] }, { q[3], q[4], q[5], q[6] }, { q[7], q[8], q[9] } }; }
        r.clips.push_back(std::move(c));
    }
    std::fclose(f);
    if (!ok || r.clips.empty()) { UnloadModel(r.m); r.m = {}; r.clips.clear(); return false; }
    // raylib's bone matrix ignores the bind scale when inverting it (these rigs sit under a x100 armature), so skin
    // rigidly: unit scale in both the bind pose and every sampled pose (the clips never animate scale)
    for (int i = 0; i < r.m.boneCount; ++i) r.m.bindPose[i].scale = { 1, 1, 1 };
    r.map.assign(r.m.boneCount, -1);                          // model bone -> clip bone, by name
    for (int i = 0; i < r.m.boneCount; ++i) for (int j = 0; j < nb; ++j) if (names[j] == r.m.bones[i].name) { r.map[i] = j; break; }
    for (int i = 0; i < r.m.materialCount; ++i) {
        r.m.materials[i].shader = lit;
        Texture2D& t = r.m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture;
        if (t.id > 1 && t.mipmaps <= 1) { GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR); }
    }
    r.pose.resize(r.m.boneCount);
    r.ptr = r.pose.data();
    r.scratch = {};
    r.scratch.boneCount = r.m.boneCount; r.scratch.frameCount = 1;
    r.scratch.bones = r.m.bones; r.scratch.framePoses = &r.ptr;
    r.ok = true;
    TraceLog(LOG_INFO, "RIG %s: %d bones, %d clips", file, r.m.boneCount, (int)r.clips.size());
    return true;
}

int Renderer::RigAnim(const Rig& r, const char* name) const {
    for (size_t i = 0; i < r.clips.size(); ++i) if (r.clips[i].name == name) return (int)i;
    return -1;
}

void Renderer::RigPose(Rig& r, const CreatureAnim& s,bool skin) {
    auto Sample = [&](int a, float t, bool loop, int b) -> Transform {
        const RigClip& A = r.clips[a];
        float f = t * A.fps;
        int n = A.frames;
        const int nb = (int)(A.pose.size() / n);
        if (loop && n > 1) f = std::fmod(std::max(0.0f, f), (float)(n - 1));
        f = std::clamp(f, 0.0f, (float)(n - 1));
        int i0 = (int)f, i1 = std::min(n - 1, i0 + 1);
        float u = f - i0;
        const Transform &p = A.pose[(size_t)i0 * nb + b], &q = A.pose[(size_t)i1 * nb + b];
        return { Vector3Lerp(p.translation, q.translation, u), QuaternionSlerp(p.rotation, q.rotation, u), Vector3Lerp(p.scale, q.scale, u) };
    };
    const float k = s.blend * s.blend * (3 - 2 * s.blend);
    for (int b = 0; b < r.m.boneCount; ++b) {
        const int cb = r.map[b];
        if (cb < 0) { r.pose[b] = r.m.bindPose[b]; continue; }
        Transform c = s.cur >= 0 ? Sample(s.cur, s.t, s.loop, cb) : r.m.bindPose[b];
        if (s.prev >= 0 && k < 1) {
            Transform p = Sample(s.prev, s.prevT, s.prevLoop, cb);
            c = { Vector3Lerp(p.translation, c.translation, k), QuaternionSlerp(p.rotation, c.rotation, k), Vector3Lerp(p.scale, c.scale, k) };
        }
        c.scale = { 1, 1, 1 };
        r.pose[b] = c;
    }
    if(skin)UpdateModelAnimation(r.m, r.scratch, 0);
}

static void SetClip(Renderer::CreatureAnim& s, int clip, bool loop, float rate, bool restart = false) {
    if (clip != s.cur || restart) {
        s.prev = s.cur; s.prevT = s.t; s.prevLoop = s.loop; s.blend = s.cur < 0 ? 1.0f : 0.0f;
        s.cur = clip; s.t = 0;
    }
    s.loop = loop; s.rate = rate;
}

void Renderer::LoadCreatures() {
    if (LoadRig(wolfRig, "wolf.glb")) {
        BoundingBox bb = GetModelBoundingBox(wolfRig.m);
        wolfRig.fit = 1.15f / std::max(0.01f, bb.max.z - bb.min.z);  // nose-to-tail length in world units at scale 1
        wolfRig.base = -bb.min.y;
    }
    LoadGoblinHuman();
    if (LoadRig(hawkRig, "hawk.glb")) {
        BoundingBox bb = GetModelBoundingBox(hawkRig.m);
        hawkRig.fit = 1.9f / std::max(0.01f, bb.max.x - bb.min.x);   // wingspan
        hawkRig.center = Vector3Scale(Vector3Add(bb.min, bb.max), 0.5f);
    }
}

void Renderer::UpdateCreatures(const Game& g) {
    const float dt = frameDt;
    std::unordered_map<int, bool> seen;
    for (const auto& e : g.enemies) {
        seen[e.uid] = true;
        CreatureAnim& s = canim[e.uid];
        s.last = e;
        if (e.kind >= 4) continue;                                  // the golem and the Ruins Deep heavies are posed procedurally from their state
        if (e.flying) {
            if (!hawkRig.ok) continue;
            int fly = RigAnim(hawkRig, "Fly");
            const bool flyingFrozen=g.state!=State::Playing||e.freezeT>0||e.rootT>0||e.stunT>0;
            UpdateHawkMotion(e,flyingFrozen?0.0f:dt,g.time);
            float rate = flyingFrozen ? 0.0f : e.bstate == 2 ? 0.25f : e.bstate == 1 ? 1.8f : e.bstate == 3 ? 1.4f : 1.0f;
            SetClip(s, fly, true, rate);
        } else if (e.kind == 2) {
            // Spider clips are procedural: idle, walk, rear, strike and flinch.
            const float speed = std::fabs(e.vel.x) / std::max(0.5f, e.scale);
            if (e.freezeT > 0 || e.stunT > 0) s.rate = 0;
            else if (e.ai == Enemy::Windup) SetClip(s, 2, false, 1.0f);
            else if (e.ai == Enemy::Lunge) SetClip(s, 3, false, 1.0f);
            else if (e.hurtT > 0) SetClip(s, 4, false, 1.0f);
            else if (speed > 8) SetClip(s, 1, true, std::clamp(speed / 130.0f, 0.35f, 2.0f));
            else SetClip(s, 0, true, 1.0f);
            s.hurt = e.hurtT > 0;
        } else if (e.kind == 1 || e.kind == 3) {
            if (!goblinH.ok) continue;
            const bool liz = e.kind == 3;
            const float sp = std::fabs(e.vel.x) / std::max(0.5f, e.scale);
            if (e.freezeT > 0 || e.stunT > 0) s.rate = 0;
            else if (e.hurtT > 0 && !s.hurt) SetClip(s, HeroAnimId("Hit_Chest"), false, 1.4f, true);
            else if (e.hurtT > 0 && s.hurt) {}
            else if (liz && e.ai == Enemy::Windup && e.bstate == 1) SetClip(s, HeroAnimId("Punch_Enter"), false, 1.0f);   // spear drawn back...
            else if (liz && e.ai == Enemy::Recover && s.cur == HeroAnimId("Punch_Enter")) SetClip(s, HeroAnimId("Punch_Cross"), false, 1.6f);   // ...and thrust
            else if (liz && e.ai == Enemy::Recover && s.cur == HeroAnimId("Punch_Cross")) {}
            else if (e.ai == Enemy::Windup) SetClip(s, HeroAnimId("Spell_Simple_Enter"), false, 0.9f);          // rock / spear raised over the shoulder...
            else if (e.ai == Enemy::Recover) SetClip(s, HeroAnimId("Spell_Simple_Shoot"), false, 1.3f);         // ...and flung
            else if (!e.onGround) SetClip(s, HeroAnimId("Jump_Loop"), true, 1.0f);
            else if (sp > 70) SetClip(s, HeroAnimId("Jog_Fwd_Loop"), true, std::clamp(sp / 95.0f, 0.7f, 1.8f));
            else if (sp > 8) SetClip(s, HeroAnimId("Walk_Loop"), true, std::clamp(sp / (liz ? 50.0f : 40.0f), 0.6f, 2.0f));
            else SetClip(s, HeroAnimId(liz ? "Idle_Torch_Loop" : "Idle_Loop"), true, liz ? 0.8f : 1.2f);
            s.hurt = e.hurtT > 0;
        } else {
            if (!wolfRig.ok) continue;
            const float sp = std::fabs(e.vel.x) / std::max(0.5f, e.scale);
            if (e.freezeT > 0) s.rate = 0;
            else if (e.hurtT > 0 && !s.hurt) SetClip(s, RigAnim(wolfRig, (e.uid & 1) ? "Idle_HitReact_Left" : "Idle_HitReact_Right"), false, 1.6f, true);
            else if (e.hurtT > 0 && s.hurt) {}
            else if (e.ai == Enemy::Windup) SetClip(s, RigAnim(wolfRig, "Attack"), false, 1.3f);
            else if (e.ai == Enemy::Lunge) SetClip(s, RigAnim(wolfRig, "Attack"), false, 1.6f);
            else if (!e.onGround) { SetClip(s, RigAnim(wolfRig, "Gallop_Jump"), false, 1.0f); }
            else if (sp > 120) SetClip(s, RigAnim(wolfRig, "Gallop"), true, std::clamp(sp / 230.0f, 0.7f, 1.6f));
            else if (sp > 15) SetClip(s, RigAnim(wolfRig, "Walk"), true, std::clamp(sp / 75.0f, 0.6f, 1.8f));
            else SetClip(s, RigAnim(wolfRig, (e.uid % 3 == 0) ? "Idle_2" : "Idle"), true, 1.0f);
            s.hurt = e.hurtT > 0;
        }
        s.t += dt * s.rate;
        s.prevT += dt * s.rate;
        s.blend = std::min(1.0f, s.blend + dt / 0.15f);
    }
    // wolves that just died: keep them as corpses playing the Death clip, then sink away
    for (auto it = canim.begin(); it != canim.end();) {
        if (seen.count(it->first)) { ++it; continue; }
        CreatureAnim s = it->second;
        it = canim.erase(it);
        if (s.last.kind >= 4) continue;                             // the golem / heavies break apart (particles), no corpse
        const bool gob = s.last.kind == 1 || s.last.kind == 3, spi = s.last.kind == 2;
        if (s.last.flying || !(gob ? goblinH.ok : spi ? spiderOrb.meshCount > 0 : wolfRig.ok) || s.last.box.y > g.lvl.PixelH()) continue;
        Corpse c; c.e = s.last; c.s = s;
        c.e.hurtT = 0; c.e.freezeT = 0; c.e.stunT = 0; c.e.ai = Enemy::Patrol; c.e.elite = false;
        if (spi) SetClip(c.s, 1, true, 3.0f);   // legs thrash as it flips over (DrawSpider curls them)
        else SetClip(c.s, gob ? HeroAnimId("Death01") : RigAnim(wolfRig, "Death"), false, gob ? 1.6f : 1.2f);
        corpses.push_back(c);
    }
    for (auto& c : corpses) {
        c.age += dt;
        c.s.t += dt * c.s.rate; c.s.prevT += dt * c.s.rate;
        c.s.blend = std::min(1.0f, c.s.blend + dt / 0.1f);
    }
    corpses.erase(std::remove_if(corpses.begin(), corpses.end(), [](const Corpse& c) { return c.age > 2.6f; }), corpses.end());
    if (g.state == State::Title || corpses.size() > 12) corpses.clear();
}

void Renderer::DrawWolfRig(const Game& g, const Enemy& e, CreatureAnim& s, float sink) {
    static const Color tintF[3] = { { 255, 250, 245, 255 }, { 170, 155, 190, 255 }, { 105, 88, 140, 255 } };
    const int f = std::clamp(e.form, 0, 2);
    const bool flash = e.hurtT > 0 || (e.ai == Enemy::Windup && std::fmod(g.time, 0.1f) < 0.05f);
    Color tint = flash ? Color{ 255, 205, 205, 255 } : e.freezeT > 0 ? Color{ 170, 215, 255, 255 } : tintF[f];
    const float sc = e.scale * wolfRig.fit;
    Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    float yaw = (e.facing > 0 ? -12.0f : 192.0f) + 90.0f;        // model faces +Z
    Matrix root = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, wolfRig.base, 0), MatrixScale(sc, sc, sc)), MatrixRotateY(yaw * DEG2RAD)),
                                 MatrixTranslate(feet.x, feet.y - sink, feet.z));
    Mesh* originalWolfMeshes=wolfRig.m.meshes;
    if(world::Ruins(g.depth)&&!ruinsWolfMeshes.empty())wolfRig.m.meshes=ruinsWolfMeshes.data();
    RigPose(wolfRig, s);
    if(world::Ruins(g.depth))for(auto& mesh:ruinsWolfMeshes)FixRuinsNormals(mesh);
    std::vector<MaterialMap> savedCoat;
    if(world::Ruins(g.depth)) {
        // The original wolf has very dark flat material colours. Give the coat its own fur relief,
        // preserving the separate black nose and eyes and restoring every shared material afterwards.
        for(int i=0;i<wolfRig.m.materialCount;++i) {
            auto& maps=wolfRig.m.materials[i].maps;
            savedCoat.push_back(maps[MATERIAL_MAP_DIFFUSE]);savedCoat.push_back(maps[MATERIAL_MAP_NORMAL]);
            const Color c=maps[MATERIAL_MAP_DIFFUSE].color;
            if(c.r>25) {maps[MATERIAL_MAP_DIFFUSE].texture=ruinsEnemyTextures[5][0];maps[MATERIAL_MAP_DIFFUSE].color=i==0?Color{172,164,149,255}:Color{232,218,189,255};maps[MATERIAL_MAP_NORMAL].texture=ruinsEnemyTextures[5][1];}
        }
        if(!flash&&e.freezeT<=0)tint=f==2?Color{158,160,171,255}:f==1?Color{194,185,166,255}:WHITE;
        if(!shadowPass){float d=4,fill=0.08f;SetShaderValue(lit,locSurfaceDetail,&d,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&fill,SHADER_UNIFORM_FLOAT);}
    }
    Part(wolfRig.m, root, tint);
    if(!savedCoat.empty()) {
        for(int i=0;i<wolfRig.m.materialCount;++i) {wolfRig.m.materials[i].maps[MATERIAL_MAP_DIFFUSE]=savedCoat[i*2];wolfRig.m.materials[i].maps[MATERIAL_MAP_NORMAL]=savedCoat[i*2+1];}
        if(!shadowPass){float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&zero,SHADER_UNIFORM_FLOAT);}
    }
    if(world::Ruins(g.depth)) {
        Color coat = f==2 ? Color{149,144,156,255} : f==1 ? Color{180,175,166,255} : WHITE;
        if(flash || e.freezeT>0) coat=tint;
        DrawRuinsWolfCoat(root,coat);
    }
    wolfRig.m.meshes=originalWolfMeshes;
    if (!shadowPass && sink == 0) {
        int hb = -1;
        for (int i = 0; i < wolfRig.m.boneCount; ++i) if (std::strcmp(wolfRig.m.bones[i].name, "Head") == 0) hb = i;
        Vector3 head = hb >= 0 ? Vector3Transform(wolfRig.pose[hb].translation, root) : Vector3Transform({ 0, 0.5f, 0 }, root);
        Vector3 c = Vector3Transform({ 0, 0, 0 }, root); c.y += 0.45f * e.scale;
        if (e.elite) glows.push_back({ c, 0.9f * e.scale, { 255, 200, 60, (unsigned char)(50 + 25 * std::sin(g.time * 5)) } });
        if (f == 2) glows.push_back({ c, 0.7f * e.scale, { 160, 60, 255, 40 } });
        if (f >= 1) glows.push_back({ head, (world::Ruins(g.depth)?0.09f:0.22f) * e.scale, f == 2 ? Color{ 255, 50, 120, 120 } : Color{ 255, 140, 50, 100 } });   // glowing eyes
    }
}

void Renderer::DrawCorpses(const Game& g) {
    for (auto& c : corpses) {
        bridgeActorOffset=BridgeOffsetAt((c.e.box.x+c.e.box.w*0.5f)/world::TILE,levelRows-(c.e.box.y+c.e.box.h)/world::TILE,c.e.onGround,c.e.flying);
        float sink = std::max(0.0f, c.age - 1.6f) * 0.5f;            // lie still, then sink into the ground
        if (c.e.kind == 1) DrawGoblinRig(g, c.e, c.s, sink);
        else if (c.e.kind == 3) DrawLizardRig(g, c.e, c.s, sink);
        else if (c.e.kind == 2) { c.s.rate = std::max(0.0f, 3.0f - c.age * 3.0f); DrawSpider(g, c.e, c.s, sink, c.age); }
        else DrawWolfRig(g, c.e, c.s, sink);
    }
    bridgeActorOffset={};
}

void Renderer::LoadGoblinHuman() {
    goblinH = Humanoid{};
    if (!heroOk) return;                                          // needs the hero's animation library
    std::string base;
    for (std::string b : { std::string(GetApplicationDirectory()) + "assets/hero/", std::string("assets/hero/") })
        if (FileExists((b + "Goblin_Body.gltf").c_str())) { base = b; break; }
    if (base.empty()) return;
    for (const char* file : { "Goblin_Body.gltf", "Goblin_Head.gltf" }) {
        Model m = LoadModel((base + file).c_str());
        if (m.meshCount == 0 || m.boneCount == 0) { UnloadModel(m); continue; }
        for (int i = 0; i < m.materialCount; ++i) {
            m.materials[i].shader = lit;
            Texture2D& t = m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture;
            if (t.id > 1 && t.mipmaps <= 1) { GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR); }
        }
        std::vector<int> map(m.boneCount, -1);
        for (int i = 0; i < m.boneCount; ++i) map[i] = HeroBone(m.bones[i].name);
        goblinH.m.push_back(m); goblinH.map.push_back(std::move(map));
    }
    const size_t n = goblinH.m.size();
    if (n == 0) return;
    goblinH.pose.resize(n); goblinH.ptr.resize(n); goblinH.scratch.resize(n);
    for (size_t i = 0; i < n; ++i) {
        goblinH.pose[i].resize(goblinH.m[i].boneCount);
        goblinH.ptr[i] = goblinH.pose[i].data();
        ModelAnimation& a = goblinH.scratch[i];
        a = {}; a.boneCount = goblinH.m[i].boneCount; a.frameCount = 1; a.bones = goblinH.m[i].bones; a.framePoses = &goblinH.ptr[i];
    }
    goblinH.ok = true;
}

void Renderer::HumanPose(Humanoid& h, const CreatureAnim& s, float hunch,int anatomyMode) {
    const int nb = (int)heroBones.size();
    auto Sample = [&](int a, float t, bool loop, std::vector<Transform>& out) {
        const HeroAnim& A = heroAnims[std::clamp(a, 0, (int)heroAnims.size() - 1)];
        float fr = t * A.fps;
        if (loop && A.frames > 1) fr = std::fmod(std::max(0.0f, fr), (float)(A.frames - 1));
        fr = std::clamp(fr, 0.0f, (float)(A.frames - 1));
        int i0 = (int)fr, i1 = std::min(A.frames - 1, i0 + 1);
        float u = fr - i0;
        out.resize(nb);
        for (int b = 0; b < nb; ++b) out[b] = HLerp(A.pose[(size_t)i0 * nb + b], A.pose[(size_t)i1 * nb + b], u);
    };
    std::vector<Transform> cur, prev;
    Sample(s.cur, s.t, s.loop, cur);
    const float k = s.blend * s.blend * (3 - 2 * s.blend);
    if (s.prev >= 0 && k < 1) { Sample(s.prev, s.prevT, s.prevLoop, prev); for (int b = 0; b < nb; ++b) cur[b] = HLerp(prev[b], cur[b], k); }
    const int pel = HeroBone("pelvis"), idle = std::max(0, HeroAnimId("Idle_Loop"));
    if (pel >= 0 && s.cur != HeroAnimId("Death01")) {           // keep clips in place (the game moves the body)
        Vector3 rest = heroAnims[idle].pose[pel].translation;
        Vector3 d = { cur[pel].translation.x - rest.x, 0, cur[pel].translation.z - rest.z };
        for (auto& t : cur) t.translation = Vector3Subtract(t.translation, d);
    }
    if (hunch != 0) {                                             // goblin hunch: tip the spine forward, chin up
        int sp = HeroBone("spine_01"), hd = HeroBone("neck_01");
        auto Subtree = [&](int root, Quaternion q) {
            if (root < 0) return;
            Vector3 piv = cur[root].translation;
            for (int b = 0; b < nb; ++b) {
                int x = b; bool in = false;
                while (x >= 0) { if (x == root) { in = true; break; } x = heroParent[x]; }
                if (!in) continue;
                cur[b].translation = Vector3Add(piv, Vector3RotateByQuaternion(Vector3Subtract(cur[b].translation, piv), q));
                cur[b].rotation = QuaternionNormalize(QuaternionMultiply(q, cur[b].rotation));
            }
        };
        Subtree(sp, QuaternionFromAxisAngle({ 1, 0, 0 }, hunch));
        Subtree(hd, QuaternionFromAxisAngle({ 1, 0, 0 }, -hunch * 0.7f));
    }
    h.world = cur;
    for (size_t m = 0; m < h.m.size(); ++m) {
        for (int i = 0; i < h.m[m].boneCount; ++i) { int a = h.map[m][i]; h.pose[m][i] = a >= 0 ? cur[a] : h.m[m].bindPose[i]; }
        if(anatomyMode==0)UpdateModelAnimation(h.m[m], h.scratch[m], 0);
        else if(anatomyMode==1&&m==0)for(int k=3;k<h.m[m].meshCount;++k) {
            Model garment=h.m[m];garment.meshCount=1;garment.meshes=&h.m[m].meshes[k];UpdateModelAnimation(garment,h.scratch[m],0);
        }
    }
}

void Renderer::DrawGoblinRig(const Game& g, const Enemy& e, CreatureAnim& s, float sink) {
    static const Color tintF[3] = { { 255, 255, 255, 255 }, { 205, 225, 190, 255 }, { 255, 175, 150, 255 } };
    const int f = std::clamp(e.form, 0, 2);
    const bool flash = e.hurtT > 0 || (e.ai == Enemy::Windup && std::fmod(g.time, 0.12f) < 0.05f);
    Color tint = flash ? Color{ 255, 205, 205, 255 } : e.freezeT > 0 ? Color{ 170, 215, 255, 255 } : tintF[f];
    const float sc = 0.62f * e.scale;                            // small: the hero model is 1.85 tall, a goblin ~1.1
    Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    float yaw = (e.facing > 0 ? -18.0f : 198.0f) + 90.0f;       // the base body faces +Z; turned a little toward the camera
    Matrix root = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, sc), MatrixRotateY(yaw * DEG2RAD)), MatrixTranslate(feet.x, feet.y - sink, feet.z));
    HumanPose(goblinH, s, sink > 0 ? 0.0f : 0.38f,world::Ruins(g.depth)?1:0);
    const bool ruins=world::Ruins(g.depth);
    for(size_t i=0;i<goblinH.m.size();++i) {
        if(ruins&&i>0)continue;
        Model& body=goblinH.m[i];std::vector<MaterialMap> saved;
        if(ruins) {
            for(int m=0;m<body.materialCount;++m) {
                auto* maps=body.materials[m].maps;
                saved.push_back(maps[MATERIAL_MAP_DIFFUSE]);saved.push_back(maps[MATERIAL_MAP_NORMAL]);
                Color c=maps[MATERIAL_MAP_DIFFUSE].color;
                if(c.g>c.r*1.15f && c.g>c.b*1.15f) {
                    maps[MATERIAL_MAP_DIFFUSE].texture=ruinsEnemyTextures[1][0];maps[MATERIAL_MAP_DIFFUSE].color={117,143,87,255};maps[MATERIAL_MAP_NORMAL].texture=ruinsEnemyTextures[1][1];
                } else if(c.r>35 && c.r>c.b*1.1f) {
                    maps[MATERIAL_MAP_DIFFUSE].texture=ruinsEnemyTextures[3][0];maps[MATERIAL_MAP_NORMAL].texture=ruinsEnemyTextures[3][1];
                }
            }
            if(!shadowPass){float d=3;SetShaderValue(lit,locSurfaceDetail,&d,SHADER_UNIFORM_FLOAT);}
        }
        if(ruins) {
            // Preserve trousers and boots; replace the shirt and exposed arm shells with continuous anatomy.
            for(int m=3;m<body.meshCount;++m){Model garment=body;garment.meshCount=1;garment.meshes=&body.meshes[m];garment.meshMaterial=&body.meshMaterial[m];Part(garment,root,tint);}
        } else Part(body,root,tint);
        if(ruins) {
            for(int m=0;m<body.materialCount;++m){body.materials[m].maps[MATERIAL_MAP_DIFFUSE]=saved[m*2];body.materials[m].maps[MATERIAL_MAP_NORMAL]=saved[m*2+1];}
            if(!shadowPass){float d=0;SetShaderValue(lit,locSurfaceDetail,&d,SHADER_UNIFORM_FLOAT);}
        }
    }
    if(ruins) {
        Color skin=flash?tint:e.freezeT>0?tint:f==2?Color{134,125,98,255}:Color{117,143,87,255};
        DrawRuinsBody(false,root,skin,f);
    }
    const int head = HeroBone("Head");
    if (!ruins && head >= 0 && sink == 0) {                                 // long pointed ears
        Matrix hm = MatrixMultiply(HMat(goblinH.world[head]), root);
        Color ear = { 120, 170, 80, 255 };
        if (flash) ear = { 255, 190, 180, 255 };
        for (int side = -1; side <= 1; side += 2) {
            // a long leaf-shaped ear: pivot at the base, swept out and back, tip slightly up
            Matrix em = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, 0.5f, 0), MatrixScale(0.05f, 0.24f, 0.09f)), MatrixRotateZ(-side * 1.25f)), MatrixRotateX(-0.45f)),
                                       MatrixTranslate(side * 0.075f, 0.1f, -0.02f));
            Part(sphere, MatrixMultiply(em, hm), ear);
        }
    }
    if(ruins && head>=0) {
        const Matrix hm=MatrixMultiply(HMat(goblinH.world[head]),root);
        Color skin=flash ? tint : e.freezeT>0 ? tint : f==2 ? Color{134,125,98,255} : Color{117,143,87,255};
        auto Ell=[&](Model& m,Vector3 at,Vector3 size,Color c,Vector3 rot=Vector3{}) {
            Matrix x=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(size.x,size.y,size.z),MatrixRotateXYZ(rot)),MatrixTranslate(at.x,at.y,at.z)),hm);Part(m,x,c);
        };
        if(!shadowPass) {float detail=3,fill=0.10f;SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&fill,SHADER_UNIFORM_FLOAT);}
        Ell(ruinsEnemyMesh[7],{0,0.075f,0},{0.24f,0.32f,0.24f},skin,{0,-PI/2,0});
        Ell(ruinsEnemyMesh[7],{0,-0.025f,0.065f},{0.22f,0.12f,0.19f},Shade(skin,0.86f),{0,-PI/2,0});
        Ell(ruinsEnemyMesh[7],{0,0.07f,0.145f},{0.085f,0.16f,0.13f},skin,{0,-PI/2,0});
        for(int sd:{-1,1}) {
            float side=(float)sd;
            Ell(ruinsEnemyMesh[7],{side*0.105f,0.078f,0.04f},{0.11f,0.10f,0.16f},skin,{0,side*0.22f,side*0.15f});
            Ell(ruinsEnemyMesh[5],{side*0.175f,0.13f,-0.03f},{0.13f,0.34f,0.085f},skin,{0,0,-side*1.05f});
            Ell(ruinsEnemyMesh[2],{side*0.18f,0.145f,-0.004f},{0.028f,0.17f,0.028f},Shade(skin,0.65f),{0,0,-side*0.95f});
            Ell(ruinsEnemyMesh[7],{side*0.066f,0.145f,0.10f},{0.12f,0.055f,0.11f},Shade(skin,0.74f),{0,0,side*0.12f});
        }
        if(!shadowPass) {float detail=0;SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);}
        for(int sd:{-1,1}) {
            float side=(float)sd;
            Ell(spiderOrb,{side*0.061f,0.118f,0.137f},{0.044f,0.029f,0.026f},{169,150,78,255});
            Ell(spiderOrb,{side*0.061f,0.118f,0.150f},{0.013f,0.024f,0.009f},{15,19,11,255});
            Ell(ruinsEnemyMesh[5],{side*0.061f,-0.018f,0.143f},{0.021f,0.064f,0.026f},{189,176,133,255},{0,0,side*0.14f});
            Ell(spiderOrb,{side*0.027f,0.023f,0.204f},{0.022f,0.014f,0.008f},{42,45,25,255});
        }
        Ell(ruinsEnemyMesh[0],{0,-0.008f,0.151f},{0.12f,0.010f,0.015f},{52,48,29,255});
        // A healed cheek scar and a chipped ear are visible without relying on a glow.
        Ell(ruinsEnemyMesh[0],{0.106f,0.060f,0.103f},{0.010f,0.075f,0.012f},Shade(skin,0.6f),{0,0,0.45f});
        if(!shadowPass){float zero=0;SetShaderValue(lit,locEnemyFill,&zero,SHADER_UNIFORM_FLOAT);}
        const int spine=HeroBone("spine_03");
        if(spine>=0) {
            Matrix chest=MatrixMultiply(HMat(goblinH.world[spine]),root);
            for(int sd:{-1,1}) {
                Matrix strap=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.055f,0.35f,0.045f),MatrixRotateZ(sd*0.35f)),MatrixTranslate(sd*0.11f,-0.10f,0.135f)),chest);
                Part(ruinsEnemyMesh[0],strap,{90,68,42,255});
            }
        }
    }
    if (sink > 0) return;
    if (e.ai == Enemy::Windup) {                                  // the rock it is about to throw, in the right hand
        const int hb = HeroBone("hand_r");
        if (hb >= 0) {
            Vector3 h = Vector3Transform(Vector3Add(goblinH.world[hb].translation, { 0, 0.05f, 0 }), root);
            Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(0.2f, 0.16f, 0.18f), MatrixRotateXYZ({ 0.4f, 0.8f, 0.2f })), MatrixTranslate(h.x, h.y, h.z)), { 128, 122, 112, 255 });
        }
    }
    if (!shadowPass) {
        Vector3 c = Vector3Transform({ 0, 0, 0 }, root); c.y += 0.5f * e.scale;
        if (e.elite) glows.push_back({ c, 0.8f * e.scale, { 255, 200, 60, (unsigned char)(50 + 25 * std::sin(g.time * 5)) } });
        if (f == 2) glows.push_back({ c, 0.6f * e.scale, { 255, 70, 50, 35 } });
    }
}

void Renderer::DrawSpear(Vector3 base, Vector3 dir, float len, Color shaft) {
    dir = Vector3Normalize(dir);
    Quaternion q = QuaternionFromVector3ToVector3({ 0, 0, 1 }, dir);
    Matrix R = QuaternionToMatrix(q);
    Vector3 mid = Vector3Add(base, Vector3Scale(dir, len * 0.5f));
    Part(cube, MatrixMultiply(MatrixMultiply(MatrixScale(0.035f, 0.035f, len), R), MatrixTranslate(mid.x, mid.y, mid.z)), shaft);
    Vector3 tip = Vector3Add(base, Vector3Scale(dir, len + 0.09f));
    Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(0.05f, 0.03f, 0.2f), R), MatrixTranslate(tip.x, tip.y, tip.z)), { 150, 160, 175, 255 });
    Vector3 bind = Vector3Add(base, Vector3Scale(dir, len - 0.04f));
    Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(0.05f, 0.05f, 0.07f), R), MatrixTranslate(bind.x, bind.y, bind.z)), { 90, 60, 40, 255 });
}

void Renderer::DrawRocks(const Game& g) {                         // thrown rocks: tumbling, lumpy, trailing a little dust
    for (size_t i = 0; i < g.rocks.size(); ++i) {
        const Rock& r = g.rocks[i];
        Vector3 p = W(r.pos.x, r.pos.y, 0.15f);
        if(r.type==WizardFireball) {
            if(!shadowPass){
                float dir=r.vel.x>0?1.f:-1.f;
                Vector3 tail={p.x-.17f*dir,p.y+.014f,p.z};
                const float k=.35f+.65f*r.fade;                     // shrinks and dims past half range
                tail={p.x-.17f*dir*k,p.y+.014f,p.z};
                Part(sphere,Box({.39f*k,.115f*k,.115f*k},tail),{255,92,25,255},1.2f*k);
                Part(sphere,Box({.29f*k,.26f*k,.26f*k},p),{255,217,103,255},1.7f*k);
                glows.push_back({p,.63f*k,{255,98,23,(unsigned char)(200*r.fade)}});
            }
            continue;
        }
        if (r.type == 2) {                                          // golem's crystal shard: a tumbling glowing crystal lump
            if(!shadowPass){float detail=3,gloss=0.9f,fill=0.12f,glow=0.20f;SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&fill,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locMineralGlow,&glow,SHADER_UNIFORM_FLOAT);}
            float a = (3.0f - r.life) * r.spin;
            for (int k = 0; k < 3; ++k) {
                Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.12f, 0.42f - 0.1f * k, 0.12f), MatrixRotateZ(k * 2.1f)), MatrixRotateXYZ({ a, a * 0.6f, a * 0.3f })),
                                          MatrixTranslate(p.x, p.y, p.z));
                Part(golemQuartz, m, { 140, 225, 255, 255 }, 0.0f);
            }
            if (!shadowPass) glows.push_back({ p, 0.45f, { 120, 220, 255, 90 } });
            if(!shadowPass){float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locMineralGlow,&zero,SHADER_UNIFORM_FLOAT);}
            continue;
        }
        if (r.type == 1) {                                          // a thrown spear flies point first
            Vector3 d = Vector3Normalize({ r.vel.x, -r.vel.y, 0 });
            DrawSpear(Vector3Subtract(p, Vector3Scale(d, 0.8f)), d, 1.35f, { 120, 90, 60, 255 });
            continue;
        }
        float a = (3.0f - r.life) * r.spin;
        Matrix rot = MatrixRotateXYZ({ a, a * 0.7f, a * 0.3f });
        const float rs = r.type == 3 ? 2.1f : 1.0f;                 // a troll's chunk of rubble
        Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(0.26f * rs, 0.2f * rs, 0.22f * rs), rot), MatrixTranslate(p.x, p.y, p.z)), { 126, 120, 110, 255 });
        Part(sphere, MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.14f * rs, 0.12f * rs, 0.14f * rs), MatrixTranslate(0.07f * rs, 0.05f * rs, 0)), rot), MatrixTranslate(p.x, p.y, p.z)), { 104, 98, 90, 255 });
        if (!shadowPass && FR(0, 1) < frameDt * 25) SpawnFlame(p, { -r.vel.x / world::TILE * 0.05f, FR(0.1f, 0.4f), 0 }, FR(0.4f, 0.7f), FR(0.12f, 0.2f), 5, { 150, 136, 116, 255 });
    }
    (void)g;
}

// ---------------------------------------------------------------- Ancient stone guardian
void Renderer::DrawShocks(const Game& g) {                         // golem shockwaves: crystal spikes bursting up along the floor
    if(!shadowPass){float detail=3,gloss=0.9f,fill=0.12f,glow=0.25f;SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&fill,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locMineralGlow,&glow,SHADER_UNIFORM_FLOAT);}
    for (const auto& w : g.shocks) {
        Vector3 p = W(w.pos.x, w.pos.y, 0);
        const float a = std::clamp(w.life * 2.0f, 0.0f, 1.0f);
        for (int k = 0; k < 4; ++k) {
            float dx = -w.dir * k * 0.22f, h = (0.75f - 0.15f * k) * a, z = -0.6f + 0.45f * k * ((k % 2) ? 1 : -1) + 0.3f;
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(0.13f, h, 0.13f), MatrixRotateZ(-w.dir * (0.25f + 0.1f * k))), MatrixTranslate(p.x + dx, p.y - 0.05f, z));
            Part(golemQuartz, m, { 150, 230, 255, 255 });
        }
        if (!shadowPass) {
            glows.push_back({ { p.x, p.y + 0.3f, 0 }, 0.8f, { 120, 220, 255, (unsigned char)(90 * a) } });
            if (FR(0, 1) < frameDt * 30) SpawnFlame({ p.x + FR(-0.2f, 0.2f), p.y + 0.05f, FR(-0.8f, 0.6f) }, { -w.dir * FR(0.2f, 0.8f), FR(0.3f, 1.0f), 0 }, FR(0.3f, 0.6f), FR(0.08f, 0.15f), 5, { 140, 140, 150, 255 });
        }
    }
    if(!shadowPass){float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locMineralGlow,&zero,SHADER_UNIFORM_FLOAT);}

}
