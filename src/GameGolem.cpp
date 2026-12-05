// Hollowroot - Crystal Golem (cave sinkhole boss): spawn, AI, shockwaves, thrown rocks
#include "GameInternal.h"

// ---------------------------------------------------------------- Crystal Golem (cave sinkhole boss)
// Sleeps on the lair floor until the hero comes down. Slow; slams the ground (shockwaves run along the floor both ways -
// jump them), hurls crystal shards, punches up close. Its stone hide takes 35% damage; after a slam its crystal core is
// exposed for a moment (125% damage). Below half health it enrages: faster, and slams send a second pair of waves.
void Game::SpawnGolem() {
    const auto& L = lvl.lair;
    Enemy e;
    e.kind = 4;
    e.form = std::clamp(world::RegionStep(depth), 0, 2);
    const float th = rpg::Threat(depth, pl.level), m = rpg::EnemyMult(th);
    e.scale = 1.0f + 0.08f * e.form;
    const float w = 60 * e.scale, h = 84 * e.scale;
    const float cx = (L.x0 + L.x1 + 1) * 0.5f * TILE + 3 * TILE;
    e.box = { cx - w / 2, L.floorRow * (float)TILE - h, w, h };
    e.maxHp = e.hp = (650.0f + 220.0f * e.form) * m;                 // balance 2026-12-03: much tougher (was 260 + 100 per form)
    e.dmg = (19.0f + 5.0f * e.form) * rpg::EnemyHitMult(th);
    e.speed = 46 + 6 * e.form;
    e.xp = rpg::EnemyXp(160 + 60 * e.form, depth, pl.level);
    e.facing = -1;
    e.home = 0;                                                // asleep
    e.ai = Enemy::Patrol;
    e.uid = ++uidNext;
    enemies.push_back(e);
}

