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

void Renderer::RigPose(Rig& r, const CreatureAnim& s) {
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
    UpdateModelAnimation(r.m, r.scratch, 0);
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
            float rate = e.freezeT > 0 ? 0.0f : e.bstate == 2 ? 0.25f : e.bstate == 1 ? 1.8f : e.bstate == 3 ? 1.4f : 1.0f;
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
    RigPose(wolfRig, s);
    Part(wolfRig.m, root, tint);
    if (!shadowPass && sink == 0) {
        int hb = -1;
        for (int i = 0; i < wolfRig.m.boneCount; ++i) if (std::strcmp(wolfRig.m.bones[i].name, "Head") == 0) hb = i;
        Vector3 head = hb >= 0 ? Vector3Transform(wolfRig.pose[hb].translation, root) : Vector3Transform({ 0, 0.5f, 0 }, root);
        Vector3 c = Vector3Transform({ 0, 0, 0 }, root); c.y += 0.45f * e.scale;
        if (e.elite) glows.push_back({ c, 0.9f * e.scale, { 255, 200, 60, (unsigned char)(50 + 25 * std::sin(g.time * 5)) } });
        if (f == 2) glows.push_back({ c, 0.7f * e.scale, { 160, 60, 255, 40 } });
        if (f >= 1) glows.push_back({ head, 0.22f * e.scale, f == 2 ? Color{ 255, 50, 120, 120 } : Color{ 255, 140, 50, 100 } });   // glowing eyes
    }
}

void Renderer::DrawHawkRig(const Game& g, const Enemy& e, CreatureAnim& s) {
    Vector3 c = W(e.box.x + e.box.w / 2, e.box.y + e.box.h / 2, 0.15f);
    const bool hurt = e.hurtT > 0, frozen = e.freezeT > 0;
    const Color tint = hurt ? Color{ 255, 150, 150, 255 } : frozen ? Color{ 170, 210, 255, 255 } : WHITE;
    float pitch = 0, bank = 0;
    if (e.bstate == 2) pitch = -std::atan2(-e.vel.y, std::fabs(e.vel.x) + 1) * 0.8f;        // dive: nose down
    else if (e.bstate == 1) pitch = 0.35f;                                                    // rear up before the dive
    else bank = 0.25f * std::sin(g.time * 1.3f + e.orbitA);                                   // lazy banking while circling
    const float sc = hawkRig.fit;
    RigPose(hawkRig, s);
    // the clip flies with the body upright, so level it: rotate the tail->head axis of the current pose onto -Z (the beak
    // direction), centred on the body; then scale, turn the beak to +X, tilt toward the camera, pitch/bank, face left/right
    Vector3 head = hawkRig.center, tail = hawkRig.center;
    for (int i = 0; i < hawkRig.m.boneCount; ++i) {
        if (std::strcmp(hawkRig.m.bones[i].name, "head") == 0) head = hawkRig.pose[i].translation;
        if (std::strcmp(hawkRig.m.bones[i].name, "spine") == 0) tail = hawkRig.pose[i].translation;
    }
    Vector3 axis = Vector3Subtract(head, tail), mid = Vector3Lerp(head, tail, 0.45f);
    Quaternion level = Vector3Length(axis) > 1e-4f ? QuaternionFromVector3ToVector3(Vector3Normalize(axis), { 0, 0, -1 }) : QuaternionIdentity();
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixTranslate(-mid.x, -mid.y, -mid.z), QuaternionToMatrix(level)), MatrixScale(sc, sc, sc));
    m = MatrixMultiply(m, MatrixRotateY(-90 * DEG2RAD));
    m = MatrixMultiply(m, MatrixRotateX(0.35f + bank));
    m = MatrixMultiply(m, MatrixRotateZ(pitch));
    m = MatrixMultiply(m, MatrixRotateY(e.facing > 0 ? 0 : PI));
    m = MatrixMultiply(m, MatrixTranslate(c.x, c.y, c.z));
    Part(hawkRig.m, m, tint);
    (void)g;
}

