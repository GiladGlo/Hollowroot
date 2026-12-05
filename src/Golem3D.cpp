#include "R3DInternal.h"

void Renderer::DrawGolem(const Game& g, const Enemy& e) {
    static const Color stone[3] = { { 157, 149, 135, 255 }, { 148, 145, 161, 255 }, { 168, 144, 128, 255 } };
    static const Color crystal[3] = { { 65, 208, 220, 255 }, { 156, 122, 236, 255 }, { 232, 118, 152, 255 } };
    const int form = std::clamp(e.form, 0, 2);
    const bool asleep = e.home == 0, exposed = e.bt > 0;
    const Color rock = e.hurtT > 0 ? Color{ 225, 180, 165, 255 } :
                       e.freezeT > 0 ? Color{ 157, 193, 207, 255 } : stone[form];
    const Color dark = Shade(rock, 0.70f), edge = Shade(rock, 1.10f), crys = crystal[form];
    const float sc = e.scale * 0.95f;
    const Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    const float yaw = e.facing > 0 ? -0.3f : PI + 0.3f;
    const Matrix root = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, sc), MatrixRotateY(yaw)), MatrixTranslate(feet.x, feet.y, feet.z));
    auto Surface=[&](bool mineral,float glow=0.0f) {
        if(shadowPass)return;
        float detail=3,gloss=mineral?0.95f:0.12f,fill=mineral?0.22f:0.20f;
        SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&fill,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locMineralGlow,&glow,SHADER_UNIFORM_FLOAT);
    };
    auto Variant=[&](Vector3 size){return ((int)(size.x*997)+(int)(size.y*619)+(int)(size.z*313)+e.uid*13)&7;};
    auto Stone=[&](Vector3 c,Vector3 size,Color col,Vector3 rot=Vector3{},float em=0.0f) {
        Surface(false);
        Matrix m=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(size.x,size.y,size.z),MatrixRotateXYZ(rot)),MatrixTranslate(c.x,c.y,c.z)),root);
        Part(golemRock[Variant(size)],m,col,shadowPass?0.0f:em);
    };
    auto Segment=[&](Vector3 a,Vector3 b,float width,float depth,Color col,float em=0.0f) {
        Vector3 d=Vector3Subtract(b,a);float length=Vector3Length(d);if(length<0.0001f)return;
        Matrix rotation=QuaternionToMatrix(QuaternionFromVector3ToVector3({0,1,0},Vector3Scale(d,1/length)));Vector3 c=Vector3Lerp(a,b,0.5f);
        Surface(false);Matrix m=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(width,length,depth),rotation),MatrixTranslate(c.x,c.y,c.z)),root);Part(golemRock[Variant({width,depth,width})],m,col,shadowPass?0.0f:em);
    };
    auto Veins=[&](Vector3 c,Vector3 size,Vector3 rot,float strength=1.0f) {
        if(shadowPass)return;
        Surface(false);Matrix m=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(size.x,size.y,size.z),MatrixRotateXYZ(rot)),MatrixTranslate(c.x,c.y,c.z)),root);
        Part(golemFault[Variant(size)],m,Mix(crys,Color{173,176,164,255},asleep?0.70f:0.25f),strength*(asleep?0.30f:exposed?0.72f:0.52f));
    };
    const float pulse = 0.5f + 0.5f * std::sin(g.time * (exposed ? 9.0f : 2.0f));
    const float seamEm = asleep ? 0.15f : exposed ? 1.15f : 0.85f;
    auto Seam = [&](Vector3 a, Vector3 b, float width = 0.035f) { Segment(a, b, width, width, crys, seamEm); };
    auto Crystal=[&](Vector3 at,float h,float w,Vector3 rot,float em) {
        Surface(true,asleep?0.08f:exposed?0.48f:0.20f);
        const Matrix orientation=MatrixMultiply(MatrixRotateXYZ(rot),MatrixTranslate(at.x,at.y,at.z));
        Matrix m=MatrixMultiply(MatrixMultiply(MatrixScale(w,h,w),orientation),root);
        Part(golemQuartz,m,Mix(crys,WHITE,0.18f));
        if(h>0.25f)for(int k:{-1,1}) {
            Matrix small=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(w*0.43f,h*0.64f,w*0.43f),MatrixRotateZ(k*0.30f)),MatrixTranslate(k*w*0.58f,-h*0.08f,w*0.12f)),orientation);
            Part(golemQuartz,MatrixMultiply(small,root),Mix(crys,WHITE,0.28f));
        }
        (void)em;
    };
    // ---- pose from the AI state
    const float walk = std::fabs(e.vel.x) > 5 ? 1.0f : 0.0f, ph = e.box.x * 0.055f;
    float drop = asleep ? 0.35f : 0.0f, lean = asleep ? 0.45f : 0.19f;
    float aL1 = 0.15f + 0.35f * walk * std::sin(ph), aL2 = 0.35f, aR1 = 0.15f - 0.35f * walk * std::sin(ph), aR2 = 0.35f;   // arm angles from straight down, toward forward
    auto U = [&](float dur) { float u=std::clamp(1.0f-e.aiT/dur,0.0f,1.0f);return u*u*(3-2*u); };
    if (asleep) { aL1 = aR1 = 0.5f; aL2 = aR2 = 1.2f; }
    else if (e.ai == Enemy::Windup && e.bstate == 1) { float u = U(0.85f); aL1 = aR1 = 0.15f + 2.75f * u; aL2 = aR2 = 0.35f + 0.2f * u; lean = 0.12f - 0.3f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 1) { aL1 = aR1 = 1.25f; aL2 = aR2 = 0.25f; lean = 0.55f; drop = 0.25f; }
    else if (e.ai == Enemy::Windup && e.bstate == 3) { float u = U(std::max(0.55f, e.shardWindup)); aR1 = 0.15f - 2.4f * u; aR2 = 0.3f; lean = 0.12f - 0.15f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 3) { aR1 = 1.5f; aR2 = 0.1f; lean = 0.3f; }
    else if (e.ai == Enemy::Windup && e.bstate == 4) { float u = U(0.55f); aR1 = 0.15f - 0.8f * u; aR2 = 0.35f + 1.3f * u; lean = 0.12f - 0.1f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 4) { aR1 = 1.55f; aR2 = 0.05f; lean = 0.35f; }
    const float bob = walk * 0.05f * std::fabs(std::cos(ph)) + (asleep ? 0.004f * std::sin(g.time * 1.2f) : 0.0f);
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
    // A single eroded torso, rather than six intersecting copies of the same boulder.
    Surface(false);
    Matrix torso=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(1.45f,1.73f,1.43f),MatrixRotateZ(-lean)),MatrixTranslate(B({-0.12f,1.67f,0}).x,B({-0.12f,1.67f,0}).y,0)),root);
    Part(golemRock[9],torso,rock);
    Stone(B({-0.62f,2.12f,-0.12f}),{0.56f,0.60f,0.83f},dark,{0.16f,0.2f,-lean-0.25f});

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
        const float heartWidth = 0.07f + 0.08f * opening;
        Crystal(heart, 0.44f, heartWidth, { 0, g.time * 0.45f * side, -lean }, exposed ? 1.15f : 0.22f);
        Crystal(heart, 0.36f, heartWidth, { 0, g.time * 0.45f * side, PI - lean }, exposed ? 0.95f : 0.18f);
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
        if (!shadowPass && exposed) {
            const Vector3 p = Vector3Transform(B({ 0.36f, 1.74f, side * 0.80f }), root);
            glows.push_back({ p, (0.24f + 0.03f * pulse) * sc, { crys.r, crys.g, crys.b, 55 } });
        }
    }
    // A carved face with integral brow/nose and recessed, small mineral eyes.
    Surface(false);
    Vector3 head=B({0.16f,2.37f,0});
    Matrix hm=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.72f,0.73f,0.73f),MatrixRotateZ(-lean*0.6f)),MatrixTranslate(head.x,head.y,head.z)),root);
    Part(golemRock[8],hm,rock);
    for(int sd:{-1,1}) {
        Stone(B({0.45f,2.41f,sd*0.19f}),{0.07f,0.10f,0.145f},{38,39,37,255},{0,0,-lean*0.6f});
        Crystal(B({0.48f,2.415f,sd*0.19f}),0.030f,0.020f,{0,0,-PI/2-lean*0.6f},0.2f);
    }
    // Unequal craggy shoulders and long stone arms, with only sparse crystal growth.
    for (int sd : { -1, 1 }) {
        const float side = (float)sd;
        const bool shardPose = e.bstate == 3 && (e.ai == Enemy::Windup || e.ai == Enemy::Recover);
        const bool activeArm = shardPose ? sd == e.facing : sd > 0;
        const float a1 = activeArm ? aR1 : aL1, a2 = activeArm ? aR2 : aL2;
        const Vector3 sh = B({ -0.44f, 2.18f, side * 0.84f });
        const Vector3 shoulderSize = { sd > 0 ? 0.95f : 0.80f, sd > 0 ? 0.77f : 0.64f, 0.79f };
        const Vector3 shoulderRot = { 0.18f * side, 0.12f * side, -lean + 0.26f * side };
        Stone(sh, shoulderSize, rock, shoulderRot);
        Veins(sh, shoulderSize, shoulderRot);
        const Matrix leanM = MatrixRotateZ(-lean);
        const Vector3 d1 = Vector3Transform({ std::sin(a1), -std::cos(a1), 0 }, leanM);
        const Vector3 d2 = Vector3Transform({ std::sin(a1 + a2), -std::cos(a1 + a2), 0 }, leanM);
        Vector3 elbow = Vector3Add(sh, Vector3Scale(d1, 0.60f)); elbow.z += side * 0.06f;
        Vector3 fist = Vector3Add(elbow, Vector3Scale(d2, 0.60f)); fist.z += side * 0.05f;
        Segment(sh, elbow, 0.46f, 0.48f, dark);
        Stone(Vector3Lerp(sh,elbow,0.15f),{0.39f,0.44f,0.41f},dark,{0.23f,side*0.35f,-a1-lean});
        Stone(elbow, { 0.45f, 0.40f, 0.46f }, rock, { 0.18f, 0.12f, 0.27f * side });
        Segment(elbow, fist, 0.51f, 0.54f, rock);
        const Vector3 handSize = { sd > 0 ? 0.76f : 0.69f, 0.64f, 0.70f };
        const Vector3 handRot = { 0.20f, side * 0.19f, 0.19f * side };
        Stone(fist, handSize, dark, handRot);
        if (activeArm && e.ai == Enemy::Windup && e.bstate == 3 && !shadowPass) {
            float rise = U(std::max(0.55f, e.shardWindup));
            float flash = e.shardAimLocked ? 1.0f : 0.25f + 0.35f * rise;
            Surface(true, flash);
            for (int k = -1; k <= 1; ++k) {
                Vector3 at = Vector3Add(fist, { k * 0.34f, 0.64f + rise * 0.22f - std::abs(k) * 0.10f, side * 0.25f });
                Matrix m = MatrixMultiply(MatrixScale(0.18f, 0.48f, 0.18f), MatrixRotateZ(-k * 0.23f));
                m = MatrixMultiply(m, MatrixTranslate(at.x, at.y, at.z));
                Part(golemQuartz, MatrixMultiply(m, root), Mix(crys, WHITE, flash * 0.85f), flash);
            }
        }
        Veins(fist, handSize, handRot, 0.8f);
        for (int k = 0; k < 4; ++k)
            Stone(Vector3Add(fist, { 0.20f + 0.04f * H(k, sd), -0.02f, (k - 1.5f) * 0.145f }),
                  { 0.32f, 0.35f + H(k, 3) * 0.10f, 0.19f }, rock, { 0.12f, 0, (k - 1.5f) * 0.145f });
        Crystal(Vector3Add(sh, { 0.10f, 0.29f, side * 0.12f }), sd > 0 ? 0.22f : 0.31f, 0.065f, { side * 0.24f, 0, -0.24f }, seamEm);
        Crystal(Vector3Add(sh,{0.23f,0.13f,side*0.22f}),0.17f,0.048f,{side*0.32f,0,-0.60f},seamEm);
        Crystal(Vector3Add(fist,{0.09f,0.19f,side*0.18f}),0.105f,0.035f,{side*0.22f,0,-0.48f},seamEm);

    }
    if (!shadowPass && e.orbitA > 0 && e.home != 0) {
        float progress = 1.0f - e.orbitA / GolemEchoDelay;
        float glow = 0.35f + 0.65f * std::fabs(std::sin(progress * PI * 1.5f));
        for (int side : { -1, 1 }) {
            Vector3 from = { side * 0.35f, 0.025f, 0.28f };
            for (int k = 1; k <= 5; ++k) {
                Vector3 to = { side * (0.35f + k * 0.47f), 0.025f, k % 2 ? 0.48f : 0.16f };
                Segment(from, to, 0.06f, 0.10f, Mix(crys, WHITE, glow * 0.5f), glow);
                from = to;
            }
        }
    }
    if(!shadowPass){float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locMineralGlow,&zero,SHADER_UNIFORM_FLOAT);}

}