void Game::UpdateGolem(Enemy& e, float dt) {
    const auto& L = lvl.lair;
    const Vec pc = Center(pl.box), ec = Center(e.box);
    e.vel.y = std::min(e.vel.y + GRAVITY * dt, MAX_FALL);
    e.freezeT = std::min(e.freezeT, 0.6f); e.rootT = 0; e.stunT = std::min(e.stunT, 0.5f);   // bosses shake off control quickly
    e.bt = std::max(0.0f, e.bt - dt);                         // core exposed
    const int pcol = (int)(pc.x / TILE);
    const bool heroIn = pcol >= L.x0 && pcol <= L.x1 && pl.box.y + pl.box.h > (L.bankRow + 5) * (float)TILE;
    if (e.home == 0) {
        e.vel.x = 0;
        if (heroIn && state == State::Playing) {
            e.home = 1; e.bcd = 1.2f;
            Notice("The Crystal Golem awakens!", { 150, 230, 255, 255 });
            Sfx("explode_big", ec, 0.7f, 0.5f); Sfx("rock_smash", ec, 0.9f, 0.6f);
            shake = std::max(shake, 0.35f);
        }
        world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, false);
        return;
    }
    const bool rage = e.hp < e.maxHp * 0.5f;
    const bool held = e.freezeT > 0 || e.stunT > 0;
    const float dx = pc.x - ec.x, adx = std::fabs(dx);
    const int toward = dx < 0 ? -1 : 1;
    auto Slam = [&](float delay) {
        Shock w; w.pos = { ec.x, e.box.y + e.box.h }; w.dmg = e.dmg * 0.9f; w.speed = rage ? 300.0f : 250.0f; w.life = 2.4f;
        if (delay > 0) { w.life += delay; w.speed *= 0.85f; }
        w.dir = -1; shocks.push_back(w); w.dir = 1; shocks.push_back(w);
    };
    // Advance a pending echo before handling impacts, so its clock starts on the slam frame.
    if (e.orbitA > 0) {
        float previous = e.orbitA;
        e.orbitA -= dt;
        if (previous > 0.38f && e.orbitA <= 0.38f) Sfx("rock_smash", ec, 0.78f, 0.5f);
        if (e.orbitA <= 0) {
            Slam(0);
            Sfx("explode", { ec.x, e.box.y + e.box.h }, 0.8f, 0.6f);
            shake = std::max(shake, 0.3f);
        }
    }
    if (held) e.vel.x = 0;
    else if (e.ai == Enemy::Windup) {
        e.vel.x = 0;
        if (e.bstate == 3 && !e.shardAimLocked && e.aiT <= GolemAimLead) {
            e.shardTarget = pc;
            e.shardTargetVx = pl.vel.x;
            e.shardAimLocked = true;
            Sfx("orb", ec, 0.85f, 1.45f);
        }
        if (e.aiT <= 0) {
            if (e.bstate == 1) {                                  // SLAM
                Slam(0);
                if (rage) e.orbitA = GolemEchoDelay;                        // a second pair follows
                Sfx("explode_big", { ec.x, e.box.y + e.box.h }, 0.9f, 0.6f); Sfx("rock_smash", ec, 1.0f, 0.5f);
                Event(EV_LAND, { ec.x, e.box.y + e.box.h }, 1600);
                Burst({ ec.x, e.box.y + e.box.h }, { 140, 150, 170, 255 }, 20, 260);
                shake = std::max(shake, 0.45f);
                e.bt = rage ? 1.2f : 1.6f;                        // the core cracks open (shorter window: was 2.4 / 1.8 s)
                Text({ ec.x, e.box.y - 24 }, "CORE EXPOSED!", { 120, 240, 255, 255 });
                e.ai = Enemy::Recover; e.aiT = 1.1f; e.bcd = rage ? 1.0f : 1.6f;
            } else if (e.bstate == 3) {                           // SHARDS: a fan of three crystal lumps lobbed at the hero
                for (int k = -1; k <= 1; ++k) {
                    Vec hand = { ec.x + e.facing * 30.0f * e.scale, e.box.y + 10 };
                    float T = std::clamp(std::fabs(e.shardTarget.x - ec.x) / 330.0f, 0.45f, 1.1f) + 0.12f * k;
                    Vec tgt = { e.shardTarget.x + k * 46.0f + e.shardTargetVx * T * 0.3f, e.shardTarget.y };
                    Rock r; r.pos = hand; r.dmg = e.dmg * 0.7f; r.type = 2;
                    r.vel = { (tgt.x - hand.x) / T, (tgt.y - hand.y) / T - 0.5f * 760.0f * T };
                    r.spin = rng.Float(-8, 8);
                    rocks.push_back(r);
                }
                Sfx("shatter", ec, 0.8f, 0.8f); Sfx("throw", ec, 0.8f, 0.6f);
                e.ai = Enemy::Recover; e.aiT = 0.6f; e.bcd = rage ? 1.0f : 1.5f;
            } else {                                              // PUNCH
                Box fist{ e.facing > 0 ? e.box.x + e.box.w - 10 : e.box.x - 62 * e.scale + 10, e.box.y + e.box.h * 0.25f, 62 * e.scale, e.box.h * 0.6f };
                Sfx("swing", ec, 0.9f, 0.5f);
                if (Overlap(fist, pl.box) && pl.rollT <= 0) { DamagePlayer(e.dmg * 1.3f, (float)e.facing); pl.vel.x = e.facing * 380.0f; }
                e.ai = Enemy::Recover; e.aiT = 0.55f; e.bcd = rage ? 0.7f : 1.1f;
            }
        }
    } else if (e.ai == Enemy::Recover) {
        e.vel.x = 0;
        if (e.aiT <= 0) e.ai = Enemy::Chase;
    } else {
        e.ai = Enemy::Chase;
        e.facing = toward;
        e.bcd -= dt;
        const float spd = e.speed * (rage ? 1.4f : 1.0f) * (e.slowT > 0 ? 0.6f : 1.0f);
        e.vel.x = adx > 70 ? toward * spd : 0;
        if (e.bcd <= 0 && e.onGround) {
            e.ai = Enemy::Windup; e.vel.x = 0;
            if (adx < 95 && std::fabs(pc.y - ec.y) < 70 && rng.Chance(0.55f)) { e.bstate = 4; e.aiT = rage ? 0.45f : 0.6f; }
            else if (adx < 95 || rng.Chance(0.55f)) { e.bstate = 1; e.aiT = rage ? 0.75f : 0.95f; Sfx("rock_smash", ec, 0.6f, 0.4f); }
            else {
                bool firstThrow = e.shardWindup == 0;
                e.shardWindup = firstThrow ? 1.0f : rage ? 0.55f : 0.7f;
                e.bstate = 3;
                e.aiT = e.shardWindup;
                e.shardAimLocked = false;
                Sfx("orb", ec, 0.75f, 0.85f);
                if (firstThrow) Notice("Swing to shatter crystals, or roll through them.", { 166, 235, 255, 255 });
            }
        }
    }
    world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, false);
    if (Overlap(e.box, pl.box) && pl.rollT <= 0 && pl.invuln <= 0) DamagePlayer(e.dmg * 0.5f, (float)toward);   // walking into it
    e.lastHitT += dt;
}