void Renderer::DrawCorpses(const Game& g) {
    for (auto& c : corpses) {
        float sink = std::max(0.0f, c.age - 1.6f) * 0.5f;            // lie still, then sink into the ground
        if (c.e.kind == 1) DrawGoblinRig(g, c.e, c.s, sink);
        else if (c.e.kind == 3) DrawLizardRig(g, c.e, c.s, sink);
        else if (c.e.kind == 2) { c.s.rate = std::max(0.0f, 3.0f - c.age * 3.0f); DrawSpider(g, c.e, c.s, sink, c.age); }
        else DrawWolfRig(g, c.e, c.s, sink);
    }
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

void Renderer::HumanPose(Humanoid& h, const CreatureAnim& s, float hunch) {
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
        UpdateModelAnimation(h.m[m], h.scratch[m], 0);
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
    HumanPose(goblinH, s, sink > 0 ? 0.0f : 0.38f);
    for (auto& m : goblinH.m) Part(m, root, tint);
    const int head = HeroBone("Head");
    if (head >= 0 && sink == 0) {                                 // long pointed ears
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
        if (r.type == 2) {                                          // golem's crystal shard: a tumbling glowing crystal lump
            float a = (3.0f - r.life) * r.spin;
            for (int k = 0; k < 3; ++k) {
                Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.12f, 0.42f - 0.1f * k, 0.12f), MatrixRotateZ(k * 2.1f)), MatrixRotateXYZ({ a, a * 0.6f, a * 0.3f })),
                                          MatrixTranslate(p.x, p.y, p.z));
                Part(crystalM, m, { 140, 225, 255, 255 }, shadowPass ? 0.0f : 0.8f);
            }
            if (!shadowPass) glows.push_back({ p, 0.45f, { 120, 220, 255, 90 } });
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
void Renderer::DrawGolem(const Game& g, const Enemy& e) {
    static const Color stone[3] = { { 133, 127, 110, 255 }, { 124, 121, 132, 255 }, { 143, 119, 109, 255 } };
    static const Color crystal[3] = { { 65, 208, 220, 255 }, { 156, 122, 236, 255 }, { 232, 118, 152, 255 } };
    const int form = std::clamp(e.form, 0, 2);
    const bool asleep = e.home == 0, exposed = e.bt > 0;
    const Color rock = e.hurtT > 0 ? Color{ 225, 180, 165, 255 } :
                       e.freezeT > 0 ? Color{ 157, 193, 207, 255 } : stone[form];
    const Color dark = Shade(rock, 0.70f), edge = Shade(rock, 1.10f), crys = crystal[form];
    const Color moss = { 66, 79, 57, 255 };
    const float sc = e.scale * 0.95f;
    const Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    const float yaw = e.facing > 0 ? -0.3f : PI + 0.3f;
    const Matrix root = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, sc), MatrixRotateY(yaw)), MatrixTranslate(feet.x, feet.y, feet.z));
    auto Stone = [&](Vector3 c, Vector3 size, Color col, Vector3 rot = { 0, 0, 0 }, float em = 0.0f) {
        const Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(size.x, size.y, size.z), MatrixRotateXYZ(rot)), MatrixTranslate(c.x, c.y, c.z)), root);
        Part(guardianStone, m, col, shadowPass ? 0.0f : em);
    };
    auto Segment = [&](Vector3 a, Vector3 b, float width, float depth, Color col, float em = 0.0f) {
        const Vector3 d = Vector3Subtract(b, a);
        const float len = Vector3Length(d);
        if (len < 0.0001f) return;
        const Matrix rotation = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Scale(d, 1.0f / len)));
        const Vector3 center = Vector3Lerp(a, b, 0.5f);
        const Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(width, len, depth), rotation), MatrixTranslate(center.x, center.y, center.z)), root);
        Part(guardianStone, m, col, shadowPass ? 0.0f : em);
    };
    auto Veins = [&](Vector3 c, Vector3 size, Vector3 rot, float strength = 1.0f) {
        const Matrix local = MatrixMultiply(MatrixMultiply(MatrixScale(size.x, size.y, size.z), MatrixRotateXYZ(rot)), MatrixTranslate(c.x, c.y, c.z));
        for (const auto& path : guardianVeins) for (size_t i = 0; i + 1 < path.size(); i += 2) {
            Segment(Vector3Transform(path[i], local), Vector3Transform(path[i + 1], local), 0.016f, 0.016f, crys,
                    strength * (asleep ? 0.12f : exposed ? 1.0f : 0.58f));
        }
    };
    const float pulse = 0.5f + 0.5f * std::sin(g.time * (exposed ? 9.0f : 2.0f));
    const float seamEm = asleep ? 0.15f : exposed ? 1.15f : 0.85f;
    auto Seam = [&](Vector3 a, Vector3 b, float width = 0.035f) { Segment(a, b, width, width, crys, seamEm); };
    auto Crystal = [&](Vector3 at, float h, float w, Vector3 rot, float em) {
        const Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(w, h, w), MatrixRotateXYZ(rot)), MatrixTranslate(at.x, at.y, at.z)), root);
        Part(crystalM, m, Mix(crys, WHITE, 0.22f), shadowPass ? 0.0f : em);
    };
    // ---- pose from the AI state
    const float walk = std::fabs(e.vel.x) > 5 ? 1.0f : 0.0f, ph = e.box.x * 0.055f;
    float drop = asleep ? 0.35f : 0.0f, lean = asleep ? 0.45f : 0.19f;
    float aL1 = 0.15f + 0.35f * walk * std::sin(ph), aL2 = 0.35f, aR1 = 0.15f - 0.35f * walk * std::sin(ph), aR2 = 0.35f;   // arm angles from straight down, toward forward
    auto U = [&](float dur) { return std::clamp(1.0f - e.aiT / dur, 0.0f, 1.0f); };
    if (asleep) { aL1 = aR1 = 0.5f; aL2 = aR2 = 1.2f; }
    else if (e.ai == Enemy::Windup && e.bstate == 1) { float u = U(0.85f); aL1 = aR1 = 0.15f + 2.75f * u; aL2 = aR2 = 0.35f + 0.2f * u; lean = 0.12f - 0.3f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 1) { aL1 = aR1 = 1.25f; aL2 = aR2 = 0.25f; lean = 0.55f; drop = 0.25f; }
    else if (e.ai == Enemy::Windup && e.bstate == 3) { float u = U(0.65f); aR1 = 0.15f - 2.4f * u; aR2 = 0.3f; lean = 0.12f - 0.15f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 3) { aR1 = 1.5f; aR2 = 0.1f; lean = 0.3f; }
    else if (e.ai == Enemy::Windup && e.bstate == 4) { float u = U(0.55f); aR1 = 0.15f - 0.8f * u; aR2 = 0.35f + 1.3f * u; lean = 0.12f - 0.1f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 4) { aR1 = 1.55f; aR2 = 0.05f; lean = 0.35f; }
    const float bob = walk * 0.05f * std::fabs(std::cos(ph)) + (asleep ? 0.02f * std::sin(g.time * 1.2f) : 0.0f);
    // Uneven, weight-bearing boulders; no boot soles, knee guards or parallel limb plates.
    for (int sd : { -1, 1 }) {
        const float side = (float)sd;
        const float swing = walk * 0.25f * std::sin(ph + (sd > 0 ? 0 : PI));
        const float lift = walk * 0.10f * std::max(0.0f, std::cos(ph + (sd > 0 ? 0 : PI)));
        const Vector3 hip = { -0.08f, 1.03f - drop, side * 0.36f };
        const Vector3 foot = { swing + (asleep ? 0.25f : 0), 0.16f + lift, side * 0.40f };
        const Vector3 knee = { 0.10f + swing * 0.5f, 0.58f - drop * 0.4f + lift, side * 0.40f };
        Segment(hip, knee, 0.51f, 0.54f, dark);
        Segment(knee, foot, sd > 0 ? 0.49f : 0.55f, 0.49f, rock);
        Stone(knee, { 0.51f, 0.43f, 0.54f }, edge, { 0.20f * side, 0.1f, -0.24f });
        Stone({ foot.x + 0.15f, foot.y, foot.z }, { 0.80f, 0.38f, 0.59f }, rock, { 0.04f, side * 0.16f, -0.08f });
        Veins(knee, { 0.51f, 0.43f, 0.54f }, { 0.20f * side, 0.1f, -0.24f }, 0.65f);
    }
    const Matrix bodyM = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -1.0f, 0), MatrixRotateZ(-lean)), MatrixTranslate(0, 1.0f - drop + bob, 0));
    auto B = [&](Vector3 v) { return Vector3Transform(v, bodyM); };
    // A broad hunched back and tapering abdomen, like a statue eroded into natural crags.
    Stone(B({ -0.26f, 1.80f, 0 }), { 1.17f, 1.28f, 1.16f }, rock, { 0.12f, 0.18f, -lean - 0.10f });
    Stone(B({ -0.05f, 1.10f, 0 }), { 1.08f, 0.65f, 1.12f }, dark, { 0, 0.22f, 0.13f });
    Stone(B({ 0.07f, 1.34f, 0 }), { 0.86f, 0.60f, 1.04f }, rock, { 0.12f, -0.18f, -0.16f });
    Stone(B({ -0.29f, 2.14f, 0 }), { 1.17f, 0.66f, 1.39f }, edge, { 0.11f, -0.12f, -lean + 0.22f });
    Stone(B({ -0.69f, 2.02f, -0.12f }), { 0.62f, 0.83f, 0.86f }, dark, { 0.12f, 0.2f, -0.3f });

    Stone(B({ 0.18f, 1.79f, 0 }), { 0.96f, 1.08f, 1.04f }, rock, { 0.05f, 0.08f, -lean });

    // A deep socket, visible from either facing direction. The plates physically part on vulnerability.
    const float duration = e.hp < e.maxHp * 0.5f ? 1.8f : 2.4f;
    const float opening = !exposed ? 0.0f : e.bt > duration ? 1.0f :
        std::clamp(std::min((duration - e.bt) * 10.0f, e.bt * 8.0f), 0.0f, 1.0f);
    for (int sd : { -1, 1 }) {
        if (sd != (e.facing > 0 ? 1 : -1)) continue;
        const float side = (float)sd;
        Stone(B({ 0.36f, 1.74f, side * 0.47f }), { 0.98f, 0.99f, 0.18f }, { 32, 36, 30, 255 }, { 0, 0, -lean });
        // Broken oval rim: unequal stones, not a rectangular hatch.
        for (int k = 0; k < 7; ++k) {
            const float angle = k * 2 * PI / 7.0f + 0.12f;
            const Vector3 c = B({ 0.36f + std::cos(angle) * 0.43f, 1.74f + std::sin(angle) * 0.40f, side * 0.57f });
            Stone(c, { 0.29f + 0.08f * H(k, 4), 0.34f + 0.06f * H(k, 7), 0.33f },
                  k % 2 ? rock : edge, { side * 0.12f, 0.07f * k, angle - lean });
        }
        const Vector3 heart = B({ 0.36f, 1.74f, side * (0.60f + 0.23f * opening) });
        const float heartWidth = 0.10f + 0.14f * opening;
        Crystal(heart, 0.32f, heartWidth, { 0, g.time * 0.45f * side, -lean }, exposed ? 1.15f : 0.22f);
        Crystal(heart, 0.26f, heartWidth, { 0, g.time * 0.45f * side, PI - lean }, exposed ? 0.95f : 0.18f);
        for (int half : { -1, 1 }) {
            const float h = (float)half;
            Stone(B({ 0.36f + h * (0.19f + 0.30f * opening), 1.74f + h * (0.06f + 0.13f * opening),
                      side * (0.74f - 0.10f * opening) }), { 0.47f, half < 0 ? 0.83f : 0.72f, 0.36f }, half < 0 ? rock : edge,
                  { 0.14f * h, side * h * (0.12f + opening * 0.36f), -lean + h * (0.10f + opening * 0.25f) });
        }
        // Hairline fissures in the sleeping shell, with a little lichen in the upper hollows.
        if (opening < 0.15f) {
            Seam(B({ 0.36f, 1.47f, side * 0.84f }), B({ 0.31f, 1.70f, side * 0.88f }), 0.020f);
            Seam(B({ 0.31f, 1.70f, side * 0.88f }), B({ 0.40f, 1.99f, side * 0.82f }), 0.018f);
        }
        Stone(B({ -0.39f, 2.34f, side * 0.33f }), { 0.41f, 0.075f, 0.35f }, moss, { 0.12f, 0.1f, -lean });
        if (!shadowPass && exposed) {
            const Vector3 p = Vector3Transform(B({ 0.36f, 1.74f, side * 0.80f }), root);
            glows.push_back({ p, (0.24f + 0.03f * pulse) * sc, { crys.r, crys.g, crys.b, 55 } });
        }
    }
    // A worn monolithic face sunk between the shoulders. Broken brow, broad nose, no helmet or visor.
    Stone(B({ 0.16f, 2.37f, 0 }), { 0.68f, 0.67f, 0.66f }, rock, { 0.08f, -0.12f, -lean * 0.6f });
    Stone(B({ 0.41f, 2.42f, -0.10f }), { 0.35f, 0.20f, 0.38f }, edge, { 0.16f, 0.2f, -0.24f });
    Stone(B({ 0.40f, 2.40f, 0.17f }), { 0.30f, 0.17f, 0.25f }, rock, { -0.12f, 0.18f, 0.13f });
    Stone(B({ 0.47f, 2.29f, 0.02f }), { 0.25f, 0.32f, 0.25f }, edge, { 0, 0.2f, -0.10f });
    Stone(B({ 0.30f, 2.17f, 0 }), { 0.42f, 0.28f, 0.48f }, dark, { 0.13f, 0, -0.13f });
    for (int sd : { -1, 1 }) {
        const float side = (float)sd;
        Stone(B({ 0.40f, 2.37f, side * 0.20f }), { 0.13f, 0.09f, 0.12f }, { 34, 37, 30, 255 });
        Stone(B({ 0.43f, 2.38f, side * 0.235f }), { 0.063f, 0.045f, 0.067f }, crys, {}, asleep ? 0.1f : 0.7f);
    }
    // Unequal craggy shoulders and long stone arms, with only sparse crystal growth.
    for (int sd : { -1, 1 }) {
        const float side = (float)sd;
        const float a1 = sd > 0 ? aR1 : aL1, a2 = sd > 0 ? aR2 : aL2;
        const Vector3 sh = B({ -0.44f, 2.18f, side * 0.84f });
        const Vector3 shoulderSize = { sd > 0 ? 0.95f : 0.80f, sd > 0 ? 0.77f : 0.64f, 0.79f };
        const Vector3 shoulderRot = { 0.18f * side, 0.12f * side, -lean + 0.26f * side };
        Stone(sh, shoulderSize, rock, shoulderRot);
        Veins(sh, shoulderSize, shoulderRot);
        Stone(Vector3Add(sh, { -0.18f, 0.28f, side * 0.04f }), { 0.42f, 0.12f, 0.40f }, moss, { 0.1f, side * 0.2f, 0.15f });
        const Matrix leanM = MatrixRotateZ(-lean);
        const Vector3 d1 = Vector3Transform({ std::sin(a1), -std::cos(a1), 0 }, leanM);
        const Vector3 d2 = Vector3Transform({ std::sin(a1 + a2), -std::cos(a1 + a2), 0 }, leanM);
        Vector3 elbow = Vector3Add(sh, Vector3Scale(d1, 0.60f)); elbow.z += side * 0.06f;
        Vector3 fist = Vector3Add(elbow, Vector3Scale(d2, 0.60f)); fist.z += side * 0.05f;
        Segment(sh, elbow, 0.46f, 0.48f, dark);
        Stone(elbow, { 0.45f, 0.40f, 0.46f }, rock, { 0.18f, 0.12f, 0.27f * side });
        Segment(elbow, fist, 0.51f, 0.54f, rock);
        const Vector3 handSize = { sd > 0 ? 0.76f : 0.69f, 0.64f, 0.70f };
        const Vector3 handRot = { 0.20f, side * 0.19f, 0.19f * side };
        Stone(fist, handSize, dark, handRot);
        Veins(fist, handSize, handRot, 0.8f);
        for (int k = 0; k < 3; ++k)
            Stone(Vector3Add(fist, { 0.20f + 0.04f * H(k, sd), -0.02f, (k - 1) * 0.18f }),
                  { 0.35f, 0.37f + H(k, 3) * 0.10f, 0.24f }, rock, { 0.12f, 0, (k - 1) * 0.18f });
        Crystal(Vector3Add(sh, { -0.20f, 0.26f, side * 0.08f }), sd > 0 ? 0.22f : 0.31f, 0.075f, { side * 0.24f, 0, 0.40f }, seamEm);

    }
}

