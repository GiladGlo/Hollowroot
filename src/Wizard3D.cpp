#include <cstdlib>
#include "R3DInternal.h"

namespace {
enum WizardPart { Trunk, Skull, Thigh, Shin, UpperArm, Forearm, Hand, Staff };
const Color ivory = { 218, 206, 170, 255 }, aged = { 141, 122, 94, 255 }, socket = { 46, 39, 36, 255 };
void Oval(MB& m, Vector3 p, Vector3 radii, Color c) { Ellipsoid(m, p, radii, c, 8, 12, Shade(c, .74f)); }
// Flared condyles and a narrower shaft give the long bones real joint silhouettes.
void Bone(MB& m, Vector3 a, Vector3 b, float radius) {
    Tube(m, { a, Vector3Lerp(a, b, .13f), Vector3Lerp(a, b, .46f), Vector3Lerp(a, b, .85f), b },
         { radius * .74f, radius, radius * .58f, radius * .94f, radius * .78f }, 8, ivory, 0);
    Oval(m, b, { radius * .95f, radius * .76f, radius }, aged);
}
}

void Renderer::BuildWizard() {
    MB mesh[8];
    MB& body = mesh[Trunk];
    // A pleated, uneven hem and a shorter mantle leave both shins and the rib cage exposed.
    auto cloth = [&](float hem, float top, float width, float neck, Color dye) {
        GridSurf(
            body, 7, 36,
            [&](int i, int j) {
                float u = i / 7.f, a = 2 * PI * j / 36, pleat = 1 + .075f * std::cos(a * 9 + u);
                float r = (width + (neck - width) * u) * pleat;
                return Vector3{ -.045f + r * .77f * std::cos(a),
                                hem + (top - hem) * u - (1 - u) * (1 - u) * (.055f + .07f * std::sin(5 * a + .8f)), r * std::sin(a) };
            },
            [&](int i, int j) {
                return Shade(dye, (.73f + .23f * i / 7 + .14f * std::cos(2 * PI * j / 4 + i * .13f)) * (.96f + .08f * H(i, j)));
            },
            [&](int i) { return Vector3{ -.045f, hem + (top - hem) * i / 7.f, 0 }; });
    };
    cloth(.63f, .92f, .26f, .16f, { 91, 66, 77, 255 });
    cloth(1.11f, 1.28f, .24f, .096f, { 105, 72, 84, 255 });
    for (int i = 0; i < 7; ++i) Oval(body, { -.075f, .86f + .071f * i, 0 }, { .053f, .047f, .057f }, aged);
    for (int side : { -1, 1 }) {
        for (int i = 0; i < 5; ++i) {
            float y = .94f + i * .054f, w = .135f + .014f * i;
            Tube(body,
                 { { -.085f, y, side * .025f },
                   { -.09f, y - .021f, side * w },
                   { .025f, y - .055f, side * (w + .025f) },
                   { .123f, y - .012f, side * .055f } },
                 { .018f, .021f, .019f, .013f }, 7, ivory, 0);
        }
        Bone(body, { .06f, 1.17f, 0 }, { -.02f, 1.22f, side * .19f }, .031f);
    }
    Bone(body, { .115f, .98f, 0 }, { .115f, 1.18f, 0 }, .026f);
    Oval(body, { .092f, .86f, 0 }, { .08f, .037f, .17f }, { 133, 100, 54, 255 });
    MB& head = mesh[Skull];
    Oval(head, { -.018f, .023f, 0 }, { .144f, .155f, .128f }, ivory);
    Oval(head, { .059f, -.102f, 0 }, { .086f, .059f, .097f }, aged);
    for (int s : { -1, 1 }) {
        Oval(head, { .091f, .015f, s * .077f }, { .052f, .050f, .047f }, socket);
        Oval(head, { .103f, .060f, s * .071f }, { .048f, .019f, .058f }, ivory);
        Oval(head, { .097f, -.037f, s * .095f }, { .040f, .022f, .037f }, ivory);
        for (int j = 0; j < 4; ++j) Oval(head, { .131f - j * .014f, -.080f, s * (.021f + .020f * j) }, { .014f, .020f, .012f }, ivory);
    }
    Oval(head, { .119f, -.029f, 0 }, { .021f, .033f, .023f }, socket);
    Bone(mesh[Thigh], { 0, 0, 0 }, { .043f, -.32f, 0 }, .052f);
    Bone(mesh[Shin], { 0, 0, 0 }, { -.039f, -.32f, 0 }, .036f);
    Bone(mesh[Shin], { -.015f, -.03f, .026f }, { -.058f, -.31f, .032f }, .018f);
    Oval(mesh[Shin], { .022f, -.332f, 0 }, { .101f, .031f, .045f }, aged);
    Bone(mesh[UpperArm], { 0, 0, 0 }, { 0, -.244f, 0 }, .038f);
    for (int s : { -1, 1 }) Bone(mesh[Forearm], { 0, 0, s * .018f }, { 0, -.228f, s * .022f }, .023f);
    Oval(mesh[Hand], { 0, -.027f, 0 }, { .041f, .054f, .033f }, ivory);
    for (int i = 0; i < 4; ++i) Bone(mesh[Hand], { -.024f + i * .016f, -.054f, .008f }, { -.010f + i * .013f, -.108f, .025f }, .010f);
    Tube(mesh[Staff],
         { { 0, 0, 0 }, { .034f, .51f, .012f }, { 0, 1.03f, 0 }, { .067f, 1.45f, 0 }, { .032f, 1.65f, .023f }, { -.065f, 1.74f, 0 } },
         { .028f, .036f, .033f, .046f, .054f, .020f }, 9, { 101, 76, 53, 255 }, 0);
    Tube(mesh[Staff], { { .058f, 1.45f, 0 }, { .139f, 1.57f, -.02f }, { .127f, 1.68f, 0 } }, { .033f, .025f, .010f }, 7, aged, 0);
    for (int i = 0; i < 3; ++i) Oval(mesh[Staff], { .039f, 1.34f + i * .036f, 0 }, { .047f, .015f, .046f }, { 168, 125, 63, 255 });
    for (int i = 0; i < 8; ++i) wizardModels[i] = LoadModelFromMesh(mesh[i].Build());
}

