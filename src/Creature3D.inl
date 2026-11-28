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
    if (LoadRig(hawkRig, "hawk.glb")) {
        BoundingBox bb = GetModelBoundingBox(hawkRig.m);
        hawkRig.fit = 1.7f / std::max(0.01f, bb.max.x - bb.min.x);   // wingspan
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
        if (e.flying) {
            if (!hawkRig.ok) continue;
            int fly = RigAnim(hawkRig, "Fly");
            float rate = e.freezeT > 0 ? 0.0f : e.bstate == 2 ? 0.25f : e.bstate == 1 ? 1.8f : e.bstate == 3 ? 1.4f : 1.0f;
            SetClip(s, fly, true, rate);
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
        if (s.last.flying || !wolfRig.ok || s.last.box.y > g.lvl.PixelH()) continue;
        Corpse c; c.e = s.last; c.s = s;
        c.e.hurtT = 0; c.e.freezeT = 0; c.e.ai = Enemy::Patrol; c.e.elite = false;
        SetClip(c.s, RigAnim(wolfRig, "Death"), false, 1.2f);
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
    // local: centre the mesh, scale, turn its -Z beak to +X, tilt toward the camera, then pitch/bank and face left/right
    Matrix m = MatrixMultiply(MatrixTranslate(-hawkRig.center.x, -hawkRig.center.y, -hawkRig.center.z), MatrixScale(sc, sc, sc));
    m = MatrixMultiply(m, MatrixRotateY(-90 * DEG2RAD));
    m = MatrixMultiply(m, MatrixRotateX(0.35f + bank));
    m = MatrixMultiply(m, MatrixRotateZ(pitch));
    m = MatrixMultiply(m, MatrixRotateY(e.facing > 0 ? 0 : PI));
    m = MatrixMultiply(m, MatrixTranslate(c.x, c.y, c.z));
    RigPose(hawkRig, s);
    Part(hawkRig.m, m, tint);
    (void)g;
}

void Renderer::DrawCorpses(const Game& g) {
    for (auto& c : corpses) {
        float sink = std::max(0.0f, c.age - 1.6f) * 0.5f;            // lie still, then sink into the ground
        DrawWolfRig(g, c.e, c.s, sink);
    }
}
