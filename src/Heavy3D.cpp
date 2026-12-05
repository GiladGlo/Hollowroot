// Hollowroot - Ruins Deep heavies, posed procedurally from their AI state (like the Crystal Golem):
// the Ruin Sentinel (a carved stone guardian with a great maul, glowing runes) and the Barrow Troll (hunched, club).
#include "R3DInternal.h"
#include "SentinelMaulGround.h"

// a box from a to b (local space), width w / depth d, through `root`
static Matrix SegM(Vector3 a, Vector3 b, float w, float d, const Matrix& root) {
    const Vector3 dv = Vector3Subtract(b, a);
    const float len = std::max(0.001f, Vector3Length(dv));
    const Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Scale(dv, 1.0f / len)));
    const Vector3 c = Vector3Lerp(a, b, 0.5f);
    return MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(w, len, d), rot), MatrixTranslate(c.x, c.y, c.z)), root);
}
static Matrix BoxL(Vector3 c, Vector3 s, Vector3 rot, const Matrix& root) {
    return MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(s.x, s.y, s.z), MatrixRotateXYZ(rot)), MatrixTranslate(c.x, c.y, c.z)), root);
}
static void HeavySurface(Shader lit, bool shadow, int detailLoc, int glossLoc, int fillLoc, float detail, float gloss, float fill) {
    if(shadow) return;
    SetShaderValue(lit,detailLoc,&detail,SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit,glossLoc,&gloss,SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit,fillLoc,&fill,SHADER_UNIFORM_FLOAT);
}
static Vector3 Dir(float deg) { return { std::cos(deg * DEG2RAD), std::sin(deg * DEG2RAD), 0 }; }