void Renderer::DrawWizard(const Game& g, const Enemy& e) {
    Vector3 feet = W(e.box.x + e.box.w * .5f, e.box.y + e.box.h);
    Matrix root = Mul(MatrixRotateY(e.facing > 0 ? -.26f : PI + .26f), Tz(feet.x, feet.y, feet.z));
    Color tint = e.hurtT > 0 ? Color{ 255, 167, 147, 255 } : e.freezeT > 0 ? Color{ 160, 204, 238, 255 } : WHITE;
    auto place = [&](int id, Matrix local) { Part(wizardModels[id], Mul(local, root), tint); };
    float walk = std::min(1.f, std::fabs(e.vel.x) / 24.f), step = std::sin(e.box.x * .11f);
    bool casting = e.ai == Enemy::Windup;
    float charge = casting ? std::clamp(1 - e.aiT / WizardWindup, 0.f, 1.f) : 0;
    float release = e.ai == Enemy::Recover ? std::clamp(e.aiT / .70f, 0.f, 1.f) : 0;
    float bob = .012f * std::sin(g.time * 3 + e.uid) + .018f * walk * std::fabs(step);
    Matrix torso = Tz(0, bob, 0);
    place(Trunk, torso);
    place(Skull, Mul(Rz(-7 + 8 * charge - 9 * release), Tz(.018f, 1.397f + bob, 0)));
    for (int s : { -1, 1 }) {
        Matrix hip = Mul(Rz(s * (8 + walk * 18 * step)), Tz(0, .69f, s * .093f));
        place(Thigh, hip);
        place(Shin, Mul(Mul(Rz(-5 - walk * 10 * std::max(0.f, s * step)), Tz(.043f, -.32f, 0)), hip));
    }
    // The near arm holds the ember clear of the body; the far hand grips the planted staff.
    for (int arm = 0; arm < 2; ++arm) {
        bool castingArm = arm == 0;
        float z = (castingArm ? .172f : -.172f) * e.facing;
        float snap = std::clamp((charge - .80f) * 5.f, 0.f, 1.f);
        float upper = castingArm ? 24 + charge * 85 * (1 - snap) + 8 * (snap + release) : 44;
        float fore = castingArm ? 55 - charge * 16 * (1 - snap) - 7 * (snap + release) : 52;
        Matrix shoulder = Mul(Rz(upper), Tz(0, 1.205f + bob, z));
        Matrix elbow = Mul(Mul(Rz(fore), Tz(0, -.244f, 0)), shoulder);
        Matrix wrist = Mul(Tz(0, -.228f, 0), elbow);
        place(UpperArm, shoulder);
        place(Forearm, elbow);
        place(Hand, wrist);
        Vector3 palm = Vector3Transform({ 0, -.065f, 0 }, wrist);
        if (!castingArm)
            place(Staff, Tz(palm.x - .02f, .01f, palm.z));
        else if (casting && !shadowPass) {
            Vector3 ember = Vector3Transform({ palm.x + .023f, palm.y + .089f, palm.z + .035f * e.facing }, root);
            float size = .10f + .15f * charge + .013f * std::sin(g.time * 22);
            Part(sphere, Box({ size, size, size }, ember), { 255, 185, 72, 255 }, 1.05f);
            glows.push_back({ ember, .28f + .24f * charge, { 255, 91, 24, 155 } });
        }
    }
    if (e.levit && !shadowPass) { // levitation ward: a ring of blue light round the body, motes under the feet
        const Vector3 c = W(e.box.x + e.box.w * .5f, e.box.y + e.box.h * .5f);
        const float hit = e.wardFx > 0 ? e.wardFx / .35f : 0.f, rad = .95f + .05f * std::sin(g.time * 5);
        const unsigned char a = (unsigned char)(70 + 120 * hit);
        for (int i = 0; i < 14; ++i) {
            const float t = g.time * 1.3f + i * (2 * PI / 14);
            glows.push_back({ { c.x + std::cos(t) * rad * .8f, c.y + std::sin(t) * rad, c.z }, .16f + .10f * hit, { 110, 185, 255, a } });
        }
        glows.push_back({ c, 1.05f + .25f * hit, { 90, 160, 255, (unsigned char)(34 + 70 * hit) } });
        for (int i = 0; i < 3; ++i)
            glows.push_back({ { feet.x + .18f * std::sin(g.time * 3 + i * 2.1f),
                                feet.y - .12f - .18f * std::fmod(g.time * 1.7f + i * .33f, 1.f), feet.z },
                              .14f,
                              { 150, 210, 255, 110 } });
    }
}