void Game::UpdateShocks(float dt) {
    const auto& L = lvl.lair;
    for (auto& w : shocks) {
        w.life -= dt;
        w.pos.x += w.dir * w.speed * dt;
        const int col = (int)(w.pos.x / TILE);
        if (w.life <= 0 || (L.on && (col < L.x0 || col > L.x1))) { w.alive = false; continue; }
        if (!L.on || col < L.x0 || col > L.x1) {                  // outside the lair: a wave runs along the ground and dies at an edge or a step
            const int row = col >= 0 && col < lvl.w ? lvl.surf[col] : -1;
            if (row < 0 || std::fabs(row * (float)TILE - w.pos.y) > 10) { w.alive = false; continue; }
        }
        if (!w.hit && pl.onGround && std::fabs(Center(pl.box).x - w.pos.x) < 20 && std::fabs(pl.box.y + pl.box.h - w.pos.y) < 20 && pl.rollT <= 0) {
            w.hit = true;
            DamagePlayer(w.dmg, w.dir);
        }
        if (rng.Chance(dt * 30)) Burst(w.pos, { 140, 150, 170, 255 }, 1, 120);
    }
    shocks.erase(std::remove_if(shocks.begin(), shocks.end(), [](const Shock& w) { return !w.alive; }), shocks.end());
}

void Game::UpdateRocks(float dt) {
    const Player& p = pl;
    // a sword swing in its active frames smashes rocks out of the air
    Box swing{};
    bool swinging = false;
    if (p.attackT > 0) {
        float w = p.combo == 3 ? 52.0f : 42.0f, h = 44.0f;
        swing = { p.facing > 0 ? p.box.x + p.box.w - 6 : p.box.x - w + 6, p.box.y + p.box.h / 2 - h / 2 - 4, w, h };
        swinging = true;
    }
    for (auto& r : rocks) {
        r.life -= dt;
        if (r.range > 0) r.fade = RangeFalloff(Dist(r.pos, r.origin), r.range);   // renderer dims far-flown fireballs
        if(r.type!=WizardFireball) r.vel.y += (r.type == 1 ? ROCK_G * 0.3f : ROCK_G) * dt;
        r.pos.x += r.vel.x * dt; r.pos.y += r.vel.y * dt;
        const int tx = (int)(r.pos.x / TILE), ty = (int)(r.pos.y / TILE);
        Box rb{ r.pos.x - 5, r.pos.y - 5, 10, 10 };
        bool smash = false;
        if (r.type!=WizardFireball && swinging && Overlap(swing, rb)) { smash = true; Text({ r.pos.x, r.pos.y - 10 }, "SMASH!", { 230, 220, 200, 255 }); hitStop = std::max(hitStop, 0.03f); }
        else if (Overlap(rb, p.box) && p.rollT <= 0) { DamagePlayer(r.dmg * RangeFalloff(Dist(r.pos, r.origin), r.range), r.vel.x < 0 ? -1.0f : 1.0f); smash = true; }   // long throws hit softer
        else if (lvl.IsSolid(tx, ty) || (lvl.At(tx, ty) == world::Platform && r.vel.y > 0 && r.pos.y - ty * TILE < 10) || r.life <= 0 || r.pos.y > lvl.PixelH()) smash = true;
        if (smash) {
            r.alive = false;
            if (r.type == WizardFireball) {
                Burst(r.pos,{255,156,52,255},7,82);
                Sfx("fire_cast",r.pos,.32f,.78f);
                continue;
            }
            if (r.type == 1) { Sfx("arrow_wood", r.pos, 0.7f, 0.8f); Burst(r.pos, { 120, 96, 70, 255 }, 6, 120); }
            else if (r.type == 2) { Sfx("shatter", r.pos, 0.6f, 1.2f); Burst(r.pos, { 130, 230, 255, 255 }, 10, 160); }
            else { Sfx("rock_smash", r.pos, 0.75f); Burst(r.pos, { 130, 124, 112, 255 }, 8, 140); }
            Event(EV_BREAK, r.pos, r.vel.x, { 130, 124, 112, 255 });
        }
    }
    rocks.erase(std::remove_if(rocks.begin(), rocks.end(), [](const Rock& r) { return !r.alive; }), rocks.end());
}
