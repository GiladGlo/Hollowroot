// Hollowroot - Ruins Deep heavies, posed procedurally from their AI state (like the Crystal Golem):
// the Ruin Sentinel (a carved stone guardian with a great maul, glowing runes) and the Barrow Troll (hunched, club).
#include "R3DInternal.h"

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
static Vector3 Dir(float deg) { return { std::cos(deg * DEG2RAD), std::sin(deg * DEG2RAD), 0 }; }

void Renderer::DrawSentinel(const Game& g, const Enemy& e) {
    static const Color stone[3] = { { 168, 156, 132, 255 }, { 150, 112, 72, 255 }, { 104, 110, 128, 255 } };
    static const Color rune[3] = { { 255, 170, 70, 255 }, { 255, 120, 50, 255 }, { 140, 200, 255, 255 } };
    const int form = std::clamp(e.form, 0, 2);
    const Color base = e.hurtT > 0 ? Color{ 235, 200, 185, 255 } : e.freezeT > 0 ? Color{ 160, 196, 214, 255 } : stone[form];
    const Color dark = Shade(base, 0.72f), light = Shade(base, 1.12f), rc = rune[form];
    const float rage = e.hp < e.maxHp * 0.4f ? 1.0f : 0.0f, glowK = 0.7f + 0.6f * rage + 0.2f * std::sin(g.time * 4 + e.uid);
    const float sc = e.scale;
    const Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    const float yaw = e.facing > 0 ? -0.35f : PI + 0.35f;
    const Matrix root = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, sc), MatrixRotateY(yaw)), MatrixTranslate(feet.x, feet.y, feet.z));
    auto U = [&](float dur) { return std::clamp(1.0f - e.aiT / dur, 0.0f, 1.0f); };
    // ---- pose: where the hands grip the maul, and the maul's angle in the facing plane (0 = forward, 90 = up)
    const float walk = std::fabs(e.vel.x) > 4 ? 1.0f : 0.0f, ph = e.box.x * 0.05f;
    Vector3 hands = { 0.48f, 1.35f, 0 }; float ang = -62, lean = 0.06f, crouch = 0;
    const float r = rage > 0 ? 1.25f : 1.0f;
    if (e.ai == Enemy::Windup && e.bstate == 1) { float u = U(0.95f / r); hands = { 0.48f - 0.45f * u, 1.35f + 1.35f * u, 0 }; ang = -62 + 190 * u; lean = 0.06f - 0.16f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 1) { hands = { 0.75f, 1.05f, 0 }; ang = -38; lean = 0.32f; crouch = 0.22f; }
    else if (e.ai == Enemy::Windup && e.bstate == 2) { float u = U(0.55f / r); hands = { 0.48f - 0.55f * u, 1.35f + 0.25f * u, 0.1f * u }; ang = -62 + 232 * u; lean = 0.06f - 0.1f * u; }
    else if (e.ai == Enemy::Recover && e.bstate == 2) { hands = { 0.7f, 1.45f, -0.1f }; ang = 5; lean = 0.22f; }
    else if (e.ai == Enemy::Windup && e.bstate == 5) { crouch = 0.25f; lean = 0.2f; }                                      // about to hop a step
    else if (e.ai == Enemy::Windup && e.bstate == 6) { float u = U(1.0f); crouch = 0.35f * u; hands = { 0.3f - 0.4f * u, 1.3f + 1.0f * u, 0 }; ang = -62 + 175 * u; lean = 0.25f * u; }   // gathering for the leap
    else if (e.ai == Enemy::Lunge && e.bstate == 6) { hands = { -0.1f, 2.65f, 0 }; ang = e.vel.y < 0 ? 115 : 40; lean = -0.1f; }   // airborne, maul overhead
    else if (e.ai == Enemy::Lunge && e.bstate == 5) { hands = { 0.4f, 1.5f, 0 }; ang = -30; lean = 0.15f; }
    else if (e.ai == Enemy::Windup && e.bstate == 7) { float u = U(0.9f); hands = { 0.1f, 1.2f + 1.5f * u, 0 }; ang = 160; crouch = 0.3f * (1 - u); }   // tearing up a block
    const float bob = walk * 0.05f * std::fabs(std::sin(ph));
    const Matrix body = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -1.2f, 0), MatrixRotateZ(-lean)), MatrixTranslate(0, 1.2f - crouch + bob, 0));
    auto B = [&](Vector3 v) { return Vector3Transform(v, body); };
    // ---- legs: blocky greaves, knee plates, broad sabatons
    for (int sd : { -1, 1 }) {
        const float swing = walk * 0.28f * std::sin(ph + (sd > 0 ? 0 : PI)), lift = walk * 0.12f * std::max(0.0f, std::cos(ph + (sd > 0 ? 0 : PI)));
        const Vector3 hip = { -0.02f, 1.12f - crouch, sd * 0.3f }, knee = { 0.12f + swing * 0.5f, 0.62f - crouch * 0.5f + lift, sd * 0.32f }, foot = { swing, 0.14f + lift, sd * 0.33f };
        Part(cube, SegM(hip, knee, 0.36f, 0.4f, root), dark);
        Part(cube, SegM(knee, foot, 0.32f, 0.36f, root), base);
        Part(guardianStone, BoxL(knee, { 0.3f, 0.26f, 0.34f }, { 0, 0, -0.3f }, root), light);
        Part(cube, BoxL({ foot.x + 0.12f, 0.1f + lift, foot.z }, { 0.62f, 0.2f, 0.42f }, { 0, 0, 0 }, root), dark);
    }
    // ---- torso: hips, belted waist, breastplate with runes, pauldrons
    Part(cube, BoxL(B({ 0, 1.2f, 0 }), { 0.6f, 0.34f, 0.78f }, { 0, 0, -lean }, root), dark);
    Part(cube, BoxL(B({ 0.02f, 1.48f, 0 }), { 0.52f, 0.3f, 0.66f }, { 0, 0, -lean }, root), base);
    Part(guardianStone, BoxL(B({ 0.04f, 1.95f, 0 }), { 0.78f, 0.82f, 0.96f }, { 0, 0, -lean }, root), base);
    Part(cube, BoxL(B({ 0.26f, 1.95f, 0 }), { 0.34f, 0.7f, 0.8f }, { 0, 0, -lean }, root), light);
    for (int k = 0; k < 3; ++k)                                       // runes cut into the chest
        Part(cube, BoxL(B({ 0.44f, 1.72f + 0.18f * k, (k - 1) * 0.12f }), { 0.03f, 0.12f, 0.05f }, { 0, 0, -lean + 0.4f * (k - 1) }, root), rc, glowK * 1.2f);
    for (int sd : { -1, 1 }) Part(guardianStone, BoxL(B({ -0.02f, 2.32f, sd * 0.58f }), { 0.6f, 0.42f, 0.5f }, { sd * 0.25f, 0, -lean - 0.15f }, root), light);
    // ---- helm with a glowing visor slit and a crest
    const Vector3 head = B({ 0.08f, 2.62f, 0 });
    Part(cube, BoxL(head, { 0.44f, 0.5f, 0.42f }, { 0, 0, -lean }, root), base);
    Part(cube, BoxL(Vector3Add(head, { 0.225f, 0.02f, 0 }), { 0.02f, 0.06f, 0.3f }, { 0, 0, -lean }, root), rc, glowK * 1.6f);
    Part(cube, BoxL(Vector3Add(head, { -0.02f, 0.3f, 0 }), { 0.5f, 0.12f, 0.08f }, { 0, 0, -lean }, root), dark);
    // ---- arms to the maul
    const Vector3 hw = B(hands);
    for (int sd : { -1, 1 }) {
        const Vector3 sh = B({ 0.0f, 2.2f, sd * 0.56f }), hd = { hw.x, hw.y, hw.z + sd * 0.12f };
        const Vector3 el = { (sh.x + hd.x) * 0.5f - 0.15f, (sh.y + hd.y) * 0.5f - 0.1f, sd * 0.5f };
        Part(cube, SegM(sh, el, 0.24f, 0.26f, root), base);
        Part(cube, SegM(el, hd, 0.22f, 0.24f, root), dark);
        Part(cube, BoxL(hd, { 0.2f, 0.2f, 0.2f }, { 0, 0, 0 }, root), light);
    }
    // ---- the maul: a long haft, a great stone head bound with bronze
    const Vector3 d = Dir(ang), tail = Vector3Subtract(hw, Vector3Scale(d, 0.45f)), headP = Vector3Add(hw, Vector3Scale(d, 1.35f));
    Part(cube, SegM(tail, headP, 0.09f, 0.09f, root), { 90, 66, 44, 255 });
    const float a = ang * DEG2RAD;
    Part(cube, BoxL(headP, { 0.42f, 0.62f, 0.42f }, { 0, 0, a }, root), light);
    Part(cube, BoxL(headP, { 0.46f, 0.12f, 0.46f }, { 0, 0, a }, root), { 170, 120, 60, 255 });
    if (e.ai == Enemy::Windup && e.bstate == 7)                      // the block of stone it is about to throw
        Part(cube, BoxL(B({ hands.x + 0.1f, hands.y + 0.35f, 0 }), { 0.7f, 0.5f, 0.55f }, { 0.2f, 0.3f, 0.1f }, root), { 150, 140, 122, 255 });
    if (!shadowPass && rage > 0) glows.push_back({ Vector3Transform(B({ 0.3f, 1.9f, 0 }), root), 0.7f * sc, { rc.r, rc.g, rc.b, 40 } });
}

