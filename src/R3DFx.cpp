// Hollowroot - effects: Renderer::DrawFx (spells, particles, glows, trails)
#include "R3DInternal.h"

void Renderer::DrawFx(const Game& g) {
    if (g.state != State::Title) {
        // portal (Ruins Deep's doorway and shaft are their own way out)
        Vector3 pc = Vector3Add(W(g.lvl.exit.x, g.lvl.exit.y), { 0, 1.15f, 0 });
        for (int i = 0; i < 3 && g.lvl.exitKind != 1 && g.lvl.exitKind != 2; ++i) {
            float s = 0.75f + 0.08f * i + 0.04f * std::sin(g.time * 3 + i);
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(s * 0.85f, s * 1.3f, 1), MatrixRotateY(std::sin(g.time * (0.8f + i * 0.4f) + i) * 0.7f)),
                                      MatrixTranslate(pc.x, pc.y, pc.z));
            Part(ring, m, i == 1 ? Color{ 200, 160, 255, 255 } : Color{ 140, 90, 255, 255 }, 1.4f);
        }
        if (g.lvl.exitKind != 1 && g.lvl.exitKind != 2) {
            glows.push_back({ pc, 1.6f, { 120, 70, 255, 70 } });
            glows.push_back({ pc, 0.9f, { 210, 180, 255, 90 } });
        }
        if (g.remainsOk) {                                    // the satchel by the outstretched hand: glints until searched, then lies open
            const float d = g.remainsFacing;
            Vector3 b = W(g.remains.x, g.remains.y, -1.15f);
            Vector3 sat = { b.x + d * 0.1f, b.y + 0.07f, b.z + 0.72f };
            if (!g.remainsFound) {
                // a faint will-o'-the-wisp lingers over the bones: drifts slowly, breathes in and out, sheds a few motes
                float t = g.time * 0.6f;
                Vector3 wisp = { b.x + 0.35f * std::sin(t) + 0.12f * std::sin(t * 2.7f), b.y + 0.85f + 0.18f * std::sin(t * 1.3f), b.z + 0.25f + 0.2f * std::cos(t * 0.8f) };
                float breathe = 0.55f + 0.45f * std::sin(g.time * 1.7f);
                glows.push_back({ wisp, 0.16f + 0.06f * breathe, { 190, 230, 255, (unsigned char)(70 + 60 * breathe) } });
                glows.push_back({ wisp, 0.5f, { 120, 180, 255, (unsigned char)(14 + 12 * breathe) } });
                if (!shadowPass && FR(0, 1) < frameDt * 3) SpawnFlame(Vector3Add(wisp, { FR(-0.1f, 0.1f), FR(-0.05f, 0.05f), FR(-0.1f, 0.1f) }), { FR(-0.1f, 0.1f), FR(-0.15f, 0.05f), 0 }, FR(1.2f, 1.8f), 0.035f, 7, { 200, 235, 255, 255 });
                Part(sphere, Box({ 0.24f, 0.15f, 0.17f }, sat), { 104, 70, 40, 255 });
                Part(sphere, Box({ 0.2f, 0.05f, 0.15f }, { sat.x, sat.y + 0.07f, sat.z }), { 86, 56, 32, 255 });          // flap
                Part(sphere, Box({ 0.035f, 0.035f, 0.02f }, { sat.x, sat.y + 0.04f, sat.z + 0.085f }), { 200, 170, 80, 255 }, 0.4f);   // brass buckle
                float tw = std::pow(std::max(0.0f, std::sin(g.time * 2.3f)), 10.0f);
                glows.push_back({ { sat.x, sat.y + 0.12f, sat.z }, 0.25f + 0.25f * tw, { 255, 214, 120, (unsigned char)(40 + 120 * tw) } });
                if (!shadowPass && FR(0, 1) < frameDt * 2) SpawnFlame({ sat.x + FR(-0.15f, 0.15f), sat.y + 0.1f, sat.z }, { 0, FR(0.2f, 0.4f), 0 }, FR(0.8f, 1.2f), 0.04f, 7, { 255, 220, 140, 255 });
            } else {
                Part(sphere, Box({ 0.26f, 0.06f, 0.2f }, { sat.x, sat.y - 0.04f, sat.z }), { 90, 60, 34, 255 });             // emptied, flattened
                Part(sphere, Box({ 0.18f, 0.03f, 0.12f }, { sat.x + d * 0.18f, sat.y - 0.05f, sat.z + 0.1f }), { 80, 52, 30, 255 });   // flap thrown open
            }
        }
        {   // campfire at the start of the depth (rest & save): stone ring, crossed logs, flames, smoke and embers
            Vector3 cf = W(g.campfire.x, g.campfire.y, -0.35f);
            for (int i = 0; i < 9; ++i) {
                float a = i * 6.2832f / 9;
                Part(sphere, Box({ 0.17f + 0.04f * H(i, 71), 0.12f, 0.15f }, { cf.x + std::cos(a) * 0.38f, cf.y + 0.04f, cf.z + std::sin(a) * 0.3f }), { 118, 112, 104, 255 });
            }
            for (int i = 0; i < 4; ++i) {
                float a = i * 0.785f + 0.3f;
                Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.62f, 0.08f, 0.08f), MatrixRotateZ(0.32f)), MatrixRotateY(a)), MatrixTranslate(cf.x, cf.y + 0.1f, cf.z));
                Part(cube, m, { 92, 60, 36, 255 });
            }
            Part(sphere, Box({ 0.3f, 0.06f, 0.24f }, { cf.x, cf.y + 0.05f, cf.z }), { 255, 120, 40, 255 }, 1.8f);    // glowing embers bed
            const float fdt = std::min(frameDt, 1.0f / 30);
            for (int i = 0, n = 1 + (int)(fdt * 60); i < n; ++i)
                SpawnFlame({ cf.x + FR(-0.15f, 0.15f), cf.y + 0.12f, cf.z + FR(-0.1f, 0.1f) }, { FR(-0.1f, 0.1f), FR(0.7f, 1.3f), FR(-0.05f, 0.05f) }, FR(0.35f, 0.6f), FR(0.25f, 0.42f), 0);
            if (FR(0, 1) < fdt * 6) SpawnFlame({ cf.x, cf.y + 0.7f, cf.z }, { FR(-0.1f, 0.1f), FR(0.4f, 0.7f), 0 }, FR(1.6f, 2.4f), FR(0.3f, 0.5f), 1);
            if (FR(0, 1) < fdt * 8) SpawnFlame({ cf.x + FR(-0.2f, 0.2f), cf.y + 0.3f, cf.z }, { FR(-0.3f, 0.3f), FR(1.0f, 1.8f), FR(-0.1f, 0.1f) }, FR(0.8f, 1.4f), 0.04f, 3);
            glows.push_back({ Vector3Add(cf, { 0, 0.45f, 0 }), 1.3f, { 255, 150, 60, (unsigned char)(60 + 20 * std::sin(g.time * 13)) } });
        }
        for (int i = 0; i < 14; ++i) {
            float a = g.time * (1.2f + H(i, 1)) + i * 0.45f, r = 0.4f + 0.5f * H(i, 2);
            Vector3 q = { pc.x + std::cos(a) * r * 0.8f, pc.y + std::sin(a) * r * 1.2f, pc.z + 0.1f };
            Part(sphere, Box({ 0.05f, 0.05f, 0.05f }, q), { 220, 190, 255, 255 }, 2.0f);
        }
        // orbs
        for (const auto& o : g.orbs) {
            Vector3 p = W(o.pos.x, o.pos.y, 0.2f);
            Color c = o.heal ? Color{ 110, 255, 140, 255 } : Color{ 196, 140, 255, 255 };
            const float lowK = o.heal ? g.LowHp() : 0.0f;              // low health: healing orbs call out to you
            const float pu = lowK > 0 ? 1.0f + lowK * (0.6f + 0.4f * std::sin(g.time * 8)) : 1.0f;
            Part(sphere, Box({ 0.16f * pu, 0.16f * pu, 0.16f * pu }, p), c, 1.6f + lowK);
            glows.push_back({ p, 0.45f * pu * pu, { c.r, c.g, c.b, (unsigned char)(70 + 80 * lowK) } });
        }
        // ---------------- magic
        auto Seg = [&](Vector3 a, Vector3 b2, float th, Color c, float em) {
            Vector3 d = Vector3Subtract(b2, a);
            float len = Vector3Length(d);
            if (len < 1e-4f) return;
            Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 1, 0, 0 }, Vector3Scale(d, 1 / len)));
            Part(cube, MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(len, th, th), MatrixTranslate(len / 2, 0, 0)), rot), MatrixTranslate(a.x, a.y, a.z)), c, em);
        };
        // fire particles: spawn from bolts, explosions, burning wolves and the casting hand, then simulate
        const float fdt = std::min(frameDt, 1.0f / 30);
        auto Cap = [&](Vector3 a, Vector3 b2, float th, Color c, float em) {     // rounded capsule-like segment (stretched sphere)
            Vector3 d = Vector3Subtract(b2, a);
            float len = Vector3Length(d);
            if (len < 1e-4f) return;
            Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 1, 0, 0 }, Vector3Scale(d, 1 / len)));
            Vector3 m = Vector3Lerp(a, b2, 0.5f);
            Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(len * 1.7f + th, th * 2, th * 2), rot), MatrixTranslate(m.x, m.y, m.z)), c, em);   // overlapping: reads as one smooth root
        };
        if (g.GolemWaiting() && std::fabs((g.lvl.lair.x0 + g.lvl.lair.x1) * 0.5f * world::TILE - g.cam.x) < 34 * world::TILE) {   // crystal motes drift up out of the golem's pit
            const auto& lr = g.lvl.lair;
            if (FR(0, 1) < fdt * 26) {
                const float x = FR(lr.x0 + 0.5f, lr.x1 + 0.5f) * world::TILE, y = FR(lr.bankRow + 2.0f, lr.floorRow - 0.5f) * world::TILE;
                const Vector3 p = W(x, y, FR(-1.2f, 0.9f));
                SpawnFlame(p, { FR(-0.15f, 0.15f), FR(0.9f, 1.6f), FR(-0.1f, 0.1f) }, FR(2.2f, 3.4f), FR(0.07f, 0.14f), 7,
                           FR(0, 1) < 0.7f ? Color{ 120, 215, 255, 255 } : Color{ 200, 245, 255, 255 });
            }
            const float pulse = 0.75f + 0.25f * std::sin(g.time * 1.6f);
            const float cx = (lr.x0 + lr.x1 + 1) * 0.5f * world::TILE;
            glows.push_back({ W(cx, (lr.bankRow + 1.5f) * world::TILE, -0.3f), 3.6f, { 90, 180, 255, (unsigned char)(34 * pulse) } });   // the glow spilling up past the bridge
            glows.push_back({ W(cx, (lr.floorRow - 2.0f) * world::TILE, -0.3f), 4.5f, { 110, 200, 255, (unsigned char)(60 * pulse) } });
        }
        for (const auto& b : g.bolts) {                       // rank 1: a small ember-orange bolt .. rank 5: a white-hot comet with a long trail
            Vector3 p = W(b.pos.x, b.pos.y, 0.25f);
            const float rs = RankS(b.shard ? 0 : b.rank) * (0.35f + 0.65f * b.fade), rk = b.shard ? 0.0f : (b.rank - 1) / 4.0f;   // fade: shrinks and dims past half range
            float dir = b.vel.x < 0 ? -1.0f : 1.0f;
            const float travel = std::fabs(b.vel.x) / world::TILE * fdt;      // fill the whole distance moved this frame
            int n = (int)((3 + travel * 26) * rs);
            for (int i = 0; i < n; ++i) {
                float back = FR(0, travel + 0.1f);
                SpawnFlame({ p.x - dir * back + FR(-0.05f, 0.05f), p.y + FR(-0.06f, 0.06f), p.z + FR(-0.06f, 0.06f) },
                           { -dir * FR(0.8f, 2.0f) * (0.7f + 0.5f * rk), FR(0.2f, 0.9f), FR(-0.25f, 0.25f) }, FR(0.16f, 0.34f) * (0.7f + 0.8f * rk), FR(0.38f, 0.62f) * rs, 0);
            }
            if (FR(0, 1) < fdt * 22 * rs) SpawnFlame({ p.x - dir * 0.2f, p.y + 0.05f, p.z }, { -dir * 0.4f, FR(0.5f, 0.9f), FR(-0.1f, 0.1f) }, FR(0.7f, 1.1f), FR(0.25f, 0.4f) * rs, 1);
            if (FR(0, 1) < fdt * 30 * rs) SpawnFlame(p, { -dir * FR(1, 3), FR(0.5f, 2.0f), FR(-1, 1) }, FR(0.3f, 0.6f), 0.06f, 2);
            Color heart = Mix(Color{ 255, 190, 110, 255 }, Color{ 250, 250, 255, 255 }, rk);   // hotter = whiter
            Part(sphere, Box({ 0.17f * rs, 0.17f * rs, 0.17f * rs }, p), heart, 2.5f + 1.5f * rk);
            glows.push_back({ p, 1.1f * rs, { 255, (unsigned char)(90 + 40 * rk), (unsigned char)(25 + 30 * rk), (unsigned char)((60 + 40 * rk) * b.fade) } });
            glows.push_back({ p, 0.45f * rs, { 255, 230, 160, (unsigned char)(150 * b.fade) } });
            if (rk >= 0.99f) glows.push_back({ p, 0.3f, { 200, 220, 255, 170 } });               // rank 5: a blue-white core
        }
        for (const auto& e : g.enemies) {                     // rank-5 status effects: crackling stun, bleeding thorns
            if (!e.alive) continue;
            Vector3 ec = W(e.box.x + e.box.w / 2, e.box.y + e.box.h * 0.4f, 0.3f);
            if (e.stunT > 0) {
                if (FR(0, 1) < fdt * 30) SpawnFlame(Vector3Add(ec, { FR(-0.3f, 0.3f), FR(-0.2f, 0.3f), FR(-0.2f, 0.2f) }), { FR(-1.5f, 1.5f), FR(0, 2.0f), FR(-1, 1) }, FR(0.15f, 0.3f), 0.04f, 2, { 220, 235, 255, 255 });
                glows.push_back({ ec, 0.4f, { 200, 220, 255, (unsigned char)(25 + 20 * std::sin(g.time * 40)) } });
            }
            if (e.bleedT > 0 && FR(0, 1) < fdt * 8) SpawnFlame(ec, { FR(-0.5f, 0.5f), FR(0.2f, 0.8f), FR(-0.3f, 0.3f) }, FR(0.5f, 0.8f), 0.04f, 6, { 150, 20, 20, 255 });
        }
        for (const auto& f : g.fx)
            if (f.id > lastFxId) {
                if (f.kind == FX_EXPLODE) {                           // explosion: fireball, sparks, rolling smoke (scaled by rank)
                    Vector3 p = W(f.a.x, f.a.y, 0.3f);
                    const float rs = RankS(f.rank);
                    auto N = [&](int base) { return std::max(1, (int)(base * rs)); };
                    for (int i = 0; i < N(22); ++i) {
                        Vector3 d = Vector3Normalize({ FR(-1, 1), FR(-0.6f, 1), FR(-1, 1) });
                        float sp = FR(1.5f, 4.5f) * rs;
                        SpawnFlame(Vector3Add(p, Vector3Scale(d, 0.15f)), Vector3Scale(d, sp), FR(0.3f, 0.6f) * (0.6f + 0.4f * rs), FR(0.35f, 0.65f) * rs, 0);
                    }
                    if (f.rank >= 4)                                  // rising mushroom column
                        for (int i = 0; i < 10 * (f.rank - 3); ++i) SpawnFlame(Vector3Add(p, { FR(-0.2f, 0.2f), FR(0, 0.3f), FR(-0.2f, 0.2f) }), { FR(-0.4f, 0.4f), FR(2.5f, 4.0f), FR(-0.2f, 0.2f) }, FR(0.5f, 0.8f), FR(0.5f, 0.8f), 0);
                    for (int i = 0; i < N(26); ++i) SpawnFlame(p, { FR(-5, 5) * rs, FR(1, 6) * rs, FR(-3, 3) }, FR(0.4f, 0.9f), FR(0.05f, 0.08f), 2);
                    for (int i = 0; i < N(14); ++i) SpawnFlame(Vector3Add(p, { FR(-0.3f, 0.3f), FR(0, 0.3f), FR(-0.3f, 0.3f) }), { FR(-0.6f, 0.6f), FR(0.6f, 1.4f) * rs, FR(-0.4f, 0.4f) }, FR(1.0f, 1.7f), FR(0.5f, 0.8f) * rs, 1);
                    for (int i = 0; i < N(10); ++i) SpawnFlame(Vector3Add(p, { FR(-0.4f, 0.4f), FR(0.1f, 0.5f), FR(-0.3f, 0.3f) }), { FR(-0.3f, 0.3f), FR(0.25f, 0.6f), FR(-0.2f, 0.2f) }, FR(2.6f, 4.0f), FR(0.7f, 1.1f) * rs, 1);   // lingering smoke
                    for (int i = 0; i < N(22); ++i) SpawnFlame(p, { FR(-3.5f, 3.5f) * rs, FR(1.5f, 5.0f) * rs, FR(-2, 2) }, FR(1.4f, 2.6f), FR(0.05f, 0.09f), 3);                         // bouncing embers
                    float gy = GroundAt(g, p.x, 0.0f);
                    bool nearGround = gy > -50 && p.y - gy < 1.6f;
                    for (int i = 0; i < N(16); ++i) {                                  // debris: dirt clods, grass, bark
                        Color dc = i % 3 == 0 ? Color{ 96, 132, 52, 255 } : i % 3 == 1 ? Color{ 92, 66, 44, 255 } : Color{ 120, 96, 70, 255 };
                        SpawnFlame(Vector3Add(p, { FR(-0.2f, 0.2f), FR(-0.1f, 0.2f), FR(-0.2f, 0.2f) }), { FR(-3.5f, 3.5f), FR(2.0f, 6.0f), FR(-2.0f, 2.0f) }, FR(1.6f, 2.6f), FR(0.05f, 0.12f), 4, dc);
                    }
                    if (nearGround && f.rank > 0) {
                        for (int i = 0; i < N(18); ++i) {                              // dust ring along the ground
                            float a = 6.2832f * i / 18;
                            SpawnFlame({ p.x + std::cos(a) * 0.3f, gy + 0.15f, p.z + std::sin(a) * 0.3f }, { std::cos(a) * FR(2.5f, 3.5f), 0.25f, std::sin(a) * FR(1.5f, 2.5f) }, FR(0.7f, 1.1f), FR(0.35f, 0.5f), 5, { 150, 128, 100, 255 });
                        }
                        scorches.push_back({ { p.x, gy + 0.012f, std::clamp(p.z, ZB + 0.6f, ZF - 0.2f) }, FR(0.8f, 1.1f) * (0.5f + 0.5f * rs), 0 });
                        if (scorches.size() > 24) scorches.erase(scorches.begin());
                    }
                    heat.push_back({ p, rs, 0 });
                }
                if (f.kind == FX_FIREFIELD) {                         // burning ground: a wide scorch under the flames
                    Vector3 q = W(f.a.x, f.a.y, -0.5f);
                    float gy = GroundAt(g, q.x, q.z);
                    if (gy > -50) { scorches.push_back({ { q.x, gy + 0.013f, q.z }, f.b.x / world::TILE * 1.3f, 0 }); if (scorches.size() > 24) scorches.erase(scorches.begin()); }
                }
                if (f.kind == FX_ICEFIELD) {                          // frozen ground: wide frost decals
                    Vector3 c = W(f.a.x, f.a.y, 0);
                    float R = f.b.x / world::TILE;
                    for (int i = 0; i < 10; ++i) frosts.push_back({ { c.x + FR(-R, R) * 0.9f, 0, std::clamp(c.z + FR(-1.4f, 0.6f), ZB + 0.3f, ZF - 0.1f) }, FR(0.7f, 1.1f), -2.5f });
                    for (auto& fr : frosts) if (fr.p.y == 0) { float gy = GroundAt(g, fr.p.x, fr.p.z); fr.p.y = gy > -50 ? gy + 0.016f : -999; }
                    frosts.erase(std::remove_if(frosts.begin(), frosts.end(), [](const Scorch& fr) { return fr.p.y < -500; }), frosts.end());
                }
                if (f.kind == SP_FROST) {                             // ice crystals erupt in a ring, cold shockwave, frost on the ground, blizzard
                    Vector3 c = W(f.a.x, f.a.y, 0);
                    float R = f.b.x / world::TILE;
                    const float rs = RankS(f.rank), hs = f.rank >= 6 ? 0.6f : 0.55f + 0.1f * (f.rank - 1);   // crystal height: short at rank 1, tall at rank 5
                    const int nc = f.rank >= 6 ? 22 : 10 + 4 * f.rank;
                    for (int i = 0; i < nc; ++i) {
                        float a = 6.2832f * i / nc + FR(-0.1f, 0.1f), rad = R * (0.45f + 0.55f * std::sqrt(FR(0, 1)));
                        float x = c.x + std::cos(a) * rad, z = std::clamp(c.z + std::sin(a) * rad * 0.55f, ZB + 0.3f, ZF - 0.05f);
                        float gy = GroundAt(g, x, z);
                        if (gy < -50 || std::fabs(gy - c.y) > 1.5f) continue;
                        float big = rad / R;
                        crystals.push_back({ { x, gy - 0.05f, z }, (0.35f + 0.75f * big) * FR(0.7f, 1.2f) * hs, FR(0.07f, 0.15f) * (0.7f + big * 0.5f) * (0.7f + 0.3f * rs),
                                             std::sin(a) * FR(0.2f, 0.5f), -std::cos(a) * FR(0.3f, 0.6f), FR(0, 6.28f), FR(-0.05f, 0.04f), FR(1.1f, 1.6f) });
                    }
                    for (int i = 0; i < (f.rank >= 6 ? 0 : f.rank); ++i)   // tall spikes close around the caster: one per rank
                        crystals.push_back({ { c.x + FR(-0.7f, 0.7f), c.y - 0.05f, std::clamp(c.z + FR(-0.6f, -0.2f), ZB + 0.3f, ZF) }, FR(0.6f, 1.0f), FR(0.1f, 0.16f), FR(-0.3f, 0.3f), FR(-0.3f, 0.3f), FR(0, 6.28f), FR(-0.08f, 0.0f), FR(1.2f, 1.6f) });
                    const int nm = (int)(36 * rs);
                    for (int i = 0; i < nm; ++i) {                    // rolling cold mist shockwave
                        float a = 6.2832f * i / nm;
                        SpawnFlame({ c.x + std::cos(a) * 0.3f, c.y + FR(0.05f, 0.3f), c.z + std::sin(a) * 0.2f }, { std::cos(a) * FR(4.5f, 6.5f), FR(0.1f, 0.5f), std::sin(a) * FR(2.0f, 3.0f) },
                                   FR(0.6f, 0.95f), FR(0.3f, 0.5f), 5, { 180, 210, 245, 255 });
                    }
                    for (int i = 0; i < (int)(36 * rs); ++i)          // glittering ice dust
                        SpawnFlame({ c.x + FR(-R, R), c.y + FR(0.1f, 1.2f), c.z + FR(-1.2f, 0.6f) }, { FR(-0.6f, 0.6f), FR(0.4f, 1.4f), FR(-0.3f, 0.3f) }, FR(0.8f, 1.6f), FR(0.05f, 0.09f), 7, { 210, 240, 255, 255 });
                    for (int i = 0; i < (int)(14 * rs); ++i)          // frost spreading over the grass
                        frosts.push_back({ { c.x + FR(-R, R) * 0.9f, 0, std::clamp(c.z + FR(-1.4f, 0.6f), ZB + 0.3f, ZF - 0.1f) }, FR(0.5f, 0.9f), 0 });
                    for (auto& fr : frosts) if (fr.age == 0 && fr.p.y == 0) { float gy = GroundAt(g, fr.p.x, fr.p.z); fr.p.y = gy > -50 ? gy + 0.015f : -999; }
                    frosts.erase(std::remove_if(frosts.begin(), frosts.end(), [](const Scorch& fr) { return fr.p.y < -500; }), frosts.end());
                    if (f.rank >= 2) novas.push_back({ c, R, f.rank >= 6 ? 0.0f : 3.5f - 0.7f * (f.rank - 1) * 0.9f });   // blizzard from rank 2; longer with rank (age head start)
                    frostFlash = std::max(frostFlash, 0.35f + 0.1f * std::min(f.rank, 5));
                }
                if (f.kind == SP_ROOT) {                              // the ground tears open: dirt, dust, green motes
                    for (int i = 0; i < (int)(18 * RankS(f.rank)); ++i) {
                        float x = f.a.x + (f.b.x - f.a.x) * FR(0, 1);
                        Vector3 q = W(x, f.a.y, FR(-0.8f, 0.6f));
                        SpawnFlame(q, { FR(-1.2f, 1.2f), FR(1.5f, 4.0f), FR(-0.8f, 0.8f) }, FR(1.2f, 2.0f), FR(0.05f, 0.11f), 4, i % 3 ? Color{ 92, 66, 44, 255 } : Color{ 96, 132, 52, 255 });
                        if (i % 2) SpawnFlame(q, { FR(-0.6f, 0.6f), FR(0.2f, 0.6f), FR(-0.3f, 0.3f) }, FR(0.7f, 1.2f), FR(0.3f, 0.5f), 5, { 120, 100, 72, 255 });
                        SpawnFlame(Vector3Add(q, { 0, 0.2f, 0 }), { FR(-0.2f, 0.2f), FR(0.4f, 1.0f), FR(-0.2f, 0.2f) }, FR(1.0f, 1.8f), FR(0.06f, 0.1f), 7, { 150, 240, 110, 255 });
                    }
                    for (int i = 0; i < 4; ++i)                       // torn earth along the line
                        scorches.push_back({ W(f.a.x + (f.b.x - f.a.x) * (i + 0.5f) / 4, f.a.y, FR(-0.6f, 0.2f)), FR(0.5f, 0.7f), 18.0f });
                }
                lastFxId = std::max(lastFxId, f.id);
            }
        for (const auto& ev : g.events) {                     // gameplay events -> hit tufts, death dust, landing and roll dust, wood chips
            if (ev.id <= lastEventId) continue;
            lastEventId = ev.id;
            Vector3 p = W(ev.pos.x, ev.pos.y, 0.1f);
            float d = ev.dir >= 0 ? 1.0f : -1.0f;
            Color fur = ev.col.a ? ev.col : Color{ 128, 116, 104, 255 };
            switch (ev.type) {
            case EV_HIT: case EV_CRIT: {
                bool crit = ev.type == EV_CRIT;
                for (int i = 0; i < (crit ? 12 : 7); ++i)       // fur tufts
                    SpawnFlame(Vector3Add(p, { FR(-0.15f, 0.15f), FR(-0.1f, 0.15f), FR(-0.15f, 0.15f) }), { d * FR(0.8f, 2.8f), FR(0.8f, 2.6f), FR(-1, 1) }, FR(0.6f, 1.1f), FR(0.06f, 0.1f), 6, Shade(fur, FR(0.8f, 1.2f)));
                for (int i = 0; i < (crit ? 5 : 2); ++i)        // a few dark droplets
                    SpawnFlame(p, { d * FR(1, 3), FR(1, 2.5f), FR(-0.8f, 0.8f) }, FR(0.6f, 1.0f), FR(0.035f, 0.05f), 6, { 110, 14, 16, 255 });
                for (int i = 0; i < (crit ? 14 : 4); ++i)       // blade sparks
                    SpawnFlame(p, { d * FR(1.5f, 5.0f), FR(0.5f, 3.5f), FR(-1.5f, 1.5f) }, FR(0.15f, 0.35f), FR(0.03f, 0.05f), 2);
                if (crit) glows.push_back({ p, 0.8f, { 255, 230, 160, 140 } });
                break;
            }
            case EV_DEATH: {
                float sc = std::max(1.0f, ev.dir);
                for (int i = 0; i < 34; ++i)                    // the body dissolves into motes that drift up
                    SpawnFlame(Vector3Add(p, { FR(-0.5f, 0.5f) * sc, FR(-0.3f, 0.2f) * sc, FR(-0.25f, 0.25f) }), { FR(-0.3f, 0.3f), FR(0.3f, 1.1f), FR(-0.2f, 0.2f) }, FR(1.0f, 2.2f), FR(0.07f, 0.13f), 7,
                               i % 4 == 0 ? Color{ 255, 240, 210, 255 } : Shade(fur, 1.3f));
                for (int i = 0; i < 8; ++i)
                    SpawnFlame({ p.x + FR(-0.5f, 0.5f), p.y - 0.25f, p.z + FR(-0.3f, 0.3f) }, { FR(-1, 1), FR(0.1f, 0.4f), FR(-0.5f, 0.5f) }, FR(0.8f, 1.3f), FR(0.3f, 0.5f), 5, { 140, 126, 108, 255 });
                break;
            }
            case EV_LAND: case EV_JUMP: case EV_ROLL: {
                int n = ev.type == EV_LAND ? (int)std::clamp(ev.dir / 70.0f, 4.0f, 14.0f) : ev.type == EV_ROLL ? 7 : 3;
                for (int i = 0; i < n; ++i) {
                    float sx = ev.type == EV_ROLL ? -d * FR(0.6f, 1.8f) : (i % 2 ? 1.0f : -1.0f) * FR(0.8f, 2.2f);
                    SpawnFlame({ p.x + FR(-0.15f, 0.15f), p.y + 0.06f, p.z + FR(-0.2f, 0.2f) }, { sx, FR(0.15f, 0.5f), FR(-0.6f, 0.6f) }, FR(0.5f, 0.9f), FR(0.2f, 0.34f), 5, { 156, 136, 104, 255 });
                }
                if (ev.type == EV_LAND)
                    for (int i = 0; i < 4; ++i) SpawnFlame(p, { FR(-1.5f, 1.5f), FR(1.0f, 2.2f), FR(-0.8f, 0.8f) }, FR(0.8f, 1.2f), FR(0.03f, 0.05f), 4, { 96, 134, 54, 255 });   // grass bits
                break;
            }
            case EV_BREAK:
                for (int i = 0; i < 9; ++i)
                    SpawnFlame(Vector3Add(p, { FR(-0.4f, 0.4f), 0, FR(-0.3f, 0.3f) }), { FR(-1.5f, 1.5f), FR(0.5f, 2.5f), FR(-0.8f, 0.8f) }, FR(1.5f, 2.2f), FR(0.05f, 0.12f), 4, i % 2 ? Color{ 92, 78, 66, 255 } : Color{ 130, 104, 76, 255 });
                for (int i = 0; i < 3; ++i) SpawnFlame(p, { FR(-0.5f, 0.5f), FR(0.1f, 0.4f), 0 }, FR(0.8f, 1.2f), 0.35f, 5, { 120, 100, 80, 255 });
                break;
            }
        }
        if (g.pl.exhaustT > 0 && FR(0, 1) < fdt * 5)          // panting breath
            SpawnFlame(W(g.pl.box.x + g.pl.box.w / 2 + g.pl.facing * 9.0f, g.pl.box.y + 8, 0.3f), { g.pl.facing * FR(0.3f, 0.6f), FR(0.1f, 0.3f), 0 }, FR(0.6f, 0.9f), FR(0.08f, 0.12f), 5, { 235, 240, 245, 255 });
        if (g.pl.sprinting && g.pl.onGround && FR(0, 1) < fdt * 25)   // kicked-up dust while sprinting
            SpawnFlame(W(g.pl.box.x + g.pl.box.w / 2 - g.pl.facing * 8.0f, g.pl.box.y + g.pl.box.h, FR(-0.2f, 0.2f)), { -g.pl.facing * FR(0.8f, 1.6f), FR(0.2f, 0.6f), FR(-0.3f, 0.3f) }, FR(0.4f, 0.7f), FR(0.18f, 0.3f), 5, { 160, 140, 108, 255 });
        {                                                     // footstep dust while running
            float ph = runPhase / PI;
            if (g.pl.onGround && std::fabs(g.pl.vel.x) > 80 && std::floor(ph) != std::floor(lastStepPhase)) {
                Vector3 f = W(g.pl.box.x + g.pl.box.w / 2 - g.pl.facing * 4.0f, g.pl.box.y + g.pl.box.h, 0.05f);
                for (int i = 0; i < 2; ++i)
                    SpawnFlame({ f.x + FR(-0.1f, 0.1f), f.y + 0.05f, f.z + FR(-0.1f, 0.1f) }, { -g.pl.facing * FR(0.3f, 0.8f), FR(0.1f, 0.35f), FR(-0.3f, 0.3f) }, FR(0.45f, 0.7f), FR(0.14f, 0.22f), 5, { 160, 140, 108, 255 });
            }
            lastStepPhase = ph;
        }
        for (const auto& e : g.enemies)
            if (e.burnT > 0) {
                int n = 1 + (int)(fdt * 120);
                for (int i = 0; i < n; ++i)
                    SpawnFlame(W(e.box.x + FR(0.1f, 0.9f) * e.box.w, e.box.y + FR(0.2f, 0.7f) * e.box.h, FR(-0.25f, 0.25f)), { FR(-0.2f, 0.2f), FR(1.0f, 1.8f), FR(-0.1f, 0.1f) },
                               FR(0.22f, 0.4f), FR(0.26f, 0.42f), 0);
                if (FR(0, 1) < fdt * 6) SpawnFlame(W(e.box.x + e.box.w / 2, e.box.y, 0), { FR(-0.2f, 0.2f), FR(0.6f, 1.0f), 0 }, FR(1.0f, 1.5f), 0.3f, 1);
            }
        if (g.pl.castT > 0 && g.pl.castSpell == SP_FIRE)
            for (int i = 0; i < 2; ++i)
                SpawnFlame(W(g.pl.box.x + g.pl.box.w / 2 + g.pl.facing * 16.0f, g.pl.box.y + 14, 0.3f), { FR(-0.3f, 0.3f), FR(0.6f, 1.2f), FR(-0.2f, 0.2f) }, FR(0.15f, 0.3f), FR(0.2f, 0.3f), 0);
        const float wnd = Wind(g.time);
        for (auto& q : fire) {
            q.age += fdt;
            float prevY = q.p.y;
            q.p = Vector3Add(q.p, Vector3Scale(q.v, fdt));
            q.rot += q.spin * fdt;
            switch (q.type) {
            case 0: q.v = Vector3Scale(q.v, 1.0f - 3.5f * fdt); q.v.y += 2.2f * fdt; break;                    // flame: drag + buoyancy
            case 1: q.v = Vector3Scale(q.v, 1.0f - 1.2f * fdt); q.v.y += 0.5f * fdt; q.v.x += wnd * 0.35f * fdt; break;   // smoke drifts with the wind
            case 2: q.v.y -= 7.0f * fdt; break;
            case 5: q.v = Vector3Scale(q.v, 1.0f - 2.6f * fdt); q.v.y += 0.12f * fdt; q.v.x += wnd * 0.4f * fdt; break;
            case 7: q.v = Vector3Scale(q.v, 1.0f - 0.8f * fdt); q.v.y += 0.25f * fdt; q.v.x += wnd * 0.25f * fdt; break;
            case 8: q.v.x += (std::sin(q.age * 2.7f + q.rot) * 0.5f + wnd * 0.3f - q.v.x) * fdt * 2; { float gy = GroundAt(g, q.p.x, q.p.z); if (q.p.y < gy + 0.02f) { q.p.y = gy + 0.02f; q.v = { 0, 0, 0 }; } } break;   // snowflake: sways, settles
            default: {                                                                                           // 3 ember, 4 debris, 6 droplet: fall and hit the ground
                q.v.y -= (q.type == 3 ? 4.0f : q.type == 6 ? 7.0f : 9.8f) * fdt;
                if (q.type != 4) q.v = Vector3Scale(q.v, 1.0f - 0.6f * fdt);
                float gy = GroundAt(g, q.p.x, q.p.z);
                if (q.p.y < gy && prevY >= gy - 0.05f) {
                    q.p.y = gy + 0.005f;
                    if (q.type == 6) { q.v = { 0, 0, 0 }; q.spin = 0; }                                         // droplets and fur settle
                    else { q.v.y = -q.v.y * (q.type == 3 ? 0.45f : 0.3f); q.v.x *= 0.6f; q.v.z *= 0.6f; q.spin *= 0.6f; }
                }
            }
            }
        }
        fire.erase(std::remove_if(fire.begin(), fire.end(), [](const FireP& q) { return q.age >= q.life; }), fire.end());
        if (fire.size() > 4000) fire.erase(fire.begin(), fire.begin() + (fire.size() - 4000));
        for (const auto& q : fire)                                 // debris chunks are real lit geometry
            if (q.type == 4) {
                float fade = std::min(1.0f, (q.life - q.age) * 3);
                Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(q.size * fade, q.size * 0.7f * fade, q.size * fade), MatrixRotateXYZ({ q.rot, q.rot * 0.7f, q.rot * 1.3f })), MatrixTranslate(q.p.x, q.p.y, q.p.z));
                Part(cube, m, q.c);
            }
        for (auto& h2 : heat) h2.age += fdt;
        heat.erase(std::remove_if(heat.begin(), heat.end(), [](const Scorch& h2) { return h2.age > 1.1f; }), heat.end());
        for (auto& sc : scorches) sc.age += fdt;
        scorches.erase(std::remove_if(scorches.begin(), scorches.end(), [](const Scorch& sc) { return sc.age > 30; }), scorches.end());
        for (const auto& f : g.fx) {
            float k = std::clamp(f.t / f.life, 0.0f, 1.0f), fade = 1 - k;
            const float rs = RankS(f.rank);
            if (f.kind == FX_EXPLODE) {                       // fire explosion
                Vector3 p = W(f.a.x, f.a.y, 0.3f);
                glows.push_back({ p, 2.4f * (0.4f + k) * rs, { 255, 130, 40, (unsigned char)(120 * fade * fade) } });
                float sr = (0.3f + 2.6f * std::sqrt(k)) * rs;                        // shockwave ring
                Part(ring, MatrixMultiply(MatrixMultiply(MatrixScale(sr, sr * 0.45f, 0.3f), MatrixRotateX(PI / 2)), MatrixTranslate(p.x, p.y - 0.1f, p.z)), { 255, 220, 170, (unsigned char)(150 * fade) }, 1.6f * fade);
                if (k < 0.2f) glows.push_back({ p, 0.8f, { 255, 200, 130, (unsigned char)(110 * (1 - k * 5)) } });
            } else if (f.kind == FX_FIREFIELD) {               // burning ground: low flames dancing along the patch, dying out at the end
                Vector3 c = W(f.a.x, f.a.y, -0.3f);
                float hw = f.b.x / world::TILE, life = std::min(1.0f, (f.life - f.t) * 1.5f);
                for (int i = 0, n = (int)(fdt * 70 * life) + 1; i < n; ++i) {
                    float x = c.x + FR(-hw, hw), z = c.z + FR(-0.9f, 0.7f), gy = GroundAt(g, x, z);
                    if (gy < -50) continue;
                    SpawnFlame({ x, gy + 0.05f, z }, { FR(-0.1f, 0.1f), FR(0.6f, 1.2f), 0 }, FR(0.3f, 0.55f), FR(0.18f, 0.34f) * life, 0);
                }
                if (FR(0, 1) < fdt * 10) SpawnFlame({ c.x + FR(-hw, hw), c.y + 0.4f, c.z }, { 0, FR(0.4f, 0.7f), 0 }, FR(1.5f, 2.2f), FR(0.3f, 0.5f), 1);
                glows.push_back({ Vector3Add(c, { 0, 0.25f, 0 }), hw * 1.2f, { 255, 120, 40, (unsigned char)(45 * life) } });
            } else if (f.kind == FX_ICEFIELD) {               // frozen ground: pale glow, glittering ice
                Vector3 c = W(f.a.x, f.a.y, -0.3f);
                float R = f.b.x / world::TILE, life = std::min(1.0f, (f.life - f.t) * 1.2f);
                Matrix ringM = MatrixMultiply(MatrixMultiply(MatrixScale(R, R * 0.4f, 0.25f), MatrixRotateX(PI / 2)), MatrixTranslate(c.x, c.y + 0.03f, c.z));
                Part(ring, ringM, { 190, 230, 255, (unsigned char)(90 * life) }, 0.9f * life);
                if (FR(0, 1) < fdt * 25 * life) SpawnFlame({ c.x + FR(-R, R), c.y + FR(0.05f, 0.4f), c.z + FR(-1.0f, 0.6f) }, { 0, FR(0.1f, 0.4f), 0 }, FR(0.6f, 1.1f), FR(0.04f, 0.07f), 7, { 220, 245, 255, 255 });
                glows.push_back({ Vector3Add(c, { 0, 0.2f, 0 }), R * 0.9f, { 120, 200, 255, (unsigned char)(30 * life) } });
            } else if (f.kind == SP_FROST) {                  // expanding ice ring + crystal shards
                Vector3 c = W(f.a.x, f.a.y, 0);
                float r = f.b.x / world::TILE * (0.25f + 0.75f * std::sqrt(k));
                Matrix ringM = MatrixMultiply(MatrixMultiply(MatrixScale(r, r * 0.4f, 0.6f), MatrixRotateX(PI / 2)), MatrixTranslate(c.x, c.y + 0.06f, c.z));
                Part(ring, ringM, { 200, 235, 255, (unsigned char)(200 * fade) }, 2.2f * fade * std::min(1.0f, rs));
                glows.push_back({ Vector3Add(c, { 0, 0.5f, 0 }), r * 0.8f, { 100, 180, 255, (unsigned char)(32 * fade) } });
                if (k < 0.2f) glows.push_back({ Vector3Add(c, { 0, 0.6f, 0 }), 1.1f, { 200, 230, 255, (unsigned char)(110 * (1 - k * 5)) } });
            } else if (f.kind == SP_LIGHTNING) {              // jagged bolts between hand and each target, re-jittered every frame
                // rank 1: one thin, faint arc .. rank 5: thick crackling bolts that throw off side branches and sparks
                const float core = 0.012f + 0.01f * f.rank, halo = 0.045f + 0.012f * f.rank, jag = 0.45f + 0.08f * f.rank;
                for (size_t i = 0; i + 1 < f.pts.size(); ++i) {
                    Vector3 a = W(f.pts[i].x, f.pts[i].y, 0.3f), b2 = W(f.pts[i + 1].x, f.pts[i + 1].y, 0.3f);
                    const int N = 5 + f.rank;
                    Vector3 prev = a;
                    for (int s2 = 1; s2 <= N; ++s2) {
                        float u = (float)s2 / N, seed = (float)((int)(g.time * 30) * 13 + i * 7 + s2);
                        Vector3 q = Vector3Lerp(a, b2, u);
                        if (s2 < N) { q.y += (H((int)seed, 41) - 0.5f) * jag; q.z += (H((int)seed, 42) - 0.5f) * 0.4f; q.x += (H((int)seed, 43) - 0.5f) * 0.15f; }
                        Seg(prev, q, core, { 240, 245, 255, (unsigned char)(150 + 21 * f.rank) }, 1.6f + 0.15f * f.rank);
                        Seg(prev, q, halo, { 255, 236, 110, (unsigned char)((28 + 7 * f.rank) * fade) }, 0.9f);
                        if (f.rank >= 3 && s2 < N && H((int)seed, 44) < 0.15f * (f.rank - 2)) {   // side branch
                            Vector3 tip = { q.x + (H((int)seed, 45) - 0.5f) * 0.9f, q.y + (H((int)seed, 46) - 0.5f) * 0.9f, q.z + (H((int)seed, 47) - 0.5f) * 0.4f };
                            Vector3 mid = Vector3Add(Vector3Lerp(q, tip, 0.5f), { 0, (H((int)seed, 48) - 0.5f) * 0.25f, 0 });
                            Seg(q, mid, core * 0.6f, { 230, 240, 255, 220 }, 2.0f); Seg(mid, tip, core * 0.4f, { 230, 240, 255, 180 }, 1.6f);
                        }
                        prev = q;
                    }
                    glows.push_back({ b2, 0.42f + 0.05f * f.rank, { 255, 240, 140, (unsigned char)((30 + 7 * f.rank) * fade) } });
                    if (f.rank >= 4 && FR(0, 1) < fdt * 40) SpawnFlame(b2, { FR(-2.5f, 2.5f), FR(0.5f, 3.0f), FR(-1.5f, 1.5f) }, FR(0.2f, 0.4f), 0.05f, 2, { 220, 235, 255, 255 });
                }
                if (!f.pts.empty()) glows.push_back({ W(f.pts[0].x, f.pts[0].y, 0.3f), 0.3f + 0.05f * f.rank, { 255, 240, 160, (unsigned char)(80 * fade) } });
            } else if (f.kind == SP_ROOT) {                   // gnarled roots burst from the ground, curl, then sink back
                float grow = std::min(1.0f, k * 4.5f), sink = k > 0.6f ? (k - 0.6f) / 0.4f : 0;
                // rank 1: a few thin vines .. rank 5: a dense thicket of thick, thorned, leafy roots and a rune circle
                const float spacing = 24.0f - 2.6f * f.rank, thick = 0.55f + 0.14f * f.rank, tall = 0.6f + 0.13f * f.rank;
                int n = (int)((f.b.x - f.a.x) / spacing);
                if (f.rank >= 2) {                               // glowing rune circle under the snare
                    Vector3 mc = W((f.a.x + f.b.x) / 2, f.a.y, -0.3f);
                    float rr = (f.b.x - f.a.x) / world::TILE * 0.5f, al = std::min(1.0f, k * 6) * (1 - sink);
                    Part(ring, MatrixMultiply(MatrixMultiply(MatrixScale(rr, rr * 0.35f, 0.2f), MatrixRotateX(PI / 2)), MatrixTranslate(mc.x, mc.y + 0.04f, mc.z)), { 120, 240, 90, (unsigned char)(140 * al) }, 1.2f * al);
                    if (f.rank >= 4) Part(ring, MatrixMultiply(MatrixMultiply(MatrixScale(rr * 0.7f, rr * 0.25f, 0.2f), MatrixRotateX(PI / 2)), MatrixTranslate(mc.x, mc.y + 0.05f, mc.z)), { 200, 255, 150, (unsigned char)(120 * al) }, 1.4f * al);
                }
                for (int i = 0; i < n; ++i) {
                    float px = f.a.x + (i + 0.5f) * spacing + (H(i, 51) - 0.5f) * 8;
                    Vector3 base = W(px, f.a.y + 3, (H(i, 52) - 0.5f) * 1.4f);
                    float h = (0.8f + 0.9f * H(i, 53)) * grow * (1 - sink) * tall, lean = (H(i, 54) - 0.5f) * 1.2f, curl = 1.2f + 1.5f * H(i, 55);
                    Vector3 prev = base;
                    const int SEG = 12;
                    for (int s2 = 1; s2 <= SEG; ++s2) {
                        float u = (float)s2 / SEG;
                        Vector3 q = { base.x + lean * h * u * u + 0.12f * std::sin(u * curl * 3 + i), base.y + h * u, base.z + 0.15f * std::cos(u * curl * 2 + i) };
                        float th = 0.16f * (1.0f - 0.8f * u) * (0.6f + 0.4f * grow) * thick;
                        Color rc = Mix(Color{ 66, 48, 32, 255 }, Color{ 92, 112, 48, 255 }, u * u * u);
                        Cap(prev, q, th, rc, 0);
                        if (f.rank >= 3 && (s2 == 4 || s2 == 8 || (f.rank >= 5 && (s2 == 2 || s2 == 6 || s2 == 10))))   // thorns from rank 3
                            Cap(q, { q.x + 0.1f * (i % 2 ? 1 : -1), q.y + 0.04f, q.z + 0.05f }, 0.03f * thick, f.rank >= 5 ? Color{ 120, 30, 30, 255 } : Color{ 60, 44, 30, 255 }, 0);
                        prev = q;
                    }
                    if (H(i, 56) < 0.15f * f.rank) Part(sphere, Box({ 0.12f, 0.03f, 0.08f }, { prev.x + 0.05f, prev.y, prev.z }), { 110, 170, 60, 255 });   // leaves: more with rank
                    Part(sphere, Box({ 0.4f, 0.12f, 0.35f }, { base.x, base.y - 0.03f, base.z }), { 84, 62, 42, 255 });                        // heaved soil
                }
                glows.push_back({ W((f.a.x + f.b.x) / 2, f.a.y - 10, 0), 0.8f + 0.3f * f.rank, { 120, 230, 90, (unsigned char)((20 + 10 * f.rank) * fade) } });
            }
        }
        // ---- Frost Nova: crystals grow (with overshoot), glint, then shatter into falling shards
        for (auto& cr : crystals) {
            cr.age += fdt;
            if (cr.age >= cr.life) {
                Vector3 mid = { cr.p.x, cr.p.y + cr.h * 0.5f, cr.p.z };
                for (int i = 0; i < 5; ++i) SpawnFlame(Vector3Add(mid, { FR(-0.1f, 0.1f), FR(-0.2f, 0.3f), FR(-0.1f, 0.1f) }), { FR(-1.5f, 1.5f), FR(0.5f, 2.5f), FR(-0.8f, 0.8f) }, FR(0.7f, 1.2f), FR(0.04f, 0.09f), 4, { 200, 230, 255, 255 });
                for (int i = 0; i < 3; ++i) SpawnFlame(mid, { FR(-0.5f, 0.5f), FR(0.2f, 0.8f), FR(-0.3f, 0.3f) }, FR(0.5f, 0.9f), 0.06f, 7, { 230, 245, 255, 255 });
                continue;
            }
            float u = std::min(1.0f, cr.age / 0.16f), grow = 1 + 2.70158f * std::pow(u - 1, 3) + 1.70158f * std::pow(u - 1, 2);   // ease-out-back
            float melt = cr.age > cr.life - 0.15f ? (cr.life - cr.age) / 0.15f : 1.0f;
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(cr.w * melt, cr.h * grow, cr.w * melt), MatrixRotateY(cr.ry)), MatrixRotateXYZ({ cr.tx, 0, cr.tz })), MatrixTranslate(cr.p.x, cr.p.y, cr.p.z));
            Part(crystalM, m, { 110, 180, 250, 170 }, 0.6f);
            Matrix core = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(cr.w * 0.4f * melt, cr.h * grow * 0.85f, cr.w * 0.4f * melt), MatrixRotateY(cr.ry)), MatrixRotateXYZ({ cr.tx, 0, cr.tz })), MatrixTranslate(cr.p.x, cr.p.y, cr.p.z));
            Part(crystalM, core, { 170, 225, 255, 255 }, 1.3f);
            glows.push_back({ { cr.p.x, cr.p.y + cr.h * 0.4f * grow, cr.p.z }, cr.w * 2.2f + cr.h * 0.15f, { 90, 170, 255, (unsigned char)(18 * melt) } });   // cold inner light
            Vector3 tip = Vector3Transform({ 0, 1, 0 }, m);
            float glint = std::pow(std::max(0.0f, std::sin(g.time * 3 + cr.ry * 5)), 12.0f);
            glows.push_back({ tip, 0.1f + 0.2f * glint, { 230, 245, 255, (unsigned char)(80 + 170 * glint) } });
        }
        crystals.erase(std::remove_if(crystals.begin(), crystals.end(), [](const Crystal& cr) { return cr.age >= cr.life; }), crystals.end());
        for (auto& nv : novas) {                              // blizzard: snow falls over the area for a few seconds
            nv.age += fdt;
            if (nv.age < 3.5f) {
                int n = (int)(fdt * 70 * (1 - nv.age / 3.5f)) + (FR(0, 1) < 0.5f ? 1 : 0);
                for (int i = 0; i < n; ++i)
                    SpawnFlame({ nv.p.x + FR(-nv.r - 1.5f, nv.r + 1.5f), nv.p.y + FR(3.0f, 5.0f), FR(ZB, ZF + 1.0f) }, { FR(-0.2f, 0.2f), FR(-0.9f, -0.5f), FR(-0.1f, 0.1f) }, FR(3.0f, 4.5f), FR(0.04f, 0.08f), 8, { 245, 250, 255, 255 });
            }
        }
        novas.erase(std::remove_if(novas.begin(), novas.end(), [](const Scorch& nv) { return nv.age > 3.6f; }), novas.end());
        for (auto& fr : frosts) fr.age += fdt;
        frosts.erase(std::remove_if(frosts.begin(), frosts.end(), [](const Scorch& fr) { return fr.age > 7.0f; }), frosts.end());
        frostFlash = std::max(0.0f, frostFlash - fdt * 0.8f);
        if (g.pl.castSpell == SP_FROST && g.pl.castT > 0.28f) {  // gathering frost overhead: orbiting sparkles, a bright charge, inward-spiralling dust
            float k = (0.5f - g.pl.castT) / 0.22f;
            Vector3 hp = W(g.pl.box.x + g.pl.box.w / 2, g.pl.box.y - 8, 0.25f);
            glows.push_back({ hp, 0.25f + 0.45f * k, { 160, 220, 255, (unsigned char)(120 + 120 * k) } });
            glows.push_back({ hp, 0.12f + 0.15f * k, { 240, 250, 255, 255 } });
            for (int i = 0; i < 6; ++i) {
                float a = g.time * 9 + i * 1.047f, rr = 0.55f * (1 - k * 0.6f);
                glows.push_back({ { hp.x + std::cos(a) * rr, hp.y + std::sin(a) * rr * 0.6f, hp.z + std::sin(a) * 0.2f }, 0.07f, { 200, 235, 255, 220 } });
            }
            if (FR(0, 1) < fdt * 60) { float a = FR(0, 6.28f); Vector3 q = { hp.x + std::cos(a) * 0.8f, hp.y + std::sin(a) * 0.6f, hp.z }; SpawnFlame(q, Vector3Scale(Vector3Subtract(hp, q), 3.0f), 0.3f, 0.05f, 7, { 210, 240, 255, 255 }); }
        }
        for (const auto& e : g.enemies) {                     // status effects on wolves
            Vector3 ctr = W(e.box.x + e.box.w / 2, e.box.y + e.box.h / 2, 0);
            float w = e.box.w / world::TILE, h = e.box.h / world::TILE;
            if (e.freezeT > 0) {                              // encased in a block of ice with crystals
                float pulse = e.freezeT < 0.4f ? 0.5f + 0.5f * std::sin(g.time * 40) : 1.0f;
                Part(cube, Box({ w * 1.35f, h * 1.45f, 0.75f }, Vector3Add(ctr, { 0, 0.04f, 0 })), { 175, 225, 255, (unsigned char)(120 * pulse) }, 0.6f);
                for (int i = 0; i < 5; ++i) {
                    Vector3 b0 = { ctr.x + (H(i, 61) - 0.5f) * w * 1.2f, ctr.y + h * 0.6f, ctr.z + (H(i, 62) - 0.5f) * 0.5f };
                    Seg(b0, { b0.x + (H(i, 63) - 0.5f) * 0.2f, b0.y + 0.18f + 0.2f * H(i, 64), b0.z }, 0.06f, { 215, 245, 255, 230 }, 1.2f);
                }
                glows.push_back({ ctr, 0.8f, { 120, 200, 255, 60 } });
                if (FR(0, 1) < fdt * 2.5f) SpawnFlame(W(e.facing > 0 ? e.box.x + e.box.w : e.box.x, e.box.y + e.box.h * 0.35f, 0.1f), { e.facing * FR(0.2f, 0.4f), FR(0.15f, 0.3f), 0 }, FR(0.8f, 1.2f), FR(0.1f, 0.16f), 5, { 235, 245, 255, 255 });   // frosty breath
            } else if (e.slowT > 0) {
                glows.push_back({ Vector3Add(ctr, { 0, -h * 0.4f, 0 }), 0.45f, { 120, 200, 255, 50 } });
            }
            if (e.rootT > 0) {                                // roots coil up the legs and body; a green rune ring glows underneath
                float ft = e.box.y + e.box.h, grow = std::min(1.0f, e.rootT * 2);
                for (int i = 0; i < 6; ++i) {
                    float px = e.box.x + (i + 0.5f) * e.box.w / 6;
                    Vector3 prev = W(px, ft + 3, (i % 2 ? 0.3f : -0.3f));
                    float hh = h * (1.1f + 0.6f * H(i, 72)) * grow;
                    float groundY = prev.y;
                    for (int s2 = 1; s2 <= 10; ++s2) {
                        float u = s2 / 10.0f, a = i * 1.3f + u * 5.0f;
                        Vector3 q = { W(px, 0, 0).x + 0.09f * std::sin(a), groundY + hh * u, 0.34f * std::cos(a) };
                        Cap(prev, q, 0.09f * (1.0f - 0.6f * u), Mix(Color{ 70, 50, 34, 255 }, Color{ 92, 118, 50, 255 }, u * u), 0);
                        prev = q;
                    }
                }
                Vector3 fp = W(e.box.x + e.box.w / 2, ft, 0);
                float pulse = 0.6f + 0.4f * std::sin(g.time * 6);
                Part(ring, MatrixMultiply(MatrixMultiply(MatrixScale(w * 0.9f, w * 0.4f, 0.4f), MatrixRotateX(PI / 2)), MatrixTranslate(fp.x, fp.y + 0.04f, fp.z)), { 120, 240, 90, (unsigned char)(160 * pulse) }, 1.5f);
                glows.push_back({ Vector3Add(fp, { 0, 0.2f, 0 }), w * 0.9f, { 110, 230, 80, (unsigned char)(50 * pulse) } });
                if (FR(0, 1) < fdt * 10) SpawnFlame(Vector3Add(fp, { FR(-w / 2, w / 2), 0.1f, FR(-0.3f, 0.3f) }), { 0, FR(0.4f, 0.9f), 0 }, FR(0.8f, 1.3f), FR(0.05f, 0.08f), 7, { 150, 240, 110, 255 });
            }
            if (e.burnT > 0) glows.push_back({ ctr, 0.9f, { 255, 120, 30, 55 } });
        }
        for (const auto& sc : g.scrolls) {                    // spell scroll: parchment roll with wooden ends, spinning, in a coloured halo
            Color c = SPELLS[sc.spell].col;
            float bob = sc.vel.y == 0 ? 0.08f * std::sin(g.time * 2.5f + sc.pos.x) : 0;
            Vector3 p = Vector3Add(W(sc.pos.x, sc.pos.y, 0.2f), { 0, 0.15f + bob, 0 });
            Matrix spin = MatrixMultiply(MatrixRotateZ(0.25f), MatrixRotateY(g.time * 1.6f));
            auto At = [&](Vector3 sz, Vector3 off) { return MatrixMultiply(MatrixMultiply(MatrixScale(sz.x, sz.y, sz.z), MatrixTranslate(off.x, off.y, off.z)), MatrixMultiply(spin, MatrixTranslate(p.x, p.y, p.z))); };
            Part(sphere, At({ 0.42f, 0.13f, 0.13f }, { 0, 0, 0 }), { 236, 220, 180, 255 }, 0.3f);
            Part(sphere, At({ 0.06f, 0.17f, 0.17f }, { -0.22f, 0, 0 }), { 96, 62, 36, 255 }, 0);
            Part(sphere, At({ 0.06f, 0.17f, 0.17f }, { 0.22f, 0, 0 }), { 96, 62, 36, 255 }, 0);
            Part(cube, At({ 0.05f, 0.14f, 0.14f }, { 0, 0, 0 }), c, 1.5f);
            glows.push_back({ p, 0.75f, { c.r, c.g, c.b, 90 } });
            for (int i = 0; i < 3; ++i) {                     // sparkles rising
                float u = std::fmod(g.time * 0.7f + i / 3.0f, 1.0f);
                glows.push_back({ Vector3Add(p, { std::sin(i * 2.1f + g.time) * 0.25f, -0.2f + u * 0.9f, 0.1f }), 0.12f, { c.r, c.g, c.b, (unsigned char)(120 * (1 - u)) } });
            }
        }
        for (const auto& l : g.loot) {                       // gear on the ground: a tied leather pouch with a light beam in its rarity colour
            const Color c = items::RarityColor(l.it.rarity);
            const bool rest = l.vel.x == 0 && l.vel.y == 0;
            const float bob = rest ? 0.05f * std::sin(g.time * 2.2f + l.pos.x) : 0;
            Vector3 p = Vector3Add(W(l.pos.x, l.pos.y, 0.25f), { 0, 0.12f + bob, 0 });
            Matrix spin = MatrixRotateY(g.time * 0.9f + l.pos.x * 0.1f);
            auto At = [&](Vector3 sz, Vector3 off) { return MatrixMultiply(MatrixMultiply(MatrixScale(sz.x, sz.y, sz.z), MatrixTranslate(off.x, off.y, off.z)), MatrixMultiply(spin, MatrixTranslate(p.x, p.y, p.z))); };
            Part(sphere, At({ 0.26f, 0.22f, 0.26f }, { 0, 0, 0 }), { 120, 84, 50, 255 }, 0.0f);
            Part(sphere, At({ 0.12f, 0.08f, 0.12f }, { 0, 0.2f, 0 }), { 96, 66, 40, 255 }, 0.0f);
            Part(cube, At({ 0.2f, 0.035f, 0.2f }, { 0, 0.15f, 0 }), c, 1.6f);           // coloured tie
            Part(sphere, At({ 0.07f, 0.07f, 0.07f }, { 0, 0.29f, 0 }), c, 2.0f);
            glows.push_back({ p, 0.6f + 0.1f * l.it.rarity, { c.r, c.g, c.b, (unsigned char)(70 + 20 * l.it.rarity) } });
            const int beam = 2 + 2 * l.it.rarity;                // taller beams for better finds
            for (int k = 1; k <= beam; ++k)
                glows.push_back({ { p.x, p.y + k * 0.6f, p.z }, 0.32f + 0.03f * k, { c.r, c.g, c.b, (unsigned char)std::max(6, 52 - (44 / beam) * k) } });
            if (l.it.rarity >= items::R_RARE && FR(0, 1) < fdt * 8) glows.push_back({ { p.x + FR(-0.3f, 0.3f), p.y + FR(0, 1.2f), p.z }, 0.09f, { 255, 240, 190, 170 } });
        }
        for (size_t i = 0; i < g.lvl.climbs.size() && i < g.cacheOpen.size(); ++i) {   // treetop treasure: golden acorn in the nest + beacon
            if (g.cacheOpen[i]) continue;
            Vector3 c = W(g.lvl.climbs[i].cache.x, g.lvl.climbs[i].cache.y, -0.45f);
            if (std::fabs(c.x - cam.target.x) > 26) continue;
            float bob = 0.06f * std::sin(g.time * 2.2f);
            Vector3 a = { c.x, c.y + 0.42f + bob, c.z };
            Matrix spin = MatrixRotateY(g.time * 1.3f);
            Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(0.26f, 0.32f, 0.26f), spin), MatrixTranslate(a.x, a.y, a.z)), { 255, 196, 70, 255 }, 1.3f);
            Part(sphere, MatrixMultiply(MatrixMultiply(MatrixScale(0.3f, 0.13f, 0.3f), spin), MatrixTranslate(a.x, a.y + 0.14f, a.z)), { 120, 82, 44, 255 }, 0.0f);
            Part(cube, MatrixMultiply(MatrixMultiply(MatrixScale(0.03f, 0.1f, 0.03f), spin), MatrixTranslate(a.x, a.y + 0.25f, a.z)), { 90, 60, 34, 255 }, 0.0f);
            glows.push_back({ a, 0.8f, { 255, 210, 90, 110 } });
            for (int k = 1; k <= 7; ++k)                                       // soft light column you can see from the ground
                glows.push_back({ { a.x, a.y + k * 0.75f, a.z }, 0.5f + 0.05f * k, { 255, 220, 120, (unsigned char)(48 - 5 * k) } });
            if (FR(0, 1) < fdt * 6) glows.push_back({ { a.x + FR(-0.4f, 0.4f), a.y + FR(0, 1.0f), a.z }, 0.1f, { 255, 240, 160, 160 } });
        }
        for (size_t i = 0; i < g.aimArc.size(); i += 2) {    // bow trajectory preview: dotted arc, gold at full charge
            float u = (float)i / std::max<size_t>(1, g.aimArc.size());
            bool full = g.pl.charge >= 0.98f;
            Color c = full ? Color{ 255, 210, 90, (unsigned char)(255 * (1 - u * 0.7f)) } : Color{ 230, 240, 255, (unsigned char)(220 * (1 - u * 0.7f)) };
            glows.push_back({ W(g.aimArc[i].x, g.aimArc[i].y, 0.2f), full ? 0.12f : 0.09f, c });
        }
        if (g.pl.drawing && g.pl.charge > 0) {               // charge glow at the drawing hand
            Vector3 hp = W(g.pl.box.x + g.pl.box.w / 2 + g.pl.facing * 10.0f, g.pl.box.y + 12, 0.35f);
            float k = g.pl.charge;
            glows.push_back({ hp, 0.15f + 0.35f * k, { 255, (unsigned char)(220 - 30 * k), (unsigned char)(160 - 100 * k), (unsigned char)(60 + 140 * k) } });
            if (k >= 0.98f && FR(0, 1) < fdt * 30) SpawnFlame(hp, { FR(-0.6f, 0.6f), FR(0.2f, 1.0f), FR(-0.4f, 0.4f) }, FR(0.2f, 0.4f), 0.04f, 2);
        }
        for (const auto& a : g.arrows)                        // charged arrows leave a glowing streak
            if (!a.stuck && a.charge > 0.3f) glows.push_back({ W(a.pos.x, a.pos.y, 0.2f), 0.18f + 0.2f * a.charge, { 255, 220, 150, (unsigned char)(140 * a.charge) } });
        if (g.pl.castT > 0 && g.pl.castSpell >= 0) {          // casting flare at the hand
            Color c = SPELLS[g.pl.castSpell].col;
            float k = std::min(1.0f, g.pl.castT / 0.3f), rs = RankS(std::max(1, g.pl.spellRank[g.pl.castSpell]));
            Vector3 hp = W(g.pl.box.x + g.pl.box.w / 2 + g.pl.facing * 16.0f, g.pl.box.y + 14, 0.3f);
            glows.push_back({ hp, 0.55f * k * (0.7f + 0.3f * rs), { c.r, c.g, c.b, (unsigned char)(110 * k) } });
            if (rs > 1.0f) glows.push_back({ hp, 0.22f * k * rs, { 255, 255, 255, (unsigned char)(90 * k * (rs - 1)) } });   // empowered: white-hot centre
        }
    }
    if (night > 0.2f)                                     // shelf fungus glows faintly at night
        for (const auto& pg : platformGlows)
            if (std::fabs(pg.x - cam.target.x) < 20) glows.push_back({ pg, 0.5f, { 120, 230, 220, (unsigned char)(30 * night + 10 * std::sin(g.time * 2 + pg.x)) } });
    // ambient: fireflies at night / sunlit dust by day, pollen and seeds, ground mist, falling leaves
    Vector3 c = cam.target;
    const float wndA = Wind(g.time), ft = std::min(frameDt, 1.0f / 30);
    for (size_t i = 0; i < motes.size(); ++i) {
        Mote& m = motes[i];
        m.phase += ft;
        if (m.p.x < c.x - 14 || m.p.x > c.x + 14 || m.p.y < c.y - 8 || m.p.y > c.y + 9) {
            int s2 = (int)(m.phase * 1000);
            m.p = { c.x - 13 + 26 * H(s2, 1), c.y - 6 + 14 * H(s2, 2), -6 + 8 * H(s2, 3) };
        }
        m.p.x += (std::sin(m.phase * 0.7f + i) * 0.4f + std::sin(m.phase * 2.3f + i * 3) * 0.25f) * ft;
        m.p.y += std::cos(m.phase * 0.9f + i) * ft * 0.3f;
        if (region == 1) {                                    // caves: drifting glowing spores
            float b = 0.5f + 0.5f * std::sin(m.phase * 0.9f + i * 2.1f);
            glows.push_back({ m.p, 0.16f, { 120, 220, 255, (unsigned char)(15 + 60 * b) } });
            glows.push_back({ m.p, 0.04f, { 200, 245, 255, (unsigned char)(50 + 120 * b) } });
        } else if (region == 2 && under) {                    // catacombs: slow dust in the torchlight
            glows.push_back({ m.p, 0.04f, { 255, 220, 170, (unsigned char)(20 + 20 * std::sin(m.phase * 2 + i)) } });
        } else if (region == 2 && night > 0.3f) {             // the storm: no fireflies
        } else if (night > 0.3f) {                            // fireflies: wander and blink
            float b = std::pow(std::max(0.0f, std::sin(m.phase * 1.7f + i * 2.1f)), 8.0f);
            glows.push_back({ m.p, 0.22f, { 200, 255, 110, (unsigned char)(20 + 170 * b) } });
            glows.push_back({ m.p, 0.05f, { 240, 255, 200, (unsigned char)(60 + 195 * b) } });
        } else glows.push_back({ m.p, 0.05f, { 255, 245, 215, (unsigned char)(25 + 25 * std::sin(m.phase * 3)) } });   // dust specks in the light
    }
    if (pollen.empty())
        for (int i = 0; i < 110; ++i) pollen.push_back({ { c.x - 15 + 30 * H(i, 301), c.y - 6 + 13 * H(i, 302), -6 + 9 * H(i, 303) }, { 0, 0, 0 }, H(i, 304) * 6.28f });
    for (size_t i = 0; i < pollen.size(); ++i) {              // pollen and dandelion seeds riding the breeze
        Amb& a = pollen[i];
        a.ph += ft;
        a.v.x += (wndA * 0.5f - a.v.x) * ft * 0.8f + std::sin(a.ph * 1.3f + i) * 0.15f * ft;
        a.v.y = 0.05f * std::sin(a.ph * 0.8f + i) - 0.03f;
        a.p = Vector3Add(a.p, Vector3Scale(a.v, ft));
        if (a.p.x > c.x + 16 || a.p.x < c.x - 16 || a.p.y < c.y - 7 || a.p.y > c.y + 8) {
            int s2 = (int)(a.ph * 777) + (int)i;
            a.p = { a.p.x > c.x + 16 ? c.x - 15.5f : a.p.x < c.x - 16 ? c.x + 15.5f : c.x - 15 + 30 * H(s2, 1), c.y - 6 + 13 * H(s2, 2), -6 + 9 * H(s2, 3) };
        }
    }
    if (mist.empty())
        for (int i = 0; i < 28; ++i) mist.push_back({ { c.x - 16 + 32 * H(i, 311), 0, -3.5f + 4.5f * H(i, 312) }, { 0, 0, 0 }, H(i, 313) * 6.28f });
    for (size_t i = 0; i < mist.size(); ++i) {                // low mist drifting over the ground
        Amb& a = mist[i];
        a.ph += ft;
        a.p.x += (0.15f + wndA * 0.25f) * ft;
        if (a.p.x > c.x + 17) a.p.x = c.x - 17;
        if (a.p.x < c.x - 17) a.p.x = c.x + 17;
        float gy = GroundAt(g, a.p.x, a.p.z);
        a.p.y = (gy > -50 ? gy : c.y - 3) + 0.35f + 0.25f * std::sin(a.ph * 0.4f + i);
    }
    // falling leaves: textured, fluttering and tumbling, pushed by gusts, settle on the ground and fade
    auto Respawn = [&](LeafP& l, int i, bool anywhere) {
        const Color lc[6] = { { 206, 120, 44, 255 }, { 226, 176, 60, 255 }, { 128, 156, 62, 255 }, { 176, 74, 38, 255 }, { 236, 206, 90, 255 }, { 150, 100, 52, 255 } };
        int s2 = (int)(g.time * 977) + i * 31;
        l.p = { c.x - 16 + 32 * H(s2, 1), anywhere ? c.y - 6 + 15 * H(s2, 2) : c.y + 8.5f + 2 * H(s2, 2), -6.5f + 9.5f * H(s2, 3) };
        l.v = { 0, -0.5f, 0 }; l.ang = { H(s2, 4) * 6.28f, H(s2, 5) * 6.28f, H(s2, 6) * 6.28f };
        l.spin = { 1.5f + 3.0f * H(s2, 7), 0.8f + 2.0f * H(s2, 8), 1.0f + 2.5f * H(s2, 9) };
        l.c = lc[(int)(H(s2, 10) * 6) % 6]; l.size = 0.09f + 0.07f * H(s2, 11); l.phase = H(s2, 12) * 6.28f; l.down = false; l.settle = 0;
    };
    if (fall.empty()) { fall.resize(150); for (int i = 0; i < 150; ++i) Respawn(fall[i], i, true); }
    for (size_t i = 0; i < fall.size(); ++i) {
        LeafP& l = fall[i];
        if (l.down) { l.settle += ft; if (l.settle > 8 || std::fabs(l.p.x - c.x) > 18) Respawn(l, (int)i, false); continue; }
        l.phase += ft;
        float flutter = std::sin(l.phase * 2.4f);                 // side-to-side pendulum glide with a sinking swoop
        l.v.x += ((wndA * 0.9f + flutter * 0.7f) - l.v.x) * ft * 2.5f;
        l.v.y += ((-0.45f - 0.35f * std::fabs(std::cos(l.phase * 2.4f))) - l.v.y) * ft * 3.0f;
        l.v.z = std::cos(l.phase * 1.3f + i) * 0.25f;
        l.p = Vector3Add(l.p, Vector3Scale(l.v, ft));
        l.ang = Vector3Add(l.ang, Vector3Scale(l.spin, ft * (0.6f + 0.6f * std::fabs(flutter) + wndA * 0.3f)));
        float gy = GroundAt(g, l.p.x, l.p.z);
        if (gy > -50 && l.p.y <= gy + 0.02f) { l.down = true; l.p.y = gy + 0.012f + 0.002f * (i % 5); l.ang = { PI / 2, l.ang.y, 0 }; }
        else if (l.p.y < c.y - 8 || std::fabs(l.p.x - c.x) > 18) Respawn(l, (int)i, false);
    }
    // butterflies by day
    if (night < 0.5f && g.state != State::Title)
        for (int i = 0; i < 5; ++i) {
            float t = g.time + i * 7.3f;
            Vector3 p = { c.x - 8 + i * 4.0f + std::sin(t * 0.6f) * 2.5f, c.y - 1.0f + std::sin(t * 1.3f + i) * 0.6f, -2.5f + std::cos(t * 0.45f + i) * 1.8f };
            float flap = std::sin(t * 22) * 1.1f;
            const Color wc[3] = { { 250, 250, 240, 255 }, { 250, 210, 60, 255 }, { 90, 150, 255, 255 } };
            for (int w = -1; w <= 1; w += 2) {
                Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixTranslate(0, 0, w * 0.06f), MatrixScale(0.1f, 0.01f, 1)), MatrixRotateX(w * flap)),
                                          MatrixMultiply(MatrixRotateY(t), MatrixTranslate(p.x, p.y, p.z)));
                Part(cube, MatrixMultiply(MatrixScale(1, 1, 0.12f), m), wc[i % 3], 0.4f);
            }
        }
    // mist rising out of the pits
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    for (const auto& pt : pits) {
        if (pt.x1 < c.x - 16 || pt.x0 > c.x + 16) continue;
        for (int l = 0; l < 10; ++l) {                    // soft drifting fog puffs that thicken with depth
            float u = H((int)(pt.x0 * 10), l, 160);
            float y = pt.y - 1.4f - 4.5f * H((int)(pt.x0 * 10), l, 161) + 0.15f * std::sin(g.time * 0.6f + l);
            float x = pt.x0 + (pt.x1 - pt.x0) * u + 0.25f * std::sin(g.time * 0.3f + l * 1.7f);
            float z = ZB + 0.8f + (ZF - ZB - 1.0f) * H((int)(pt.x0 * 10), l, 162);
            unsigned char a = (unsigned char)(26 + 30 * std::min(1.0f, (pt.y - y) / 5.0f));
            Color mc = under ? Color{ 70, 130, 170, (unsigned char)(a * 1.3f) }          // cold chasm mist
                                   : Color{ (unsigned char)(fogCol.x * 230), (unsigned char)(fogCol.y * 230), (unsigned char)(fogCol.z * 230), a };
            DrawBillboard(cam, fireTex, { x, y, z }, 1.6f + 1.2f * H((int)(pt.x0 * 10), l, 163), mc);
        }
    }
    rlEnableDepthMask();

    // smoke (alpha blended, darkens what is behind it)
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    auto Flat = [&](Texture2D tex, Vector3 ctr, Vector3 ax, Vector3 ay, Color col) {   // textured quad spanned by two axes
        rlSetTexture(tex.id);
        rlBegin(RL_QUADS);
        rlColor4ub(col.r, col.g, col.b, col.a);
        rlTexCoord2f(0, 0); rlVertex3f(ctr.x - ax.x - ay.x, ctr.y - ax.y - ay.y, ctr.z - ax.z - ay.z);
        rlTexCoord2f(0, 1); rlVertex3f(ctr.x - ax.x + ay.x, ctr.y - ax.y + ay.y, ctr.z - ax.z + ay.z);
        rlTexCoord2f(1, 1); rlVertex3f(ctr.x + ax.x + ay.x, ctr.y + ax.y + ay.y, ctr.z + ax.z + ay.z);
        rlTexCoord2f(1, 0); rlVertex3f(ctr.x + ax.x - ay.x, ctr.y + ax.y - ay.y, ctr.z + ax.z - ay.z);
        rlEnd();
        rlSetTexture(0);
    };
    for (const auto& fr : frosts) {                      // frost on the grass, melting away
        unsigned char a = (unsigned char)(170 * std::min(1.0f, fr.age * 6) * std::min(1.0f, (7 - fr.age) / 3));
        Flat(fireTex, fr.p, { fr.r, 0, 0 }, { 0, 0, fr.r * 0.7f }, { 225, 240, 255, a });
    }
    for (const auto& sc : scorches) {                    // scorch marks on the ground, fading over 30 s
        unsigned char a = (unsigned char)(180 * std::min(1.0f, (30 - sc.age) / 8));
        Flat(fireTex, sc.p, { sc.r, 0, 0 }, { 0, 0, sc.r * 0.7f }, { 22, 16, 12, a });
    }
    const float dayK = 1.0f - night;
    for (const auto& m : mist) {
        unsigned char a = (unsigned char)(14 + 22 * night);
        DrawBillboard(cam, fireTex, m.p, 3.2f + 1.2f * std::sin(m.ph * 0.3f), { (unsigned char)(fogCol.x * 255), (unsigned char)(fogCol.y * 255), (unsigned char)(fogCol.z * 255), a });
    }
    if (region == 0 || (region == 2 && !under)) for (const auto& a : pollen)
        DrawBillboard(cam, glowTex, a.p, 0.07f + 0.03f * std::sin(a.ph * 4), { 255, 255, 240, (unsigned char)(60 + 120 * dayK) });
    for (const auto& q : g.parts) {                      // gameplay bursts as soft glowing puffs
        float life = std::clamp(q.life / q.maxLife, 0.0f, 1.0f);
        Vector3 p = W(q.pos.x, q.pos.y, (H((int)(q.maxLife * 1000), 3) - 0.5f) * 0.8f);
        Color col = q.col; col.a = (unsigned char)(230 * life);
        DrawBillboard(cam, glowTex, p, q.size / world::TILE * 4.0f * (0.6f + 0.4f * life), col);
    }
    for (const auto& q : fire) {
        float t = q.age / q.life;
        if (q.type == 1) {
            float sz = q.size * (0.6f + 1.8f * t);
            unsigned char a = (unsigned char)(170 * std::min(1.0f, t * 6) * std::pow(1 - t, 1.3f));
            unsigned char gcol = (unsigned char)(48 + 50 * t);                       // sooty near the fire, paler as it spreads
            DrawBillboard(cam, fireTex, q.p, sz, { gcol, (unsigned char)(gcol - 4), (unsigned char)(gcol - 8), a });
        } else if (q.type == 5) {
            Color c5 = q.c; c5.a = (unsigned char)(120 * std::min(1.0f, t * 6) * (1 - t));
            DrawBillboard(cam, fireTex, q.p, q.size * (1.0f + 1.3f * t), c5);
        } else if (q.type == 6) {
            Color c6 = q.c; c6.a = (unsigned char)(235 * (1 - t * t * t));
            DrawBillboard(cam, glowTex, q.p, q.size * 1.6f, c6);
        } else if (q.type == 8) {
            DrawBillboard(cam, glowTex, q.p, q.size * 1.8f, { 250, 252, 255, (unsigned char)(230 * std::min(1.0f, (q.life - q.age) * 2)) });
        } else if (q.type == 7) {
            Color c7 = q.c; c7.a = (unsigned char)(200 * std::min(1.0f, t * 5) * (1 - t));
            DrawBillboard(cam, glowTex, q.p, q.size * (1.4f - 0.6f * t), c7);
        }
    }
    if (region == 0) for (const auto& l : fall) {        // leaves: lit by how much they face the sun, glow when backlit
        Matrix r = MatrixRotateXYZ(l.ang);
        Vector3 ax = Vector3Transform({ l.size, 0, 0 }, r), ay = Vector3Transform({ 0, l.size * 0.55f, 0 }, r), n = Vector3Transform({ 0, 0, 1 }, r);
        float facing = Vector3DotProduct(n, Vector3Negate(sunDir));
        float lit = (0.5f + 0.5f * std::fabs(facing)) * (0.45f + 0.55f * dayK);
        Color col = Shade(l.c, lit * 1.1f);
        col.a = l.down ? (unsigned char)(255 * std::clamp((8 - l.settle) / 2, 0.0f, 1.0f)) : 255;
        Flat(leafOneTex, l.p, ax, ay, col);
    }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();

    // additive pass: fire, glows + slash trails (already queued in the batch)
    BeginBlendMode(BLEND_ADDITIVE);
    rlDrawRenderBatchActive();
    {                                                    // Frost Nova rune circle: grows under the caster during the wind-up, flashes on release
        rlDisableBackfaceCulling();
        auto Rune = [&](Vector3 c, float r, float rot, Color col) {
            const float zs = std::min(0.75f, 0.95f / std::max(r, 0.01f));     // flattened in depth so it stays on the walkway
            Flat(runeTex, { c.x, c.y + 0.03f, c.z - 0.1f }, { std::cos(rot) * r, 0, std::sin(rot) * r * zs }, { -std::sin(rot) * r, 0, std::cos(rot) * r * zs }, col);
        };
        if (g.pl.castSpell == SP_FROST && g.pl.castT > 0.28f) {
            float k = (0.5f - g.pl.castT) / 0.22f;
            Rune(W(g.pl.box.x + g.pl.box.w / 2, g.pl.box.y + g.pl.box.h, 0), 0.5f + 0.9f * k, g.time * 1.5f, { 140, 210, 255, (unsigned char)(120 + 100 * k) });
        }
        for (const auto& nv : novas)
            if (nv.age < 1.4f) { Color rc = { 150, 220, 255, (unsigned char)(255 * (1 - nv.age / 1.4f)) }; Rune(nv.p, nv.r * (1.0f + 0.12f * nv.age), g.time * 0.8f, rc); Rune(nv.p, nv.r * (1.0f + 0.12f * nv.age), g.time * 0.8f, rc); }
        rlDrawRenderBatchActive();
        rlEnableBackfaceCulling();
    }
    for (const auto& q : fire) {                         // flame colour ramp: white-hot -> yellow -> orange -> deep red, fading
        if (q.type == 1) continue;
        float t = q.age / q.life;
        if (q.type == 2) { DrawBillboard(cam, glowTex, q.p, q.size * 2.2f, { 255, 220, 140, (unsigned char)(255 * (1 - t)) }); continue; }
        if (q.type == 3) {                               // embers flicker and cool from yellow to deep red
            float fl = 0.7f + 0.3f * std::sin(q.age * 40 + q.rot * 10);
            DrawBillboard(cam, glowTex, q.p, q.size * 2.0f, { 255, (unsigned char)(200 - 130 * t), (unsigned char)(80 - 60 * t), (unsigned char)(255 * (1 - t) * fl) });
            continue;
        }
        if (q.type > 3) continue;
        Color c;
        auto L3 = [](Color a, Color b, float u) { return Color{ (unsigned char)(a.r + (b.r - a.r) * u), (unsigned char)(a.g + (b.g - a.g) * u), (unsigned char)(a.b + (b.b - a.b) * u), 255 }; };
        if (t < 0.08f) c = L3({ 255, 236, 190, 255 }, { 255, 180, 70, 255 }, t / 0.08f);
        else if (t < 0.4f) c = L3({ 255, 180, 70, 255 }, { 255, 100, 22, 255 }, (t - 0.08f) / 0.32f);
        else c = L3({ 255, 100, 22, 255 }, { 120, 24, 6, 255 }, (t - 0.4f) / 0.6f);
        c.a = (unsigned char)(140 * std::pow(1 - t, 1.4f));
        float sz = q.size * (0.75f + 0.5f * std::sin(t * 3.1416f));
        DrawBillboard(cam, fireTex, q.p, sz, c);
    }
    DrawSoulFx(g);
    for (const auto& gl : glows) {                       // soft camera-facing halos (no visible sphere edges)
        Color c = gl.c;
        c.a = (unsigned char)std::min(255, c.a * 2);
        DrawBillboard(cam, glowTex, gl.p, gl.r * 2.6f, c);
    }
    for (const auto& t : trails) DrawTriangle3D(t.a, t.b, t.c, t.col);
    rlDrawRenderBatchActive();
    EndBlendMode();
    rlEnableDepthMask();
    glows.clear();
    trails.clear();
}
