#include "R3DInternal.h"

// Hero3D.inl — the skinned hero: Quaternius CC0 "Ranger" outfit on the universal base rig, driven by the
// retargeted Universal Animation Library (assets/hero/hero_anims.bin, built by tools/retarget/retarget.py).
// Poses are world-space (model space) TRS per bone; each frame we sample + crossfade, add procedural tweaks
// (bow aim, ledge hang), then CPU-skin every model part with raylib's UpdateModelAnimation. F4 = old hero.
// Included from Render3D.cpp.

static constexpr float HERO_SCALE = 0.7f;

void Renderer::LoadHero() {
    heroOk = false;
    std::string base;
    for (std::string b : { std::string(GetApplicationDirectory()) + "assets/hero/", std::string("assets/hero/") })
        if (FileExists((b + "hero_anims.bin").c_str())) { base = b; break; }
    if (base.empty()) return;
    // ---- animation library
    FILE* f = std::fopen((base + "hero_anims.bin").c_str(), "rb");
    if (!f) return;
    char magic[4]; int nb = 0, na = 0;
    bool ok = std::fread(magic, 1, 4, f) == 4 && std::memcmp(magic, "HRA1", 4) == 0 && std::fread(&nb, 4, 1, f) == 1 && std::fread(&na, 4, 1, f) == 1 && nb > 0 && nb < 256;
    if (ok) {
        heroBones.resize(nb);
        for (int i = 0; i < nb && ok; ++i) { char n[32]; ok = std::fread(n, 1, 32, f) == 32; n[31] = 0; heroBones[i] = n; }
        for (int a = 0; a < na && ok; ++a) {
            HeroAnim an; char n[32]; int fr = 0; float fps = 30;
            ok = std::fread(n, 1, 32, f) == 32 && std::fread(&fr, 4, 1, f) == 1 && std::fread(&fps, 4, 1, f) == 1 && fr > 0;
            if (!ok) break;
            n[31] = 0; an.name = n; an.frames = fr; an.fps = fps;
            std::vector<float> raw((size_t)fr * nb * 10);
            ok = std::fread(raw.data(), 4, raw.size(), f) == raw.size();
            an.pose.resize((size_t)fr * nb);
            for (size_t k = 0; k < an.pose.size(); ++k) {
                const float* r = &raw[k * 10];
                an.pose[k] = { { r[0], r[1], r[2] }, { r[3], r[4], r[5], r[6] }, { r[7], r[8], r[9] } };
            }
            heroAnims.push_back(std::move(an));
        }
    }
    std::fclose(f);
    if (!ok || heroAnims.empty()) { heroAnims.clear(); return; }
    // ---- model parts (body outfit, face, hair/beard); each has its own skin, matched to the library by bone name
    for (const char* file : { "Male_Ranger_game.gltf", "Hero_Head.gltf", "Hair_Beard_game.gltf" }) {
        std::string path = base + file;
        if (!FileExists(path.c_str())) continue;
        Model m = LoadModel(path.c_str());
        if (m.meshCount == 0 || m.boneCount == 0) { UnloadModel(m); continue; }
        for (int i = 0; i < m.materialCount; ++i) {
            m.materials[i].shader = lit;
            Texture2D& t = m.materials[i].maps[MATERIAL_MAP_DIFFUSE].texture;
            if (t.id > 1 && t.mipmaps <= 1) { GenTextureMipmaps(&t); SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR); }
        }
        std::vector<int> map(m.boneCount, -1);
        for (int i = 0; i < m.boneCount; ++i) map[i] = HeroBone(m.bones[i].name);
        if (std::strcmp(file,"Male_Ranger_game.gltf")==0) {
            heroOutfitPart=(int)heroM.size();
            // The hood is the outfit's only mesh entirely above the shoulders.
            for (int i=0;i<m.meshCount;++i) {
                BoundingBox box=GetMeshBoundingBox(m.meshes[i]);
                // Identify the ranger garment pieces in their unposed model space.
                bool boot=box.min.y<.01f && box.max.y>.53f && box.max.y<.58f;
                bool chest=box.min.y>.89f && box.min.y<.94f && box.max.y>1.58f && box.max.y<1.62f;
                if ((boot || chest) && m.meshes[i].texcoords) {
                    auto& surface=boot?bootSurface:chestSurface;
                    surface.mesh=i;
                    Mesh& mesh=m.meshes[i];
                    surface.uv.resize(mesh.vertexCount*2);
                    for (int k=0;k<mesh.vertexCount;++k) {
                        const float* p=mesh.vertices+3*k;
                        float cx=boot?std::copysign(.105f,p[0]):0.f;
                        float u=std::atan2(std::fabs(p[0]-cx),p[2]+(boot?.06f:.032f))/PI;
                        float v=(p[1]-box.min.y)/(box.max.y-box.min.y);
                        surface.uv[2*k]=((boot?256.f:0.f)+.5f+255*u)/512;
                        surface.uv[2*k+1]=(.5f+255*v)/256;
                    }
                }
                if(box.min.x>.12f && box.max.x>.34f && box.max.x<.37f && box.min.y>1.43f) rangerShoulder=i;
                if (box.min.y>1.50f && box.max.y>1.80f) heroHoodMesh=i;
            }
        }
        if (std::strcmp(file,"Hair_Beard_game.gltf")==0) heroHairPart=(int)heroM.size();
        if (std::strcmp(file,"Hero_Head.gltf")==0) {
            for (int i=0;i<m.boneCount;++i) {
                const Matrix inv=MatrixInvert(HMat(m.bindPose[i]));
                if (!std::strcmp(m.bones[i].name,"upperarm_l") || !std::strcmp(m.bones[i].name,"upperarm_r")) {
                    float x=m.bindPose[i].translation.x;
                    int side=x>0;
                    shoulderBone[side]=map[i];
                    shoulderBind[side]=Mul(Tz(std::copysign(.219f,x),1.495f,-.06f),inv);
                }
                if (std::strcmp(m.bones[i].name,"Head")==0) {
                    heroHeadBone=map[i];
                    helmetBind=Mul(Tz(0,1.716f,.002f),inv);
                }
                if (std::strcmp(m.bones[i].name,"spine_03")==0) {
                    heroSpineBone=map[i];
                    bowBackBind=Mul(Mul(Rz(-32),Tz(0,1.24f,-.19f)),inv);
                }
            }
        }
        heroM.push_back(m);
        heroMap.push_back(std::move(map));
    }
    if (heroM.empty()) return;
    heroModelPose.resize(heroM.size());
    heroFramePtr.resize(heroM.size());
    heroScratch.resize(heroM.size());
    for (size_t i = 0; i < heroM.size(); ++i) {
        heroModelPose[i].resize(heroM[i].boneCount);
        heroFramePtr[i] = heroModelPose[i].data();
        ModelAnimation& a = heroScratch[i];
        a = {};
        a.boneCount = heroM[i].boneCount; a.frameCount = 1;
        a.bones = heroM[i].bones; a.framePoses = &heroFramePtr[i];
    }
    // parents in library order (from the body's skeleton)
    heroParent.assign(nb, -1);
    for (int i = 0; i < heroM[0].boneCount; ++i) {
        int a = heroMap[0][i], pp = heroM[0].bones[i].parent;
        if (a >= 0 && pp >= 0) heroParent[a] = heroMap[0][pp];
    }
    heroLoopT.assign(heroAnims.size(), 0);
    hPose = heroAnims[0].pose; hPose.resize(nb);
    int idle = HeroAnimId("Idle_Loop");
    if (idle >= 0) hPose.assign(heroAnims[idle].pose.begin(), heroAnims[idle].pose.begin() + nb);
    hPrevPose = hPose;
    heroOk = true;
    TraceLog(LOG_INFO, "HERO: %d bones, %d anims, %d parts", nb, (int)heroAnims.size(), (int)heroM.size());
}