void Renderer::DrawTroll(const Game& g, const Enemy& e) {
    static const Color skin[3] = { { 118, 128, 100, 255 }, { 96, 108, 96, 255 }, { 112, 98, 92, 255 } };
    const int form = std::clamp(e.form, 0, 2);
    const Color hide = e.hurtT > 0 ? Color{ 230, 190, 170, 255 } : e.freezeT > 0 ? Color{ 160, 196, 214, 255 } : skin[form];
    const Color dark = Shade(hide, 0.72f), belly = Mix(hide, { 170, 160, 130, 255 }, 0.35f), wood = { 96, 70, 46, 255 };
    const float sc = e.scale;
    const Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    const float yaw = e.facing > 0 ? -0.35f : PI + 0.35f;
    const Matrix root = MatrixMultiply(MatrixMultiply(MatrixScale(sc, sc, sc), MatrixRotateY(yaw)), MatrixTranslate(feet.x, feet.y, feet.z));
    auto U = [&](float dur) { return std::clamp(1.0f - e.aiT / dur, 0.0f, 1.0f); };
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
        Part(sphere, SegM(hip, knee, 0.44f, 0.46f, root), dark);
        Part(sphere, SegM(knee, foot, 0.36f, 0.38f, root), hide);
        Part(sphere, BoxL({ foot.x + 0.12f, 0.09f + lift, foot.z }, { 0.5f, 0.2f, 0.38f }, { 0, 0, 0 }, root), dark);
    }
    // ---- a great hunched body: back, belly, a loincloth
    Part(sphere, BoxL(B({ -0.1f, 1.55f, 0 }), { 1.35f, 1.15f, 1.2f }, { 0, 0, -0.2f }, root), hide);
    Part(sphere, BoxL(B({ -0.35f, 1.95f, 0 }), { 1.0f, 0.8f, 1.1f }, { 0, 0, 0.3f }, root), dark);            // the hump
    Part(sphere, BoxL(B({ 0.2f, 1.25f, 0 }), { 0.85f, 0.85f, 0.95f }, { 0, 0, 0 }, root), belly);
    Part(sphere, BoxL(B({ 0.05f, 0.95f, 0 }), { 0.7f, 0.32f, 0.9f }, { 0, 0, 0 }, root), { 92, 74, 54, 255 });
    for (int k = 0; k < 4; ++k)                                       // warty bumps along the back
        Part(sphere, BoxL(B({ -0.5f + 0.15f * k, 2.2f - 0.05f * k, (H(e.uid, k) - 0.5f) * 0.5f }), { 0.18f, 0.14f, 0.18f }, { 0, 0, 0 }, root), Shade(dark, 0.9f));
    // ---- the head, thrust forward: brow, jaw, tusks, little burning eyes, ears
    const Vector3 hd = B({ 0.62f, 2.02f - headDown, 0 });
    Part(sphere, BoxL(hd, { 0.52f, 0.46f, 0.5f }, { 0, 0, -0.2f }, root), hide);
    Part(sphere, BoxL(Vector3Add(hd, { 0.12f, 0.12f, 0 }), { 0.42f, 0.14f, 0.5f }, { 0, 0, -0.3f }, root), dark);
    Part(sphere, BoxL(Vector3Add(hd, { 0.16f, -0.16f, 0 }), { 0.42f, 0.26f, 0.46f }, { 0, 0, 0.15f }, root), belly);
    Part(sphere, BoxL(Vector3Add(hd, { 0.3f, 0.0f, 0 }), { 0.16f, 0.14f, 0.14f }, { 0, 0, 0 }, root), dark);   // nose
    for (int sd : { -1, 1 }) {
        Part(sphere, SegM(Vector3Add(hd, { 0.3f, -0.18f, sd * 0.14f }), Vector3Add(hd, { 0.38f, 0.04f, sd * 0.2f }), 0.06f, 0.06f, root), { 232, 222, 196, 255 });   // tusks
        Part(sphere, BoxL(Vector3Add(hd, { 0.24f, 0.08f, sd * 0.13f }), { 0.06f, 0.05f, 0.06f }, { 0, 0, 0 }, root), { 255, 200, 80, 255 }, 1.4f);   // eyes
        Part(sphere, SegM(Vector3Add(hd, { -0.05f, 0.08f, sd * 0.22f }), Vector3Add(hd, { -0.15f, 0.2f, sd * 0.45f }), 0.12f, 0.06f, root), dark);   // ears
    }
    // ---- arms: the right swings the club, the left grabs / throws rubble
    const Vector3 shR = B({ 0.15f, 1.95f, 0.62f }), shL = B({ 0.15f, 1.95f, -0.62f });
    auto Arm = [&](Vector3 sh, float angDeg, float side) {
        const Vector3 dir = Dir(angDeg);
        const Vector3 el = Vector3Add(sh, { dir.x * 0.6f, dir.y * 0.6f, side * 0.08f }), hand = Vector3Add(el, { dir.x * 0.6f, dir.y * 0.6f, 0 });
        Part(sphere, SegM(sh, el, 0.34f, 0.34f, root), hide);
        Part(sphere, SegM(el, hand, 0.3f, 0.3f, root), dark);
        Part(sphere, BoxL(hand, { 0.3f, 0.26f, 0.3f }, { 0, 0, 0 }, root), hide);
        return hand;
    };
    const float sw = walk * 14 * std::sin(ph);
    const Vector3 handR = Arm(shR, clubA + sw, 1), handL = Arm(shL, lArm - sw, -1);
    const Vector3 cd = Dir(clubA + sw + 25), clubEnd = Vector3Add(handR, Vector3Scale(cd, 1.25f));
    Part(cube, SegM(handR, clubEnd, 0.14f, 0.14f, root), wood);
    Part(sphere, BoxL(clubEnd, { 0.42f, 0.5f, 0.42f }, { 0, 0, (clubA + 25) * DEG2RAD }, root), wood);
    for (int k = 0; k < 3; ++k) Part(sphere, BoxL(Vector3Add(clubEnd, { 0.15f * std::cos(k * 2.1f), 0.12f * (k - 1), 0.15f * std::sin(k * 2.1f) }), { 0.12f, 0.12f, 0.12f }, { 0, 0, 0 }, root), Shade(wood, 0.8f));
    if (rockInHand) Part(sphere, BoxL(Vector3Add(handL, { 0, 0.2f, 0 }), { 0.55f, 0.45f, 0.5f }, { 0.4f, 0.3f, 0 }, root), { 126, 120, 110, 255 });
    if (!shadowPass && e.bt <= 0 && e.hp < e.maxHp)                 // regenerating: a sickly green shimmer
        glows.push_back({ Vector3Transform(B({ 0, 1.5f, 0 }), root), 1.1f * sc, { 120, 230, 110, (unsigned char)(24 + 14 * std::sin(g.time * 6)) } });
}