void Renderer::DrawShocks(const Game& g) {                         // golem shockwaves: crystal spikes bursting up along the floor
    for (const auto& w : g.shocks) {
        Vector3 p = W(w.pos.x, w.pos.y, 0);
        const float a = std::clamp(w.life * 2.0f, 0.0f, 1.0f);
        for (int k = 0; k < 4; ++k) {
            float dx = -w.dir * k * 0.22f, h = (0.75f - 0.15f * k) * a, z = -0.6f + 0.45f * k * ((k % 2) ? 1 : -1) + 0.3f;
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(0.13f, h, 0.13f), MatrixRotateZ(-w.dir * (0.25f + 0.1f * k))), MatrixTranslate(p.x + dx, p.y - 0.05f, z));
            Part(crystalM, m, { 150, 230, 255, 255 }, shadowPass ? 0.0f : 0.8f);
        }
        if (!shadowPass) {
            glows.push_back({ { p.x, p.y + 0.3f, 0 }, 0.8f, { 120, 220, 255, (unsigned char)(90 * a) } });
            if (FR(0, 1) < frameDt * 30) SpawnFlame({ p.x + FR(-0.2f, 0.2f), p.y + 0.05f, FR(-0.8f, 0.6f) }, { -w.dir * FR(0.2f, 0.8f), FR(0.3f, 1.0f), 0 }, FR(0.3f, 0.6f), FR(0.08f, 0.15f), 5, { 140, 140, 150, 255 });
        }
    }
}