void Renderer::DrawSentinel(const Game& g, const Enemy& e) {
    HeavySurface(lit,shadowPass,locSurfaceDetail,locSurfaceGloss,locEnemyFill,3,0.22f,0.06f);
    static const Color stone[3] = { { 168, 156, 132, 255 }, { 150, 112, 72, 255 }, { 104, 110, 128, 255 } };
    static const Color rune[3] = { { 255, 170, 70, 255 }, { 255, 120, 50, 255 }, { 140, 200, 255, 255 } };
    const int form = std::clamp(e.form, 0, 2);
    Model& armour=ruinsEnemyMesh[form==1?8:0];
    const Color base = e.hurtT > 0 ? Color{ 235, 200, 185, 255 } : e.freezeT > 0 ? Color{ 160, 196, 214, 255 } : stone[form];
    const Color dark = Shade(base, 0.72f), light = Shade(base, 1.12f), rc = rune[form];
    const float rage = e.hp < e.maxHp * 0.4f ? 1.0f : 0.0f, glowK = 0.7f + 0.6f * rage + 0.2f * std::sin(g.time * 4 + e.uid);
    const float sc = e.scale;
    const Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    sentinel_pose::TurnState rest;rest.Update(e.facing,0);
    auto turning=guardianTurns.find(e.uid);
    const auto& turn=turning==guardianTurns.end()?rest:turning->second;
    const float yaw=turn.hips;
    const Matrix root = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, sc), MatrixRotateY(yaw)), MatrixTranslate(feet.x, feet.y, feet.z));
    const Matrix torsoRoot=MatrixMultiply(MatrixRotateY(turn.chest-yaw),root);
    auto U = [&](float dur) { float u=std::clamp(1.0f-e.aiT/dur,0.0f,1.0f); return u*u*(3-2*u); };
    // ---- pose: where the hands grip the maul, and the maul's angle in the facing plane (0 = forward, 90 = up)
    const float walk = (std::fabs(e.vel.x)>4?1.0f:0.0f)*(1-0.85f*turn.weight), ph = e.box.x * 0.05f;
    Vector3 hands = { 0.48f, 1.35f, 0 }; float ang = -62, lean = 0.06f, crouch = 0;
    const float r = rage > 0 ? 1.25f : 1.0f;
    if (e.ai == Enemy::Windup && e.bstate == 1) { float u = U(0.95f / r); hands = { 0.48f - 0.45f * u, 1.35f + 1.35f * u, 0 }; ang = -62 + 190 * u; lean = 0.06f - 0.16f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 1) { hands = { 0.75f, 1.05f, 0 }; ang = -38; lean = 0.32f; crouch = 0.22f; }
    else if (e.ai == Enemy::Windup && e.bstate == 2) { float u = U(0.55f / r); hands = { 0.48f - 0.55f * u, 1.35f + 0.25f * u, 0.1f * u }; ang = -62 + 232 * u; lean = 0.06f - 0.1f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 2) { hands = { 0.7f, 1.45f, -0.1f }; ang = 5; lean = 0.22f; }
    else if (e.ai == Enemy::Windup && e.bstate == 5) { crouch = 0.25f; lean = 0.2f; }                                      // about to hop a step
    else if (e.ai == Enemy::Windup && e.bstate == 6) { float u = U(1.0f); crouch = 0.35f * u; hands = { 0.3f - 0.4f * u, 1.3f + 1.0f * u, 0 }; ang = -62 + 175 * u; lean = 0.25f * u; }   // gathering for the leap
    else if (e.ai == Enemy::Lunge && e.bstate == 6) { hands = { -0.1f, 2.65f, 0 }; ang = e.vel.y < 0 ? 115.0f : 40.0f; lean = -0.1f; }   // airborne, maul overhead
    else if (e.ai == Enemy::Lunge && e.bstate == 5) { hands = { 0.4f, 1.5f, 0 }; ang = -30; lean = 0.15f; }
    else if (e.ai == Enemy::Windup && e.bstate == 7) { float u = U(0.9f); hands = { 0.1f, 1.2f + 1.5f * u, 0 }; ang = 160; crouch = 0.3f * (1 - u); }   // tearing up a block
    crouch+=0.055f*turn.weight;lean+=0.035f*turn.weight;hands.y+=0.04f*turn.weight;
    const float bob = walk * 0.05f * std::fabs(std::sin(ph));
    const Matrix body = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -1.2f, 0), MatrixRotateZ(-lean)), MatrixTranslate(0, 1.2f - crouch + bob, 0));
    auto B = [&](Vector3 v) { return Vector3Transform(v, body); };
    // ---- legs: blocky greaves, knee plates, broad sabatons
    for (int sd : { -1, 1 }) {
        const int leg=sd<0?0:1;
        const float swing=walk*0.28f*std::sin(ph+(sd>0?0:PI));
        const float lift=walk*0.12f*std::max(0.0f,std::cos(ph+(sd>0?0:PI)))+turn.lift[leg];
        const float footTwist=turn.foot[leg]-yaw;
        const Matrix footRotation=MatrixRotateY(footTwist);
        const Vector3 hip={-0.02f,1.12f-crouch,sd*0.3f};
        Vector3 foot=Vector3Transform({swing,0.14f+lift,sd*0.33f},footRotation);
        Vector3 knee={0.12f+swing*0.5f,0.62f-crouch*0.5f+lift,sd*0.32f};
        knee.x+=(foot.x-swing)*0.45f;knee.z+=(foot.z-sd*0.33f)*0.45f;
        const Vector3 toe=Vector3Transform({0.12f,0,0},footRotation);
        Part(armour, SegM(hip, knee, 0.36f, 0.4f, root), dark);
        Part(armour, SegM(knee, foot, 0.32f, 0.36f, root), base);
        Part(armour, BoxL(knee, { 0.3f, 0.26f, 0.34f }, { 0, 0, -0.3f }, root), light);
        Part(armour, BoxL({ foot.x + toe.x, 0.1f + lift, foot.z + toe.z }, { 0.62f, 0.2f, 0.42f }, { 0, footTwist, 0 }, root), dark);
    }
    // ---- torso: hips, belted waist, breastplate with runes, pauldrons
    Part(armour, BoxL(B({ 0, 1.2f, 0 }), { 0.6f, 0.34f, 0.78f }, { 0, 0, -lean }, root), dark);
    Part(armour, BoxL(B({ 0.02f, 1.48f, 0 }), { 0.52f, 0.3f, 0.66f }, { 0, 0, -lean }, torsoRoot), base);
    Part(armour, BoxL(B({ 0.04f, 1.95f, 0 }), { 0.78f, 0.82f, 0.96f }, { 0, 0, -lean }, torsoRoot), base);
    Part(armour, BoxL(B({ 0.26f, 1.95f, 0 }), { 0.34f, 0.7f, 0.8f }, { 0, 0, -lean }, torsoRoot), light);
    for (int k = 0; k < 3; ++k)                                       // runes cut into the chest
        Part(cube, BoxL(B({ 0.44f, 1.72f + 0.18f * k, (k - 1) * 0.12f }), { 0.03f, 0.12f, 0.05f }, { 0, 0, -lean + 0.4f * (k - 1) }, torsoRoot), rc, glowK * 1.2f);
    for (int sd : { -1, 1 }) {
        const bool fractured=form==2&&sd==1;
        Part(armour, BoxL(B({ -0.02f, 2.32f, sd * 0.58f }), { fractured?0.39f:0.6f, fractured?0.29f:0.42f, 0.5f }, { sd * 0.25f, 0, -lean - (fractured?0.37f:0.15f) }, torsoRoot), light);
        if(fractured) {
            Part(guardianStone,BoxL(B({0.02f,2.26f,0.58f}),{0.35f,0.34f,0.34f},{},torsoRoot),dark);
            for(int k=0;k<3;++k)Part(cube,BoxL(B({0.22f-k*0.026f,2.23f+k*0.08f,0.63f}),{0.014f,0.08f,0.12f},{0,0,-0.3f},torsoRoot),rc,0.8f);
        }
    }
    // ---- helm with a glowing visor slit and a crest
    const Vector3 head = B({ 0.08f, 2.62f, 0 });
    Matrix headRoot=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(-head.x,-head.y,-head.z),MatrixRotateY(turn.head-turn.chest)),MatrixTranslate(head.x,head.y,head.z)),torsoRoot);
    Part(ruinsEnemyMesh[6], BoxL(head, { 0.44f, 0.5f, 0.42f }, { 0, 0, -lean }, headRoot), base);
    Part(cube, BoxL(Vector3Add(head, { 0.225f, 0.02f, 0 }), { 0.02f, 0.06f, 0.3f }, { 0, 0, -lean }, headRoot), rc, glowK * 1.6f);
    Part(armour, BoxL(Vector3Add(head, { -0.02f, 0.3f, 0 }), { 0.5f, 0.12f, 0.08f }, { 0, 0, -lean }, headRoot), dark);
    // Recessed sockets, a carved nose, cheek plates and jaw make this a ruined statue's face.
    for(int side : {-1,1}) {
        float z=side*0.135f;
        Part(armour,BoxL(Vector3Add(head,{0.20f,0.10f,z}),{0.12f,0.08f,0.15f},{0,0,-0.12f},headRoot),dark);
        Part(armour,BoxL(Vector3Add(head,{0.21f,-0.13f,z}),{0.13f,0.16f,0.12f},{side*0.18f,0,0.12f},headRoot),light);
        Part(armour,BoxL(B({0.33f,1.94f,side*0.36f}),{0.20f,0.61f,0.09f},{0,0,-lean},torsoRoot),dark);
        // Riveted bronze edging and articulated waist lames.
        for(int k=0;k<4;++k) Part(armour,BoxL(B({0.12f,1.30f-k*0.065f,side*0.40f}),{0.48f,0.10f,0.15f},{side*0.10f,0,-lean},torsoRoot),Shade(base,0.82f));
        for(int k=0;k<3;++k) Part(sphere,BoxL(B({0.39f,1.72f+k*0.21f,side*0.37f}),{0.045f,0.045f,0.045f},{},torsoRoot),{126,102,64,255});
    }
    Part(armour,BoxL(Vector3Add(head,{0.27f,-0.015f,0}),{0.18f,0.22f,0.105f},{0,0,-0.12f},headRoot),light);
    Part(armour,BoxL(Vector3Add(head,{0.20f,-0.23f,0}),{0.18f,0.10f,0.29f},{},headRoot),dark);
    // Real fracture paths across the breastplate, with only a thin glow in the storm form.
    const Vector3 cracks[6]={{0.454f,2.30f,-0.24f},{0.466f,2.18f,-0.17f},{0.470f,2.03f,-0.21f},{0.468f,1.91f,-0.07f},{0.450f,1.77f,-0.11f},{0.435f,1.66f,0.02f}};
    for(int k=0;k<5;++k) {
        Vector3 a=B(cracks[k]),b=B(cracks[k+1]);
        Part(cube,SegM(a,b,0.012f,form==2?0.018f:0.009f,torsoRoot),form==2?rc:Shade(dark,0.46f),form==2?glowK*0.65f:0);
    }
    // ---- arms to the maul
    Vector3 hw = B(hands);
    auto SurfaceAt=[&](int col) {
        if(col<0||col>=g.lvl.w)return -10000.0f;
        float bridge=BridgeSurfaceAt(col+0.5f,feet.y);if(bridge>-9999)return bridge;
        float surface=g.lvl.surf[col]>=0?(float)(g.lvl.h-g.lvl.surf[col]):-10000.0f;
        // Include the landing the Sentinel is standing on, without treating overhead one-way
        // platforms as ground or borrowing the height of a neighbouring bank across a chasm.
        for(int row=0;row<g.lvl.h;++row)if(g.lvl.At(col,row)==world::Platform) {
            float y=(float)(g.lvl.h-row);
            if(y<=feet.y+0.08f*sc)surface=std::max(surface,y);
        }
        return surface;
    };
    const bool impact=e.ai==Enemy::Recover&&(e.bstate==1||e.bstate==6);
    // Paving rises slightly above collision height. Carry clear of it; stop impact poses at its surface.
    hw.y+=sentinel_pose::GroundLift(hw,ang,torsoRoot,sc,impact?0.07f:0.12f,SurfaceAt);
    for (int sd : { -1, 1 }) {
        const Vector3 sh = B({ 0.0f, 2.2f, sd * 0.56f }), hd = { hw.x, hw.y, hw.z + sd * 0.12f };
        const Vector3 el = { (sh.x + hd.x) * 0.5f - 0.15f, (sh.y + hd.y) * 0.5f - 0.1f, sd * 0.5f };
        Part(armour, SegM(sh, el, 0.24f, 0.26f, torsoRoot), base);
        Part(armour, SegM(el, hd, 0.22f, 0.24f, torsoRoot), dark);
        Part(armour, BoxL(hd, { 0.23f, 0.22f, 0.23f }, { 0, 0, 0 }, torsoRoot), light);
        for(int finger=0;finger<4;++finger) {
            Vector3 knuckle={hd.x+0.10f,hd.y+0.065f-finger*0.046f,hd.z};
            Part(armour,BoxL(knuckle,{0.13f,0.037f,0.25f},{0,0,-0.12f},torsoRoot),dark);
        }
    }
    // ---- the maul: a long haft, a great stone head bound with bronze
    const Vector3 d = Dir(ang), tail = Vector3Subtract(hw, Vector3Scale(d, 0.45f)), headP = Vector3Add(hw, Vector3Scale(d, 1.35f));
    Part(ruinsEnemyMesh[4], SegM(tail, headP, 0.15f, 0.15f, torsoRoot), { 157, 133, 101, 255 });
    const float a = ang * DEG2RAD;
    Part(armour, BoxL(headP, { 0.42f, 0.62f, 0.42f }, { 0, 0, a }, torsoRoot), light);
    Part(ruinsEnemyMesh[8], BoxL(headP, { 0.46f, 0.12f, 0.46f }, { 0, 0, a }, torsoRoot), { 170, 120, 60, 255 });
    if (e.ai == Enemy::Windup && e.bstate == 7)                      // the block of stone it is about to throw
        Part(armour, BoxL(B({ hands.x + 0.1f, hands.y + 0.35f, 0 }), { 0.7f, 0.5f, 0.55f }, { 0.2f, 0.3f, 0.1f }, torsoRoot), { 150, 140, 122, 255 });
    if (!shadowPass && rage > 0) glows.push_back({ Vector3Transform(B({ 0.3f, 1.9f, 0 }), torsoRoot), 0.7f * sc, { rc.r, rc.g, rc.b, 40 } });
    HeavySurface(lit,shadowPass,locSurfaceDetail,locSurfaceGloss,locEnemyFill,0,0,0);
}