// Replay the same first shot with normal player input and collision at a fixed tick.
bool gWizLevitShot = false;
int Renderer::CheckWizard(Game& g, int depth, bool jump) {
    g.DebugStartAtWave(depth);
    auto marker = g.lvl.spawns.front();
    g.pl.box.x = marker.x - 128 - g.pl.box.w * .5f;
    g.pl.box.y = marker.y - g.pl.box.h;
    g.pl.facing = 1;
    g.cam = { marker.x - 96, marker.y - 35 };
    g.UpdateWaves();
    bool escortOK =
        depth == 7 || std::any_of(g.enemies.begin(), g.enemies.end(), [&](const Enemy& e) { return e.kind == (depth == 8 ? 1 : 5); });
    std::erase_if(g.enemies, [](const Enemy& e) { return e.kind != SkeletonWizard; });
    if (g.enemies.size() != 1 || !escortOK) return 2;
    g.waveDone.assign(g.waveDone.size(), true);
    if (gWizLevitShot) { // still shot of the levitation ward
        Enemy& w = g.enemies.front();
        w.levit = true;
        w.box.y -= 70;
        w.ai = Enemy::Recover;
        w.aiT = 99;
        w.wardFx = .2f;
        for (int f = 0; f < 3; ++f) {
            g.time += 1.f / 60;
            Draw(g);
        }
        shotPath = "wizard-levit.png";
        Draw(g);
        return 0;
    }
    float hp = g.pl.hp, clearance = -999;
    int start = -1, release = -1, cross = -1;
    Game::Input input{};
    g.forcedInput = &input;
    for (int frame = 0; frame < 155; ++frame) {
        bool near = !g.rocks.empty() && g.rocks.front().pos.x - (g.pl.box.x + g.pl.box.w * .5f) < 61;
        input.jumpP = jump && near && g.pl.onGround;
        input.jumpH = jump && (near || !g.pl.onGround);
        g.Update(1.f / 60);
        const Enemy& wizard = g.enemies.front();
        if (start < 0 && wizard.ai == Enemy::Windup) start = frame;
        if (start >= 0 && frame == start + 35) shotPath = "wizard-cast.png";
        if (!g.rocks.empty()) {
            const Rock& ball = g.rocks.front();
            if (release < 0) release = frame;
            if (frame == release + 6) shotPath = "wizard-flight.png";
            if (cross < 0 && std::fabs(ball.pos.x - g.pl.box.x - g.pl.box.w * .5f) < 4) {
                cross = frame;
                clearance = ball.pos.y - 5 - (g.pl.box.y + g.pl.box.h);
                shotPath = "wizard-clearance.png";
            }
        }
        bool hit = g.pl.hp < hp;
        if (hit) shotPath = "wizard-hit.png";
        Draw(g);
        if (hit || cross >= 0) break;
    }
    g.forcedInput = nullptr;
    bool hit = g.pl.hp < hp;
    std::printf("depth %d jump %d windup %.3f seconds hit %d clearance %.1f pixels\n", depth, jump, (release - start) / 60.f, hit,
                clearance);
    return start >= 0 && release - start >= 47 && (jump ? (!hit && cross >= 0 && clearance > 0) : hit) ? 0 : 3;
}