// front edge (z) of the platform at a tile, matching how Build() dressed it: a branch, a treehouse deck or a shelf fungus
float Renderer::PlatformFrontZ(const Game& g, int col, int row, float px) const {   // px: world x (units)
    const world::Level& L = g.lvl;
    if (world::Region(g.depth) != 0) return 0.3f;                  // cave rock ledge / Ruins Deep stone landing
    for (const auto& t : L.climbs) if (col >= t.cx - 7 && col <= t.cx + 7 && row >= t.topRow && row < t.groundRow) return -0.15f;   // climbing-tree branch
    int x = col, xe = col;
    while (x > 0 && L.At(x - 1, row) == world::Platform) --x;
    while (xe + 1 < L.w && L.At(xe + 1, row) == world::Platform) ++xe;
    float kind = H(x * 131 + row, 7);
    if (kind < 0.34f) return -0.15f;                              // mossy branch (tube centred near z -0.35)
    if (kind < 0.67f) return 0.48f;                               // treehouse deck boards
    const float mid = (x + xe + 1) * 0.5f, rx = (xe + 1 - x) * 0.5f + 0.25f;   // shelf fungus: an ellipse in x-z
    float u = std::clamp((px - mid) / rx, -0.97f, 0.97f);
    return -1.85f + 2.75f * std::sqrt(1 - u * u) - 0.1f;
}