void Renderer::DrawTroll(const Game& g, const Enemy& e) {
    HeavySurface(lit,shadowPass,locSurfaceDetail,locSurfaceGloss,locEnemyFill,3,0.10f,0.40f);
    static const Color skin[3] = { { 118, 128, 100, 255 }, { 96, 108, 96, 255 }, { 112, 98, 92, 255 } };
    const int form = std::clamp(e.form, 0, 2);
    const Color hide = e.hurtT > 0 ? Color{ 230, 190, 170, 255 } : e.freezeT > 0 ? Color{ 160, 196, 214, 255 } : skin[form];
    const Color dark = Shade(hide, 0.72f), belly = Mix(hide, { 170, 160, 130, 255 }, 0.35f), wood = { 96, 70, 46, 255 };
    const float sc = e.scale;
    const Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    const float yaw = e.facing > 0 ? -0.35f : PI + 0.35f;
    const Matrix root = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, sc), MatrixRotateY(yaw)), MatrixTranslate(feet.x, feet.y, feet.z));
    auto U = [&](float dur) { float u=std::clamp(1.0f-e.aiT/dur,0.0f,1.0f); return u*u*(3-2*u); };
    const float walk = std::fabs(e.vel.x) > 4 ? 1.0f : 0.0f, ph = e.box.x * (e.ai == Enemy::Lunge ? 0.09f : 0.06f);
    float lean = 0.45f, clubA = -70, lArm = -60, crouch = 0, headDown = 0;
    bool rockInHand = false;
    if (e.ai == Enemy::Windup && e.bstate == 1) { float u = U(0.75f); lean = 0.45f + 0.35f * u; crouch = 0.15f * u; headDown = 0.2f * u; clubA = -110; lArm = -120; }   // head down, about to charge
    else if (e.ai == Enemy::Lunge && e.bstate == 1) { lean = 0.85f; crouch = 0.1f; headDown = 0.25f; clubA = -150; lArm = -140; }
    else if (e.ai == Enemy::Windup && e.bstate == 4) { float u = U(0.6f); clubA = -70 + 215 * u; lean = 0.45f - 0.3f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 4) { clubA = -20; lean = 0.7f; crouch = 0.2f; }
    else if (e.ai == Enemy::Windup && e.bstate == 3) { float u = U(0.75f); lArm = -60 + 230 * u; lean = 0.45f - 0.25f * u; rockInHand = true; }
    else if (e.ai == Enemy::Recover && e.bstate == 3) { lArm = 10; lean = 0.6f; }
    else if (e.ai == Enemy::Windup && (e.bstate == 5 || e.bstate == 6)) { float u = e.bstate == 6 ? U(1.0f) : 1.0f; crouch = 0.3f * u; lean = 0.6f; clubA = -70 + 170 * u; lArm = -60 + 120 * u; }
    else if (e.ai == Enemy::Lunge && (e.bstate == 5 || e.bstate == 6)) { clubA = 120; lArm = 80; lean = 0.2f; }
    else if (e.ai == Enemy::Recover) { lean = 0.6f; crouch = 0.12f; }
    const float bob = walk * 0.07f * std::fabs(std::sin(ph));
    const Matrix body = MatrixMultiply(MatrixMultiply(MatrixTranslate(-0.1f, -0.95f, 0), MatrixRotateZ(-lean)), MatrixTranslate(-0.1f, 0.95f - crouch + bob, 0));
    auto B = [&](Vector3 v) { return Vector3Transform(v, body); };
    // ---- short thick legs
    for (int sd : { -1, 1 }) {
        const float swing = walk * 0.3f * std::sin(ph + (sd > 0 ? 0 : PI)), lift = walk * 0.1f * std::max(0.0f, std::cos(ph + (sd > 0 ? 0 : PI)));
        const Vector3 hip = { -0.1f, 0.95f - crouch, sd * 0.36f }, knee = { 0.18f + swing * 0.4f, 0.5f - crouch * 0.5f + lift, sd * 0.4f }, foot = { swing, 0.12f + lift, sd * 0.42f };
        if(world::Ruins(g.depth))DrawTrollLimb(sd>0?0:1,Vector3Add(hip,{0,0.28f,-sd*0.07f}),knee,foot,0.31f,0.235f,0.19f,root,hide);
        else {
            Part(ruinsEnemyMesh[2], SegM(hip, knee, 0.56f, 0.58f, root), hide);
            Part(ruinsEnemyMesh[2], SegM(knee, foot, 0.46f, 0.48f, root), hide);
        }
        Part(ruinsEnemyMesh[3], BoxL({ foot.x + 0.12f, 0.09f + lift, foot.z }, { 0.5f, 0.2f, 0.38f }, { 0, 0, 0 }, root), dark);
    }
    // Kneecaps and flattened toe pads close the silhouette at every leg joint.
    for(int sd:{-1,1}) {
        const float stride=walk*0.30f*std::sin(ph+(sd>0?0:PI));
        const float lift=walk*0.10f*std::max(0.0f,std::cos(ph+(sd>0?0:PI)));
        if(!world::Ruins(g.depth))Part(ruinsEnemyMesh[3],BoxL({0.18f+stride*0.4f,0.5f-crouch*0.5f+lift,sd*0.4f},{0.39f,0.34f,0.40f},{},root),hide);
        for(int k=0;k<3;++k) {
            Vector3 p={stride+0.31f,0.08f+lift,sd*0.42f+(k-1)*0.095f};
            Part(ruinsEnemyMesh[3],BoxL(p,{0.20f,0.13f,0.11f},{},root),hide);
            Part(ruinsEnemyMesh[5],BoxL(Vector3Add(p,{0.09f,0.02f,0}),{0.07f,0.10f,0.07f},{0,0,-PI/2},root),{77,70,48,255});
        }
    }
    // A single continuous torso carries the pelvis, belly, ribs, broad back and neck.
    const float breath=1+0.012f*std::sin(g.time*1.7f+e.uid);
    Part(ruinsEnemyMesh[1],BoxL(B({-0.08f,1.59f,0}),{1.48f*breath,1.56f,1.36f},{0,0,-lean*0.12f},root),hide);
    Part(ruinsEnemyMesh[2],SegM(B({0.15f,1.90f,0}),B({0.55f,2.05f,0}),0.55f,0.65f,root),hide);
    // Ragged hide apron, belt and small bone fasteners.
    for(int side:{-1,1}) for(int k=0;k<5;++k) {
        float z=(k-2)*0.18f;
        Part(ruinsEnemyMesh[0],BoxL(B({side*0.30f,0.98f-0.035f*(k%2),z}),{0.10f,0.45f+0.09f*H(e.uid,k),0.20f},{0,0,side*0.08f},root),{83,65,44,255});
    }
    for(int k=0;k<6;++k) {
        float z=(k-2.5f)*0.17f;
        Part(ruinsEnemyMesh[0],BoxL(B({0.38f,1.15f,z}),{0.07f,0.11f,0.13f},{},root),{102,82,52,255});
    }
    // Uneven skin nodules and healed scars follow the broad shoulder/back surface.
    for(int k=0;k<11;++k) {
        float z=(H(e.uid,k,91)-0.5f)*0.90f,y=1.70f+H(e.uid,k,92)*0.38f;
        Part(ruinsEnemyMesh[3],BoxL(B({-0.65f,y,z}),{0.07f,0.09f,0.10f},{0,0,0.4f},root),Shade(hide,0.83f));
    }
    // ---- the head, thrust forward: brow, jaw, tusks, little burning eyes, ears
    const Vector3 hd = B({ 0.62f, 2.02f - headDown, 0 });
    Part(ruinsEnemyMesh[3], BoxL(hd, { 0.63f, 0.59f, 0.62f }, { 0, 0, -0.2f }, root), hide);
    Part(ruinsEnemyMesh[3], BoxL(Vector3Add(hd, { 0.17f, 0.14f, 0 }), { 0.48f, 0.17f, 0.58f }, { 0, 0, -0.3f }, root), dark);
    Part(ruinsEnemyMesh[3], BoxL(Vector3Add(hd, { 0.19f, -0.16f, 0 }), { 0.46f, 0.29f, 0.52f }, { 0, 0, 0.15f }, root), belly);
    Part(ruinsEnemyMesh[3], BoxL(Vector3Add(hd, { 0.34f, 0.0f, 0 }), { 0.16f, 0.14f, 0.14f }, { 0, 0, 0 }, root), dark);   // nose
    for (int sd : { -1, 1 }) {
        Part(ruinsEnemyMesh[2], SegM(Vector3Add(hd, { -0.05f, 0.08f, sd * 0.22f }), Vector3Add(hd, { -0.15f, 0.2f, sd * 0.45f }), 0.12f, 0.06f, root), dark);   // ears
    }
    for(int sd:{-1,1}) {
        float side=(float)sd;
        // Shadowed eye socket, amber iris and black pupil, no glowing eyeball.
        Vector3 eye=Vector3Add(hd,{0.28f,0.08f,side*0.22f});
        Part(ruinsEnemyMesh[3],BoxL(eye,{0.13f,0.09f,0.12f},{},root),Shade(hide,0.45f));
        Part(sphere,BoxL(Vector3Add(eye,{0.045f,0,side*0.01f}),{0.047f,0.038f,0.045f},{},root),{153,122,59,255});
        Part(sphere,BoxL(Vector3Add(eye,{0.060f,0,side*0.015f}),{0.014f,0.026f,0.027f},{},root),{14,17,12,255});
        Part(ruinsEnemyMesh[5],BoxL(Vector3Add(hd,{0.33f,-0.13f,side*0.17f}),{0.075f,0.32f,0.085f},{0,0,-0.25f},root),{204,188,145,255});
        Part(sphere,BoxL(Vector3Add(hd,{0.415f,-0.025f,side*0.046f}),{0.015f,0.025f,0.035f},{},root),{39,38,28,255});
        // Upper lip / cheek folds and a dark mouth crease.
        Part(ruinsEnemyMesh[2],SegM(Vector3Add(hd,{0.35f,-0.08f,side*0.05f}),Vector3Add(hd,{0.23f,-0.13f,side*0.23f}),0.025f,0.03f,root),Shade(hide,0.67f));
    }
    // ---- arms: the right swings the club, the left grabs / throws rubble
    const Vector3 shR = B({ 0.15f, 1.95f, 0.62f }), shL = B({ 0.15f, 1.95f, -0.62f });
    auto Arm = [&](Vector3 sh, float angDeg, float side) {
        const Vector3 dir = Dir(angDeg);
        const Vector3 el = Vector3Add(sh, { dir.x * 0.6f, dir.y * 0.6f, side * 0.08f }), hand = Vector3Add(el, { dir.x * 0.6f, dir.y * 0.6f, 0 });
        if(world::Ruins(g.depth)) {
            Vector3 socket=Vector3Subtract(sh,Vector3Scale(Vector3Normalize(Vector3Subtract(el,sh)),0.16f));socket.z-=side*0.23f;
            DrawTrollLimb(side>0?2:3,socket,el,hand,0.32f,0.21f,0.15f,root,hide);
        } else {
            Part(ruinsEnemyMesh[2], SegM(sh, el, 0.50f, 0.50f, root), hide);
            Part(ruinsEnemyMesh[2], SegM(el, hand, 0.40f, 0.40f, root), hide);
            Part(ruinsEnemyMesh[3],BoxL(el,{0.34f,0.34f,0.34f},{},root),hide);
        }
        Part(ruinsEnemyMesh[3],BoxL(hand,{0.36f,0.30f,0.36f},{},root),hide);
        for(int k=0;k<4;++k) {
            Vector3 a=Vector3Add(hand,{0.09f,0.055f-k*0.047f,side*0.06f});
            Vector3 b=Vector3Add(a,{0.11f,-0.05f,0});
            Part(ruinsEnemyMesh[2],SegM(a,b,0.065f,0.07f,root),hide);
            Part(ruinsEnemyMesh[5],BoxL(b,{0.055f,0.075f,0.045f},{0,0,-1.0f},root),{71,65,43,255});
        }
        return hand;
    };
    const float sw = walk * 14 * std::sin(ph);
    const Vector3 handR = Arm(shR, clubA + sw, 1), handL = Arm(shL, lArm - sw, -1);
    const Vector3 cd = Dir(clubA + sw + 25), clubEnd = Vector3Add(handR, Vector3Scale(cd, 1.25f));
    Part(ruinsEnemyMesh[4], SegM(handR, clubEnd, 0.28f, 0.28f, root), {139,117,86,255});
    Part(ruinsEnemyMesh[4], BoxL(clubEnd, { 0.54f, 0.72f, 0.48f }, { 0, 0, (clubA + 25) * DEG2RAD }, root), wood);
    for (int k = 0; k < 3; ++k) Part(sphere, BoxL(Vector3Add(clubEnd, { 0.15f * std::cos(k * 2.1f), 0.12f * (k - 1), 0.15f * std::sin(k * 2.1f) }), { 0.12f, 0.12f, 0.12f }, { 0, 0, 0 }, root), Shade(wood, 0.8f));
    if (rockInHand) Part(sphere, BoxL(Vector3Add(handL, { 0, 0.2f, 0 }), { 0.55f, 0.45f, 0.5f }, { 0.4f, 0.3f, 0 }, root), { 126, 120, 110, 255 });
    if (!shadowPass && e.bt <= 0 && e.hp < e.maxHp)                 // regenerating: a sickly green shimmer
        glows.push_back({ Vector3Transform(B({ 0, 1.5f, 0 }), root), 1.1f * sc, { 120, 230, 110, (unsigned char)(24 + 14 * std::sin(g.time * 6)) } });
    HeavySurface(lit,shadowPass,locSurfaceDetail,locSurfaceGloss,locEnemyFill,0,0,0);
}