Matrix Renderer::HeroRoot(const Game& g) const {
    const Player& p = g.pl;
    Vector3 feet = Vector3Add(W(p.box.x + p.box.w / 2, p.box.y + p.box.h), p.hanging ? heroHangOff : Vector3{ 0, 0, 0 });
    return MatrixMultiply(MatrixMultiply(MatrixScale(HERO_SCALE, HERO_SCALE, HERO_SCALE), MatrixRotateY((playerYaw + heroYawOff) * DEG2RAD)), MatrixTranslate(feet.x, feet.y, feet.z));
}

void Renderer::UpdateHero(const Game& g) {
    const Player& p = g.pl;
    const int nb = (int)heroBones.size();
    const float dt = frameDt;
    const float yawT = p.hanging && p.hangUnder ? (p.facing > 0 ? -55.0f : 235.0f) : (p.facing > 0 ? -20.0f : 200.0f);   // hanging below: turn toward the camera
    playerYaw += (yawT - playerYaw) * std::min(1.0f, dt * 14);

    // ---- choose the clip: name, and either a progress (0..1, one-shot) or a looping playback rate
    const char* clip = "Idle_Loop"; float prog = -1, rate = 1, a0 = 0, a1 = 1, fade = 0.12f;
    const bool moving = p.onGround && std::fabs(p.vel.x) > 20;
    const bool bowOn = p.drawing || p.bowAnim > 0;
    if (p.hanging) { clip = "Idle_Loop"; rate = 0.5f; }         // legs dangle; the arms are set by IK below
    else if (p.pullT > 0) { clip = "Jump_Start"; prog = 1.0f - p.pullT / 0.22f; a0 = 0.3f; a1 = 0.8f; fade = 0.06f; }
    else if (p.rollT > 0) { clip = "Roll"; prog = 1.0f - p.rollT / 0.30f; a0 = 0.08f; a1 = 0.72f; fade = 0.05f; }
    else if (p.attackT > 0) {
        float dur = p.combo == 3 ? 0.36f : 0.28f;
        clip = "Sword_Attack"; prog = 1.0f - p.attackT / dur; a0 = 0.18f; a1 = 0.62f; fade = 0.05f;
    }
    else if (bowOn && moving) { clip = "Walk_Loop"; rate = std::fabs(p.vel.x) / 70.0f * ((p.vel.x > 0) == (p.facing > 0) ? 1.0f : -1.0f); fade = 0.12f; }   // legs walk, the upper body aims (layered below)
    else if (bowOn) { clip = "Pistol_Aim_Neutral"; prog = 0.5f; fade = 0.08f; }
    else if (p.castT > 0) { clip = "Spell_Simple_Shoot"; prog = 1.0f - p.castT / (p.castSpell == SP_FROST ? 0.5f : 0.3f); fade = 0.06f; }
    else if (p.hurtFlash > 0) { clip = "Hit_Chest"; prog = 0.45f; fade = 0.05f; }
    else if (!p.onGround) { clip = "Jump_Loop"; rate = 1; }
    else if (moving && p.sprinting) { clip = "Sprint_Loop"; rate = std::fabs(p.vel.x) / 210.0f; }
    else if (moving) { clip = std::fabs(p.vel.x) < 70 ? "Walk_Loop" : "Jog_Fwd_Loop"; rate = std::fabs(p.vel.x) / (std::fabs(p.vel.x) < 70 ? 70.0f : 150.0f); }
    int id = HeroAnimId(clip);
    if (id < 0) id = 0;
    const HeroAnim& A = heroAnims[id];
    if (A.name != heroAnimName) {                       // crossfade from wherever we are
        hPrevPose = hPose; hBlend = 0; heroAnimName = A.name;
        if (prog < 0) heroAnimT = 0;
        hCur = id;
    }
    heroFadeT = fade;
    auto Sample = [&](const HeroAnim& an, float t, bool loop, std::vector<Transform>& out) {
        float fr = t * an.fps;
        int n = an.frames;
        if (loop && n > 1) fr = std::fmod(std::max(0.0f, fr), (float)(n - 1));
        fr = std::clamp(fr, 0.0f, (float)(n - 1));
        int i0 = (int)fr, i1 = std::min(n - 1, i0 + 1);
        float u = fr - i0;
        out.resize(nb);
        for (int b = 0; b < nb; ++b) out[b] = HLerp(an.pose[(size_t)i0 * nb + b], an.pose[(size_t)i1 * nb + b], u);
    };
    std::vector<Transform> cur;
    if (prog >= 0) {
        float u = a0 + (a1 - a0) * std::clamp(prog, 0.0f, 1.0f);
        Sample(A, u * (A.frames - 1) / A.fps, false, cur);
    } else {
        heroAnimT += dt * (rate < 0 ? -std::clamp(-rate, 0.4f, 2.2f) : std::clamp(rate, 0.4f, 2.2f));
        if (heroAnimT < 0) heroAnimT += 100.0f;
        Sample(A, heroAnimT, true, cur);
    }
    // bow: blend toward the up / down aim poses by the aim angle
    if (bowOn) {
        std::vector<Transform> aim;                       // the aiming upper-body pose (neutral, tilted toward up / down)
        int neu = HeroAnimId("Pistol_Aim_Neutral");
        if (moving && neu >= 0) Sample(heroAnims[neu], 0.5f * (heroAnims[neu].frames - 1) / heroAnims[neu].fps, false, aim);
        else aim = cur;
        float ang = p.aimAng;
        int other = HeroAnimId(ang > 0 ? "Pistol_Aim_Up" : "Pistol_Aim_Down");
        if (other >= 0) {
            std::vector<Transform> o; Sample(heroAnims[other], 0.1f, false, o);
            float u = std::clamp(std::fabs(ang) / 0.9f, 0.0f, 1.0f);
            for (int b = 0; b < nb; ++b) aim[b] = HLerp(aim[b], o[b], u);
        }
        const int sp = HeroBone("spine_01");
        if (moving && sp >= 0) {                          // layer: keep the walking legs/hips, graft the aiming spine, arms and head onto them
            const Quaternion qd = QuaternionSlerp(QuaternionIdentity(), QuaternionMultiply(cur[sp].rotation, QuaternionInvert(aim[sp].rotation)), 0.35f);
            const Vector3 pa = aim[sp].translation, pl2 = cur[sp].translation;
            for (int b = 0; b < nb; ++b) {
                int x = b; bool in = false;
                while (x >= 0) { if (x == sp) { in = true; break; } x = heroParent[x]; }
                if (!in) continue;
                cur[b].translation = Vector3Add(pl2, Vector3RotateByQuaternion(Vector3Subtract(aim[b].translation, pa), qd));
                cur[b].rotation = QuaternionNormalize(QuaternionMultiply(qd, aim[b].rotation));
            }
        } else cur = aim;
    }
    // keep the clip in place: the game moves the body; animation root drift would fight it
    int pel = HeroBone("pelvis");
    if (pel >= 0) {
        Vector3 rest = heroAnims[HeroAnimId("Idle_Loop") >= 0 ? HeroAnimId("Idle_Loop") : 0].pose[pel].translation;
        Vector3 d = { cur[pel].translation.x - rest.x, 0, cur[pel].translation.z - rest.z };
        if (std::string(clip) == "Roll") d.y = 0;
        for (auto& t : cur) t.translation = Vector3Subtract(t.translation, d);
    }
    // crossfade
    hBlend = std::min(1.0f, hBlend + dt / std::max(0.01f, heroFadeT));
    float k = hBlend * hBlend * (3 - 2 * hBlend);
    hPose.resize(nb);
    for (int b = 0; b < nb; ++b) hPose[b] = HLerp(hPrevPose[b], cur[b], k);

    // ---- procedural: rotate a bone's subtree (world-space pose, so rotate positions about the bone's pivot)
    auto Subtree = [&](int root, Quaternion q) {
        if (root < 0) return;
        Vector3 piv = hPose[root].translation;
        for (int b = 0; b < nb; ++b) {
            int x = b; bool in = false;
            while (x >= 0) { if (x == root) { in = true; break; } x = heroParent[x]; }
            if (!in) continue;
            hPose[b].translation = Vector3Add(piv, Vector3RotateByQuaternion(Vector3Subtract(hPose[b].translation, piv), q));
            hPose[b].rotation = QuaternionNormalize(QuaternionMultiply(q, hPose[b].rotation));
        }
    };
    auto AimBone = [&](const char* from, const char* to, Vector3 dir, float amt) {
        int a = HeroBone(from), b = HeroBone(to);
        if (a < 0 || b < 0) return;
        Vector3 cd = Vector3Normalize(Vector3Subtract(hPose[b].translation, hPose[a].translation));
        Quaternion q = QuaternionFromVector3ToVector3(cd, Vector3Normalize(dir));
        Subtree(a, QuaternionSlerp(QuaternionIdentity(), q, amt));
    };
    auto Pos = [&](const char* n) { int b = HeroBone(n); return b >= 0 ? hPose[b].translation : Vector3{}; };
    auto TwoBone = [&](const char* up, const char* lo, const char* hd, Vector3 T, Vector3 pole) {   // analytic 2-bone IK
        Vector3 S = Pos(up);
        float L1 = Vector3Distance(S, Pos(lo)), L2 = Vector3Distance(Pos(lo), Pos(hd));
        Vector3 d3 = Vector3Subtract(T, S);
        float d = std::clamp(Vector3Length(d3), 0.01f, L1 + L2 - 0.002f);
        Vector3 dir = Vector3Normalize(d3);
        float a = (L1 * L1 + d * d - L2 * L2) / (2 * d), h = std::sqrt(std::max(0.0f, L1 * L1 - a * a));
        Vector3 pl = Vector3Normalize(Vector3Subtract(pole, Vector3Scale(dir, Vector3DotProduct(pole, dir))));
        Vector3 E = Vector3Add(Vector3Add(S, Vector3Scale(dir, a)), Vector3Scale(pl, h));
        AimBone(up, lo, Vector3Subtract(E, S), 1);
        AimBone(lo, hd, Vector3Subtract(Vector3Add(S, Vector3Scale(dir, d)), Pos(lo)), 1);
    };
    if (bowOn) {                                        // archer's stance: bow arm straight along the aim, string hand drawn back
        float ang = std::clamp(p.aimAng, -1.1f, 1.1f);
        Vector3 aim = { 0, std::sin(ang), std::cos(ang) };
        float pull = p.drawing ? std::min(1.0f, p.drawHold / BOW_DRAW) : 0.15f;
        Vector3 Sl = Pos("upperarm_l");
        float reach = Vector3Distance(Sl, Pos("lowerarm_l")) + Vector3Distance(Pos("lowerarm_l"), Pos("hand_l"));
        Vector3 grip = Vector3Add(Sl, Vector3Scale(aim, reach * 0.97f));
        TwoBone("upperarm_l", "lowerarm_l", "hand_l", grip, { 0.3f, -1, 0 });
        // the bow is placed from the aim itself (not the hand's roll) so it stays square to the arrow
        heroAimM = aim; heroPull = pull;
        heroGripM = Vector3Add(Pos("hand_l"), Vector3Scale(aim, 0.0f));
        heroNockM = Vector3Subtract(heroGripM, Vector3Scale(aim, 0.26f + 0.34f * pull));
        Vector3 handT = Vector3Subtract(heroNockM, Vector3Scale(aim, 0.05f));
        TwoBone("upperarm_r", "lowerarm_r", "hand_r", handT, { -1, 0.2f, -0.6f });
    }
    if (p.hanging) {                                    // hands grip the edge; body hangs just below/in front of it
        const float T = (float)world::TILE;
        const int row = (int)(p.hangTop / T + 0.5f);
        float gx, gz;
        if (p.hangUnder) {                               // under a platform: in front of its front edge, gripping that edge
            gx = p.box.x + p.box.w / 2;
            float front = PlatformFrontZ(g, p.hangCol, row, gx / T);
            heroHangOff = { 0, 0, front + 0.3f };
            gz = front - 0.06f;
        } else {                                         // at a ledge's side: hands on the corner
            heroHangOff = { 0, 0, 0 };
            gx = p.facing > 0 ? p.hangCol * T + 7 : (p.hangCol + 1) * T - 7;
            gz = g.lvl.At(p.hangCol, row) == world::Platform ? std::min(0.05f, PlatformFrontZ(g, p.hangCol, row, gx / T) - 0.3f) : 0.05f;
            heroHangOff = { 0, 0, std::min(0.0f, gz + 0.25f) };   // shelf tips curve away from the camera: hang beside the tip, not in mid-air
        }
        const Vector3 grip = W(gx, p.hangTop - 3, gz);          // fists close over the top of the edge
        const float reach = (Vector3Distance(Pos("upperarm_l"), Pos("lowerarm_l")) + Vector3Distance(Pos("lowerarm_l"), Pos("hand_l"))) * HERO_SCALE;
        // drop the body so the shoulders sit just under the grip (arms almost straight)
        Vector3 sh = Vector3Scale(Vector3Add(Pos("upperarm_l"), Pos("upperarm_r")), 0.5f);
        Vector3 shW = Vector3Transform(sh, HeroRoot(g));
        heroHangOff.y = std::clamp(grip.y - 0.92f * reach - shW.y, -0.6f, 0.6f);
        const Matrix inv = MatrixInvert(HeroRoot(g));
        const Vector3 side = Vector3Normalize(Vector3Subtract(Vector3Transform({ 1, 0, 0 }, HeroRoot(g)), Vector3Transform({ 0, 0, 0 }, HeroRoot(g))));   // model +X in world
        for (int s2 = 0; s2 < 2; ++s2) {
            const float k = s2 ? -1.0f : 1.0f;        // l: model +X side
            Vector3 tW = Vector3Add(grip, Vector3Scale(side, 0.13f * k));
            Vector3 tM = Vector3Transform(tW, inv);
            if (s2 == 0) TwoBone("upperarm_l", "lowerarm_l", "hand_l", tM, { 0.6f, 0, -0.4f });
            else TwoBone("upperarm_r", "lowerarm_r", "hand_r", tM, { -0.6f, 0, -0.4f });
        }
    } else heroHangOff = {};

    // ---- push the pose into every part and skin it on the CPU
    for (size_t m = 0; m < heroM.size(); ++m) {
        Model& mdl = heroM[m];
        for (int i = 0; i < mdl.boneCount; ++i) {
            int a = heroMap[m][i];
            heroModelPose[m][i] = a >= 0 ? hPose[a] : mdl.bindPose[i];
        }
        UpdateModelAnimation(mdl, heroScratch[m], 0);
    }
}

void Renderer::DrawHero(const Game& g) {
    const Player& p = g.pl;
    const bool hurt = p.hurtFlash > 0;
    const Color tint = hurt ? Color{ 255, 150, 150, 255 } : WHITE;
    const Matrix root = HeroRoot(g);
    const auto& helmet=p.gear[items::SL_HELM];
    const auto& blade=p.gear[items::SL_SWORD];
    const auto& bowItem=p.gear[items::SL_BOW];
    const int swordMesh=blade.Empty()?PM_SWORD:PM_SWORD_0+blade.ArtTier();
    const int bowMesh=bowItem.Empty()?PM_BOW:PM_BOW_0+bowItem.ArtTier();
    const float bowSize=bowItem.Empty()?1.f:.90f+.10f*bowItem.ArtTier();
    const bool wearingHelmet=!helmet.Empty() && heroHeadBone>=0;
    const auto& armor=p.gear[items::SL_ARMOR];
    const auto& boots=p.gear[items::SL_BOOTS];
    auto fit=[&](WornSurface& surface,const items::Item& item) {
        if (surface.mesh<0 || heroOutfitPart<0) return;
        bool active=!item.Empty() && wearableTextures[item.ArtTier()].id;
        if (surface.active==active) return;
        Mesh& mesh=heroM[heroOutfitPart].meshes[surface.mesh];
        UpdateMeshBuffer(mesh,1,active?surface.uv.data():mesh.texcoords,2*mesh.vertexCount*sizeof(float),0);
        surface.active=active;
    };
    fit(chestSurface,armor);
    fit(bootSurface,boots);
    bool goldShoulders=chestSurface.active && armor.ArtTier()==2 && shoulderBone[0]>=0 && shoulderBone[1]>=0;
    for (int i=0;i<(int)heroM.size();++i) {
        if (wearingHelmet && i==heroHairPart) continue;
        if (i==heroOutfitPart && (wearingHelmet || chestSurface.active || bootSurface.active)) {
            // Borrow each mesh and its material assignment from the animated outfit.
            Model part=heroM[i];
            part.meshCount=1;
            for (int j=0;j<heroM[i].meshCount;++j) {
                if ((wearingHelmet && j==heroHoodMesh) || (goldShoulders && j==rangerShoulder)) continue;
                part.meshes=heroM[i].meshes+j;
                part.meshMaterial=heroM[i].meshMaterial+j;
                auto& tex=part.materials[*part.meshMaterial].maps[MATERIAL_MAP_DIFFUSE].texture;
                Texture2D original=tex;
                if (j==chestSurface.mesh && chestSurface.active) tex=wearableTextures[armor.ArtTier()];
                if (j==bootSurface.mesh && bootSurface.active) tex=wearableTextures[boots.ArtTier()];
                Part(part,root,tint);
                tex=original;
            }
        } else Part(heroM[i],root,tint);
    }
    if (goldShoulders) for (int side=0;side<2;++side)
        Part(pm[PM_GOLD_SHOULDER],Mul(shoulderBind[side],Mul(HMat(hPose[shoulderBone[side]]),root)),tint);
    if (wearingHelmet)
        Part(pm[PM_HELM_0+helmet.ArtTier()],Mul(helmetBind,Mul(HMat(hPose[heroHeadBone]),root)),tint);

    // ---- weapons, attached to the hand bones (old procedural meshes; model space is ~1/HERO_SCALE larger)
    auto BoneW = [&](const char* n) { int b = HeroBone(n); return b >= 0 ? MatrixMultiply(HMat(hPose[b]), root) : root; };
    const float ws = 1.0f / HERO_SCALE * 0.62f;
    const bool attacking = p.attackT > 0;
    const bool bowOn = !attacking && (p.drawing || p.bowAnim > 0);
    Matrix handR = BoneW("hand_r"), handL = BoneW("hand_l");
    Matrix sword;
    if (bowOn || p.hanging || p.pullT > 0) sword = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(ws, ws, ws), MatrixRotateZ(-150 * DEG2RAD)), MatrixTranslate(0.17f, 0.02f, -0.1f)), BoneW("pelvis"));
    else sword = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(ws, ws, ws), MatrixRotateX(-90 * DEG2RAD)), MatrixTranslate(0.0f, 0.09f, 0.02f)), handR);
    const bool flame = p.swordTier > 0;
    Part(pm[swordMesh], sword, flame ? Mix(tint, Color{ 255, 150, 70, 255 }, 0.55f) : tint, shadowPass ? 0 : attacking && !hurt ? 1.15f : flame ? 0.55f : 0);
    const float tipY=blade.Empty()?-.83f:-.72f-.10f*blade.ArtTier();
    if (flame && !shadowPass) {                                       // Golemheart Blade: flames licking along the blade
        const Vector3 h0 = Vector3Transform({ 0, -.17f, 0 }, sword), t0 = Vector3Transform({ 0, tipY, 0 }, sword);
        const int n = 1 + (int)(frameDt * (attacking ? 90 : 40));
        for (int i = 0; i < n; ++i)
            SpawnFlame(Vector3Lerp(h0, t0, FR(0.0f, 1.0f)), { FR(-0.15f, 0.15f), FR(0.5f, 1.1f), FR(-0.1f, 0.1f) }, FR(0.16f, 0.3f), FR(0.12f, 0.2f), 0);
        if (FR(0, 1) < frameDt * 10) SpawnFlame(t0, { FR(-0.3f, 0.3f), FR(0.6f, 1.2f), 0 }, FR(0.4f, 0.7f), FR(0.03f, 0.05f), 3, { 255, 190, 80, 255 });
        glows.push_back({ Vector3Lerp(h0, t0, 0.6f), 0.55f, { 255, 120, 40, 50 } });
    }

    // sword trail (FX pass): a fading ribbon through the last blade positions
    if (!shadowPass) {
        Vector3 hilt = Vector3Transform({ 0, -.15f, 0 }, sword), tip = Vector3Transform({ 0, tipY, 0 }, sword);
        if (!attacking) heroTrail.clear();
        else {
            heroTrail.push_back({ hilt, tip });
            if (heroTrail.size() > 7) heroTrail.erase(heroTrail.begin());
            for (size_t i = 1; i < heroTrail.size(); ++i) {
                unsigned char al = (unsigned char)(150 * i / heroTrail.size());
                Color c = flame ? Color{ 255, 150, 60, al } : Color{ 170, 210, 255, al };
                const auto& A = heroTrail[i - 1]; const auto& B = heroTrail[i];
                trails.push_back({ A.first, A.second, B.second, c }); trails.push_back({ A.first, B.second, A.second, c });
                trails.push_back({ A.first, B.second, B.first, c }); trails.push_back({ A.first, B.first, B.second, c });
            }
        }
    }

    if (!bowOn && !bowItem.Empty() && heroSpineBone>=0) {
        const float size=ws*1.45f*bowSize;
        Matrix back=Mul(MatrixScale(size,size,size),Mul(bowBackBind,Mul(HMat(hPose[heroSpineBone]),root)));
        Part(pm[bowMesh],back,tint);
        Part(cube,Mul(Mul(MatrixScale(.006f,.84f,.006f),Tz(-.09f,0,0)),back),tint);
    }

    // ---- bow in the left hand, string to the right hand while drawing
    if (bowOn) {
        const float bt = BOW_ANIM - p.bowAnim;
        float pull = p.drawing ? std::min(1.0f, p.drawHold / BOW_DRAW) : 0;
        const float bs = ws * 1.45f * bowSize;
        const Vector3 X = heroAimM, Y = { 0, heroAimM.z, -heroAimM.y }, Z = Vector3CrossProduct(X, Y);
        const Matrix basis = { X.x, Y.x, Z.x, heroGripM.x,  X.y, Y.y, Z.y, heroGripM.y,  X.z, Y.z, Z.z, heroGripM.z,  0, 0, 0, 1 };
        Matrix bm = MatrixMultiply(MatrixMultiply(MatrixScale(bs * (1 + 0.6f * pull), bs, bs), basis), root);
        Part(pm[bowMesh], bm, tint);
        Vector3 tipA = Vector3Transform({ -0.09f, 0.42f, 0 }, bm), tipB = Vector3Transform({ -0.09f, -0.42f, 0 }, bm);
        Vector3 hand = Vector3Transform(heroNockM, root);
        Vector3 mid = Vector3Lerp(tipA, tipB, 0.5f);
        if (p.drawing) mid = hand;
        else if (bt >= BOW_DRAW) {
            float rt = bt - BOW_DRAW;
            Vector3 fwd = Vector3Normalize(Vector3Subtract(Vector3Transform({ 1, 0, 0 }, bm), Vector3Transform({ 0, 0, 0 }, bm)));
            mid = Vector3Add(mid, Vector3Scale(fwd, std::sin(rt * 95) * 0.035f * std::exp(-rt * 14)));
        }
        auto Seg = [&](Vector3 a, Vector3 b2, float th, Color c) {
            Vector3 d = Vector3Subtract(b2, a);
            float len = Vector3Length(d);
            if (len < 1e-4f) return;
            Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 1, 0, 0 }, Vector3Scale(d, 1 / len)));
            Part(cube, MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(len, th, th), MatrixTranslate(len / 2, 0, 0)), rot), MatrixTranslate(a.x, a.y, a.z)), c);
        };
        Seg(tipA, mid, 0.006f, { 232, 228, 214, 255 });
        Seg(tipB, mid, 0.006f, { 232, 228, 214, 255 });
        if (p.drawing) {                                // nocked arrow from the string hand through the grip
            Vector3 gripW = Vector3Transform({ 0, 0, 0 }, bm);
            Vector3 dir = Vector3Normalize(Vector3Subtract(gripW, hand));
            Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 1, 0, 0 }, dir));
            Part(pm[PM_ARROW], MatrixMultiply(rot, MatrixTranslate(hand.x, hand.y, hand.z)), tint);
        }
    }
}
