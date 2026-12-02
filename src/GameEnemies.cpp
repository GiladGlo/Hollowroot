// Hollowroot - waves, enemy spawning/AI (wolves, goblins, birds, golem), targeting, enemy damage
#include "GameInternal.h"

// ---------------------------------------------------------------- enemies

void Game::UpdateWaves() {
    float pcx = Center(pl.box).x;
    for (size_t i = 0; i < lvl.spawns.size(); ++i) {
        if (waveDone[i] || std::fabs(pcx - lvl.spawns[i].x) > 260) continue;
        waveDone[i] = true;
        threat = rpg::Threat(depth, pl.level);
        int n = rpg::WaveSize(threat), front = (n + 1) / 2;
        float away = lvl.spawns[i].x >= pcx ? 1.0f : -1.0f;
        if (world::Ruins(depth)) {                             // Ruins Deep: one or two heavies lead a thinned-out pack (about half the usual numbers)
            n = std::max(2, n / 2); front = (n + 1) / 2;
            const int heavyKind = world::Underground(depth) ? 6 : 5;
            const int heavies = (world::RegionStep(depth) == 2 || (threat >= 11 && rng.Chance(0.35f))) && i % 2 == 1 ? 2 : 1;
            for (int k = 0; k < heavies; ++k) SpawnHeavy(lvl.spawns[i].x + away * (150 + 120 * k), threat, heavyKind);
        }
        int goblins = 0;                                       // some of the front group are goblins that hang back and throw rocks
        const float gobChance = std::min(0.45f, 0.22f + 0.06f * depth);
        for (int k = 0; k < front; ++k) {
            if (goblins < 2 && rng.Chance(gobChance)) { SpawnGoblin(lvl.spawns[i].x + away * (110 + k * 34), threat); ++goblins; }
            else SpawnWolf(lvl.spawns[i].x + away * (40 + k * 30), threat);
        }
        for (int k = front; k < n; ++k) SpawnWolf(pcx - away * (360 + (k - front) * 30), threat);   // flankers
        Text({ pcx, pl.box.y - 30 }, n - front > 0 ? "AMBUSH!" : "", { 255, 120, 60, 255 });
        Sfx("howl", lvl.spawns[i], 0.7f, 0.95f + 0.1f * rng.Float());
    }
}

void Game::SpawnWolf(float x, float th) {
    if (enemies.size() >= 60) return;
    int col = (int)(x / TILE), found = col;
    if (col < 1 || col >= lvl.w - 1) return;
    while (col < lvl.w - 2 && (lvl.IsLava(col) || lvl.InLair(col))) ++col;
    float gy = lvl.GroundYNear(col, &found);
    if (gy < 0) return;
    Enemy e;
    e.kind = world::Underground(depth) ? 2 : 0;               // underground (caves, catacombs): spiders instead of wolves
    e.form = 0;
    if (th >= 8 && rng.Chance(rpg::EvolvedChance(th) * 0.4f)) e.form = 2;
    else if (rng.Chance(rpg::EvolvedChance(th))) e.form = 1;
    e.elite = rng.Chance(rpg::EliteChance(th));
    const FormDef& d = Form(e);
    float m = rpg::EnemyMult(th);
    e.scale = d.scale * (e.elite ? 1.1f : 1.0f);
    if (e.kind == 2) e.box = { found * (float)TILE + 16 - 16 * e.scale, gy - 16 * e.scale, 32 * e.scale, 16 * e.scale };   // low and wide
    else e.box = { found * (float)TILE + 16 - 15 * e.scale, gy - 20 * e.scale, 30 * e.scale, 20 * e.scale };
    e.maxHp = e.hp = d.hp * m * (e.elite ? 1.8f : 1.0f);
    e.dmg = d.dmg * rpg::EnemyHitMult(th) * (e.kind == 0 ? 1.0f - 0.2f * EarlyEase() : 1.0f) * RegularHit();   // balance: softer wolves at depths 1-3, harder hits from 4
    e.speed = d.speed * (e.elite ? 1.15f : 1.0f);
    e.xp = rpg::EnemyXp(d.xp * (e.elite ? 3 : 1), depth, pl.level);
    e.homeX = e.box.x;
    e.ai = Enemy::Chase;
    e.facing = Center(pl.box).x < e.box.x ? -1 : 1;
    e.uid = ++uidNext;
    enemies.push_back(e);
    Burst(Center(e.box), { 90, 80, 70, 255 }, 6, 60);
}

void Game::SpawnGoblin(float x, float th) {
    if (enemies.size() >= 60) return;
    int col = (int)(x / TILE), found = col;
    if (col < 1 || col >= lvl.w - 1) return;
    while (col < lvl.w - 2 && (lvl.IsLava(col) || lvl.InLair(col))) ++col;
    float gy = lvl.GroundYNear(col, &found);
    if (gy < 0) return;
    Enemy e;
    e.kind = world::Underground(depth) ? 3 : 1;               // underground: lizard men instead of goblins
    e.form = 0;
    if (th >= 8 && rng.Chance(rpg::EvolvedChance(th) * 0.4f)) e.form = 2;
    else if (rng.Chance(rpg::EvolvedChance(th))) e.form = 1;
    e.elite = rng.Chance(rpg::EliteChance(th));
    const FormDef& d = Form(e);
    float m = rpg::EnemyMult(th);
    e.scale = d.scale * (e.elite ? 1.1f : 1.0f);
    if (e.kind == 3) e.box = { found * (float)TILE + 16 - 12 * e.scale, gy - 48 * e.scale, 24 * e.scale, 48 * e.scale };   // hero-sized
    else e.box = { found * (float)TILE + 16 - 11 * e.scale, gy - 34 * e.scale, 22 * e.scale, 34 * e.scale };
    e.maxHp = e.hp = d.hp * m * (e.elite ? 1.8f : 1.0f);
    e.dmg = d.dmg * rpg::EnemyHitMult(th) * RegularHit();
    e.speed = d.speed;
    e.xp = rpg::EnemyXp(d.xp * (e.elite ? 3 : 1), depth, pl.level);
    e.homeX = e.box.x;
    e.ai = Enemy::Patrol;
    e.throwCd = rng.Float(0.6f, 1.6f);
    e.facing = Center(pl.box).x < e.box.x ? -1 : 1;
    e.uid = ++uidNext;
    enemies.push_back(e);
    Burst(Center(e.box), { 90, 110, 70, 255 }, 6, 60);
}

// Goblin: slow, keeps 120-260 px from the hero, winds up and lobs a rock in an arc; backs off when crowded;
// never walks off a ledge. Sword swings can smash rocks out of the air; rolling dodges them.
void Game::UpdateGoblin(Enemy& e, float dt) {
    const Vec pc = Center(pl.box), ec = Center(e.box);
    const bool held = e.freezeT > 0 || e.rootT > 0 || e.stunT > 0;
    e.vel.y = std::min(e.vel.y + GRAVITY * dt, MAX_FALL);
    const float dx = pc.x - ec.x, adx = std::fabs(dx);
    const bool sees = adx < 380 && std::fabs(pc.y - ec.y) < 240 && state == State::Playing;
    const int toward = dx < 0 ? -1 : 1;
    e.throwCd -= dt * (e.slowT > 0 ? 0.5f : 1.0f);
    if (held) { e.vel.x = 0; if (e.ai == Enemy::Windup) { e.ai = Enemy::Recover; e.aiT = 0.3f; } }
    else if (e.hurtT > 0.06f) e.vel.x *= std::max(0.0f, 1.0f - 6 * dt);           // knocked back
    else if (e.ai == Enemy::Windup) {
        e.vel.x = 0; e.facing = toward;
        if (e.aiT <= 0 && e.kind == 3 && e.bstate == 1) {          // lizard man: spear thrust at close range
            Box tip{ e.facing > 0 ? e.box.x + e.box.w - 4 : e.box.x - 46 * e.scale + 4, e.box.y + e.box.h * 0.25f, 46 * e.scale, e.box.h * 0.4f };
            if (Overlap(tip, pl.box) && pl.rollT <= 0) DamagePlayer(e.dmg * 1.15f, (float)e.facing);
            Sfx("swing", ec, 0.6f, 0.8f);
            e.ai = Enemy::Recover; e.aiT = 0.45f; e.bstate = 0;
            e.throwCd = std::max(e.throwCd, 0.8f);
        } else if (e.aiT <= 0 && e.kind == 3) {                    // lizard man: a flat, fast spear throw
            Vec hand = { ec.x + e.facing * 10.0f * e.scale, e.box.y + e.box.h * 0.2f };
            const float G = ROCK_G * 0.3f;
            float T = std::clamp(adx / 430.0f, 0.25f, 0.85f);
            Vec tgt = { pc.x + pl.vel.x * T * 0.4f + rng.Float(-10, 10), pc.y - 4 };
            Rock r; r.pos = hand; r.dmg = e.dmg; r.type = 1;
            r.vel = { (tgt.x - hand.x) / T, (tgt.y - hand.y) / T - 0.5f * G * T };
            rocks.push_back(r);
            Sfx("throw", hand, 0.75f, 0.8f);
            e.ai = Enemy::Recover; e.aiT = 0.5f;
            e.throwCd = rng.Float(2.0f, 2.8f) - 0.3f * e.form;
        } else if (e.aiT <= 0) {                                  // release: a ballistic lob at where the hero will be
            Vec hand = { ec.x + e.facing * 8.0f * e.scale, e.box.y + 2 };
            float T = std::clamp(adx / 230.0f, 0.5f, 1.25f);
            Vec tgt = { pc.x + pl.vel.x * T * 0.5f + rng.Float(-14, 14), pc.y };
            Rock r; r.pos = hand; r.dmg = e.dmg;
            r.vel = { (tgt.x - hand.x) / T, (tgt.y - hand.y) / T - 0.5f * ROCK_G * T };
            r.spin = rng.Float(-12, 12);
            rocks.push_back(r);
            Sfx("throw", hand, 0.7f);
            e.ai = Enemy::Recover; e.aiT = 0.4f;
            e.throwCd = rng.Float(1.8f, 2.6f) - 0.3f * e.form;
        }
    } else if (e.ai == Enemy::Recover) {
        e.vel.x = 0;
        if (e.aiT <= 0) e.ai = Enemy::Chase;
    } else {
        int want = 0; float spd = e.speed;
        if (sees && e.kind == 3) {                                // lizard man: holds its ground, stabs up close, throws at range
            e.facing = toward;
            const bool level = std::fabs(pc.y - ec.y) < 50;
            if (adx < 62 && level && e.onGround) { e.ai = Enemy::Windup; e.bstate = 1; e.aiT = 0.42f - 0.05f * e.form; e.vel.x = 0; }
            else if (e.throwCd <= 0 && e.onGround && adx > 110) {
                e.ai = Enemy::Windup; e.bstate = 0; e.aiT = 0.55f - 0.05f * e.form; e.vel.x = 0;
                if (e.voiceT <= 0 && rng.Chance(0.5f)) { Sfx("goblin", ec, 0.7f, 0.7f - 0.05f * e.form); e.voiceT = 2.5f; }
            }
            else if (adx > 230 || (adx < 110 && adx > 50)) want = toward;   // close in to stabbing range, or to throwing range
        } else if (sees) {
            e.facing = toward;
            if (e.throwCd <= 0 && e.onGround && adx > 50) {
                e.ai = Enemy::Windup; e.aiT = 0.6f - 0.06f * e.form; e.vel.x = 0;
                if (e.voiceT <= 0 && rng.Chance(0.6f)) { Sfx("goblin", ec, 0.7f, 1.15f - 0.1f * e.form); e.voiceT = 2.5f; }
            }
            else if (adx < 120) { want = -toward; spd *= 1.5f; }  // too close: scurry away
            else if (adx > 270) want = toward;
        } else {                                                  // idle pacing around its post
            if (e.aiT <= 0) { e.aiT = rng.Float(1.0f, 2.5f); e.facing = rng.Chance(0.5f) ? -1 : 1; if (std::fabs(e.box.x - e.homeX) > 70) e.facing = e.box.x > e.homeX ? -1 : 1; }
            want = rng.Chance(0.6f) ? e.facing : 0;
            spd *= 0.6f;
        }
        if (e.ai != Enemy::Windup) {
            if (want != 0 && (LedgeAhead(e, want) != 0 || lvl.IsSolid((int)((want > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE), (int)((e.box.y + e.box.h / 2) / TILE)))) want = 0;
            e.vel.x = want * spd * (e.slowT > 0 ? 0.5f : 1.0f);
            if (want != 0 && !sees) e.facing = want;
            if (want != 0 && sees && adx < 120 && e.kind == 1) e.facing = want;  // runs away facing where it goes
        }
    }
    world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, false);
    if (e.box.y > lvl.PixelH() + 64) PitDeath(e, e.lastHitT < 1.5f);
    e.lastHitT += dt;
}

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
    e.maxHp = e.hp = (260.0f + 100.0f * e.form) * m;
    e.dmg = (16.0f + 4.0f * e.form) * rpg::EnemyHitMult(th);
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
    if (held) e.vel.x = 0;
    else if (e.ai == Enemy::Windup) {
        e.vel.x = 0;
        if (e.aiT <= 0) {
            if (e.bstate == 1) {                                  // SLAM
                Slam(0);
                if (rage) e.orbitA = 0.4f;                        // a second pair follows
                Sfx("explode_big", { ec.x, e.box.y + e.box.h }, 0.9f, 0.6f); Sfx("rock_smash", ec, 1.0f, 0.5f);
                Event(EV_LAND, { ec.x, e.box.y + e.box.h }, 1600);
                Burst({ ec.x, e.box.y + e.box.h }, { 140, 150, 170, 255 }, 20, 260);
                shake = std::max(shake, 0.45f);
                e.bt = rage ? 1.8f : 2.4f;                        // the core cracks open
                Text({ ec.x, e.box.y - 24 }, "CORE EXPOSED!", { 120, 240, 255, 255 });
                e.ai = Enemy::Recover; e.aiT = 1.1f; e.bcd = rage ? 1.0f : 1.6f;
            } else if (e.bstate == 3) {                           // SHARDS: a fan of three crystal lumps lobbed at the hero
                for (int k = -1; k <= 1; ++k) {
                    Vec hand = { ec.x + e.facing * 30.0f * e.scale, e.box.y + 10 };
                    float T = std::clamp(adx / 330.0f, 0.45f, 1.1f) + 0.12f * k;
                    Vec tgt = { pc.x + k * 46.0f + pl.vel.x * T * 0.3f, pc.y };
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
            else { e.bstate = 3; e.aiT = rage ? 0.55f : 0.7f; }
        }
    }
    if (e.orbitA > 0) { e.orbitA -= dt; if (e.orbitA <= 0) { Slam(0); Sfx("explode", { ec.x, e.box.y + e.box.h }, 0.8f, 0.6f); shake = std::max(shake, 0.3f); } }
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
        r.vel.y += (r.type == 1 ? ROCK_G * 0.3f : ROCK_G) * dt;
        r.pos.x += r.vel.x * dt; r.pos.y += r.vel.y * dt;
        const int tx = (int)(r.pos.x / TILE), ty = (int)(r.pos.y / TILE);
        Box rb{ r.pos.x - 5, r.pos.y - 5, 10, 10 };
        bool smash = false;
        if (swinging && Overlap(swing, rb)) { smash = true; Text({ r.pos.x, r.pos.y - 10 }, "SMASH!", { 230, 220, 200, 255 }); hitStop = std::max(hitStop, 0.03f); }
        else if (Overlap(rb, p.box) && p.rollT <= 0) { DamagePlayer(r.dmg, r.vel.x < 0 ? -1.0f : 1.0f); smash = true; }
        else if (lvl.IsSolid(tx, ty) || (lvl.At(tx, ty) == world::Platform && r.vel.y > 0 && r.pos.y - ty * TILE < 10) || r.life <= 0 || r.pos.y > lvl.PixelH()) smash = true;
        if (smash) {
            r.alive = false;
            if (r.type == 1) { Sfx("arrow_wood", r.pos, 0.7f, 0.8f); Burst(r.pos, { 120, 96, 70, 255 }, 6, 120); }
            else if (r.type == 2) { Sfx("shatter", r.pos, 0.6f, 1.2f); Burst(r.pos, { 130, 230, 255, 255 }, 10, 160); }
            else { Sfx("rock_smash", r.pos, 0.75f); Burst(r.pos, { 130, 124, 112, 255 }, 8, 140); }
            Event(EV_BREAK, r.pos, r.vel.x, { 130, 124, 112, 255 });
        }
    }
    rocks.erase(std::remove_if(rocks.begin(), rocks.end(), [](const Rock& r) { return !r.alive; }), rocks.end());
}

void Game::SpendStamina(float c) {
    pl.stamina -= c; pl.staminaDelay = 0.6f;
    if (pl.stamina <= 0) {
        pl.stamina = 0;
        if (pl.exhaustT <= 0) { pl.exhaustT = 1.5f; Text({ Center(pl.box).x, pl.box.y - 22 }, "Exhausted!", { 255, 120, 90, 255 }); }
    }
}

bool Game::TestLedgeGrab() {                                   // a 12x12 room with ground and a branch at row 6
    lvl = world::Level{};
    lvl.w = 12; lvl.h = 12; lvl.tiles.assign(144, world::Empty); lvl.surf.assign(12, 11);
    for (int x = 0; x < 12; ++x) lvl.tiles[11 * 12 + x] = world::Solid;
    for (int x = 6; x <= 8; ++x) lvl.tiles[6 * 12 + x] = world::Platform;
    pl = Player{}; enemies.clear();
    pl.box = { 6 * 32.0f - 18 - 2, 6 * 32.0f - 30, 18, 38 }; pl.vel = { 0, 40 }; pl.onGround = false; pl.stamina = 30;
    Input hold{}; hold.right = true;
    forcedInput = &hold;
    bool hung = false;
    for (int i = 0; i < 30 && !hung; ++i) { UpdatePlayer(1.0f / 60); hung = pl.hanging; if (std::getenv("LEDGE_DEBUG")) std::printf("f%d x %.1f y %.1f vx %.1f vy %.1f ground %d hang %d\n", i, pl.box.x, pl.box.y, pl.vel.x, pl.vel.y, pl.onGround, pl.hanging); }
    Input up{}; up.jumpP = true;
    forcedInput = &up;
    UpdatePlayer(1.0f / 60);
    forcedInput = nullptr;
    bool onTop = !pl.hanging && std::fabs(pl.box.y + pl.box.h - 6 * 32.0f) < 1.0f && pl.box.x >= 6 * 32.0f;
    return hung && onTop;
}

Vec Game::SafeDrop(Vec p) const {
    const int c0 = std::clamp((int)(p.x / TILE), 0, lvl.w - 1);
    for (int k = 0; k < lvl.w; ++k)
        for (int sgn : { -1, 1 }) {
            const int c = c0 + sgn * k;
            if (c < std::max(1, lvl.apron + 1) || c >= lvl.w - 1 || lvl.surf[c] < 0 || lvl.IsLava(c)) continue;   // never behind the start barrier
            return { c * (float)TILE + 16, lvl.surf[c] * (float)TILE - 14 };
        }
    return { pl.lastSafe.x + pl.box.w / 2, pl.lastSafe.y - 20 };
}

void Game::PitDeath(Enemy& e, bool credit) {
    if (!credit) { e.alive = false; statFalls++; return; }
    const Vec at = SafeDrop(Center(e.box));                         // die at the lip: XP orbs, gear and scrolls land where the hero can reach them
    e.box.x = at.x - e.box.w / 2; e.box.y = at.y + 14 - e.box.h; e.vel = {};
    const size_t nt = texts.size();
    e.hp = 0.01f; e.home = e.kind == 4 ? 0 : e.home;
    DamageEnemy(e, 1.0f, false, 0, true);
    if (texts.size() > nt) texts.erase(texts.begin() + nt);       // no damage number for the fall
    e.alive = false;
}

bool Game::LineClear(Vec a, Vec b, float skip) const {
    const float dx = b.x - a.x, dy = b.y - a.y, L = std::sqrt(dx * dx + dy * dy);
    const int n = std::max(1, (int)std::ceil(L / 6.0f));
    for (int i = 1; i < n; ++i) {
        const float t = (float)i / n;
        if (t * L < skip) continue;
        const float x = a.x + dx * t, y = a.y + dy * t;
        if (lvl.At((int)std::floor(x / TILE), (int)std::floor(y / TILE)) != world::Empty) return false;
    }
    return true;
}

Enemy* Game::FindTarget(float range) {
    const Vec pc = Center(pl.box);
    if (lockUid >= 0) {
        for (auto& e : enemies)
            if (e.uid == lockUid && e.alive) {
                Vec c = Center(e.box);
                if (std::fabs(c.x - pc.x) < range * 1.4f && std::fabs(c.y - pc.y) < 420) return &e;
            }
        lockUid = -1;                                         // the locked target died or got away
    }
    Enemy* best = nullptr; float bs = 1e9f;
    for (auto& e : enemies) {
        if (!e.alive) continue;
        Vec c = Center(e.box);
        float dx = c.x - pc.x, dy = c.y - pc.y;
        if (dx * pl.facing < -24 || std::fabs(dy) > 300) continue;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d > range) continue;
        float score = d + std::fabs(dy) * 0.6f;
        if (!LineClear(pc, c)) score += 700;                      // prefer enemies in plain view (blocked ones only if nothing else)
        if (score < bs) { bs = score; best = &e; }
    }
    return best;
}

void Game::CycleTarget() {                                    // Tab: lock onto the next enemy by distance (any direction)
    const Vec pc = Center(pl.box);
    std::vector<std::pair<float, int>> c;
    for (const auto& e : enemies) {
        if (!e.alive) continue;
        Vec ec = Center(e.box);
        float d = std::sqrt((ec.x - pc.x) * (ec.x - pc.x) + (ec.y - pc.y) * (ec.y - pc.y));
        if (d < 600) c.push_back({ d, e.uid });
    }
    if (c.empty()) { lockUid = -1; return; }
    std::sort(c.begin(), c.end());
    size_t k = 0;
    for (size_t i = 0; i < c.size(); ++i) if (c[i].second == lockUid) k = (i + 1) % c.size();
    lockUid = c[k].second;
}

world::Vec Game::ArrowVel(Vec from, float speed, const Enemy* t) const {   // ballistic aim (low arc), leading a moving target
    if (!t) return { pl.facing * speed, -40.0f * speed / 520.0f };
    Vec tc = Center(t->box);
    float lead = std::fabs(tc.x - from.x) / speed;
    tc.x += t->vel.x * lead * 0.8f; tc.y += (t->flying ? t->vel.y * lead * 0.8f : 0.0f);
    float x = tc.x - from.x, yUp = from.y - tc.y, ax = std::max(1.0f, std::fabs(x));
    float v2 = speed * speed, disc = v2 * v2 - ARROW_G * (ARROW_G * ax * ax + 2 * yUp * v2);
    float sx = x < 0 ? -1.0f : 1.0f;
    if (disc < 0) return { sx * speed * 0.7071f, -speed * 0.7071f };      // out of range: 45 degrees
    auto Reaches = [&](float th) {                           // does this arc get to the target before hitting the ground?
        Vec q = from, w = { sx * speed * std::cos(th), -speed * std::sin(th) };
        for (int i = 0; i < 300; ++i) {
            w.y += ARROW_G * 0.01f; q.x += w.x * 0.01f; q.y += w.y * 0.01f;
            if ((q.x - tc.x) * (q.x - tc.x) + (q.y - tc.y) * (q.y - tc.y) < 22 * 22) return true;
            if (lvl.IsSolid((int)(q.x / TILE), (int)(q.y / TILE))) return false;
        }
        return false;
    };
    float lo = std::atan((v2 - std::sqrt(disc)) / (ARROW_G * ax)), hi = std::atan((v2 + std::sqrt(disc)) / (ARROW_G * ax));
    float th = Reaches(lo) ? lo : Reaches(hi) ? hi : lo;     // prefer the flat shot, lob over an edge when it is blocked
    return { sx * speed * std::cos(th), -speed * std::sin(th) };
}

void Game::SpawnBird(int tree) {                              // a hawk that guards the treetop nest
    Enemy e;
    e.flying = true; e.home = tree;
    float m = rpg::EnemyMult(rpg::Threat(depth, pl.level));
    Vec c = lvl.climbs[tree].cache;
    e.box = { c.x - 17, c.y - 110, 34, 20 };
    e.maxHp = e.hp = 40 * m; e.dmg = 14 * rpg::EnemyHitMult(rpg::Threat(depth, pl.level)); e.speed = 300; e.scale = 1;
    e.xp = rpg::EnemyXp(70, depth, pl.level);
    e.orbitA = rng.Float(0, 6.28f); e.bcd = 1.0f;
    e.ai = Enemy::Recover;
    e.uid = ++uidNext;
    enemies.push_back(e);
}

void Game::UpdateBird(Enemy& e, float dt) {
    const Vec nest = lvl.climbs[e.home].cache, home = { nest.x, nest.y - 80 };
    const Vec c = Center(e.box), pc = Center(pl.box);
    if (e.freezeT > 0 || e.rootT > 0 || e.stunT > 0) {        // frozen / rooted / stunned: drops out of the sky
        e.vel.x = 0;
        e.vel.y = std::min(e.vel.y + GRAVITY * dt, MAX_FALL);
        world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, false);
        if (e.box.y > lvl.PixelH() + 64) PitDeath(e, true);
        e.bstate = 3;
        return;
    }
    auto Norm = [](Vec v, float len) { float d = std::sqrt(v.x * v.x + v.y * v.y); return d < 1e-3f ? Vec{ 0, 0 } : Vec{ v.x / d * len, v.y / d * len }; };
    auto Steer = [&](Vec want, float k) { e.vel.x += (want.x - e.vel.x) * std::min(1.0f, k * dt); e.vel.y += (want.y - e.vel.y) * std::min(1.0f, k * dt); };
    e.bt += dt; e.bcd -= dt;
    const auto& t = lvl.climbs[e.home];
    const bool intruder = std::fabs(pc.x - nest.x) < 380 && pl.box.y + pl.box.h < t.groundRow * TILE - 100 && std::fabs(pc.y - c.y) < 420;
    if (e.hurtT > 0 && e.bstate == 2) { e.bstate = 3; e.bt = 0; }
    switch (e.bstate) {
    case 0: {                                                 // circle the nest
        e.orbitA += dt * 1.3f;
        Vec tgt = { home.x + std::cos(e.orbitA) * 120, home.y + std::sin(e.orbitA * 2) * 30 };
        Steer(Norm({ tgt.x - c.x, tgt.y - c.y }, std::min(260.0f, 3 * std::sqrt((tgt.x - c.x) * (tgt.x - c.x) + (tgt.y - c.y) * (tgt.y - c.y)))), 3);
        if (intruder && e.bcd <= 0) { e.bstate = 1; e.bt = 0; Text({ c.x, c.y - 14 }, "SCREECH!", { 255, 200, 120, 255 }); Sfx("hawk_screech", c, 1.0f); Sfx("wings", c, 0.7f); }
        break;
    }
    case 1:                                                   // wind-up: rear up, wings spread
        Steer({ 0, -60 }, 6);
        if (e.bt > 0.4f) { e.bstate = 2; e.bt = 0; e.dealtHit = false; e.vel = Norm({ pc.x - c.x, pc.y - c.y }, 460); Sfx("hawk_screech", c, 0.8f, 1.15f); }
        break;
    case 2:                                                   // dive at the player, homing a little
        Steer(Norm({ pc.x - c.x, pc.y - c.y }, 460), 1.2f);
        if (!e.dealtHit && Overlap(e.box, pl.box)) {
            float kd = e.vel.x < 0 ? -1.0f : 1.0f;
            DamagePlayer(e.dmg, kd);
            pl.vel.x = kd * 420;                              // the hit can knock you off a branch
            e.dealtHit = true; e.bstate = 3; e.bt = 0;
        }
        if (e.bt > 1.3f) { e.bstate = 3; e.bt = 0; }
        break;
    default:                                                  // return to the nest
        Steer(Norm({ home.x - c.x, home.y - c.y }, 300), 3);
        if (std::fabs(home.x - c.x) + std::fabs(home.y - c.y) < 60) { e.bstate = 0; e.bcd = rng.Float(1.6f, 3.0f); }
        break;
    }
    if (std::fabs(e.vel.x) > 10) e.facing = e.vel.x < 0 ? -1 : 1;
    e.box.x += e.vel.x * dt; e.box.y += e.vel.y * dt;
    e.box.y = std::max(e.box.y, 4.0f);
    e.lastHitT += dt;
}

// What is in front of an enemy's feet: 0 walkable (or a short step down), 1 a gap it can jump, 2 a drop it must not take
int Game::LedgeAhead(const Enemy& e, int dir) const {
    int c = (int)((dir > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE);
    if (lvl.IsLava(c)) return 1;                                  // lava ahead: treat it as a gap (jump it or stop)
    int row = (int)((e.box.y + e.box.h + 2) / TILE);
    for (int r = row; r < row + 4; ++r)
        if (lvl.At(c, r) != world::Empty) return 0;
    for (int k = 1; k <= 4; ++k) {
        int cc = c + dir * k;
        for (int r = row - 1; r <= row + 2; ++r)
            if (lvl.At(cc, r) == world::Solid && lvl.At(cc, r - 1) == world::Empty) return 1;
    }
    return 2;
}

void Game::UpdateEnemies(float dt) {
    Vec pc = Center(pl.box);
    for (auto& e : enemies) {
        if (!e.alive) continue;
        e.hurtT = std::max(0.0f, e.hurtT - dt);
        e.aiT -= dt;
        const float sdt = Rank(skills::AR_MASTERY) ? dt / 1.4f : dt;   // Elementalist: status effects last longer
        e.freezeT = std::max(0.0f, e.freezeT - sdt); e.slowT = std::max(0.0f, e.slowT - sdt); e.rootT = std::max(0.0f, e.rootT - sdt);
        e.stunT = std::max(0.0f, e.stunT - sdt);
        e.voiceT -= dt;
        if (!e.flying && (e.kind == 0 || e.kind == 2) && e.ai == Enemy::Chase && e.voiceT <= 0 && rng.Chance(dt * 0.4f)) {   // the odd growl / hiss while hunting
            if (e.kind == 2) Sfx("wolf_snarl", Center(e.box), 0.35f, 1.9f - 0.15f * e.form);
            else Sfx("wolf_growl", Center(e.box), 0.45f, 1.05f - 0.12f * e.form);
            e.voiceT = 3.0f;
        }
        if (e.bleedT > 0) {                                   // thorned roots
            e.bleedT -= sdt; e.burnTick -= e.burnT > 0 ? 0 : dt;
            if (e.burnT <= 0 && e.burnTick <= 0) { e.burnTick = 0.5f; DamageEnemy(e, e.bleedDps * 0.5f, false, 0, true); if (!e.alive) continue; }
        }
        if (e.burnT > 0) {
            e.burnT -= sdt; e.burnTick -= dt;
            if (rng.Chance(dt * 14)) {                    // embers
                Particle q; q.pos = { e.box.x + rng.Float(0, e.box.w), e.box.y + rng.Float(0, e.box.h * 0.6f) };
                q.vel = { rng.Float(-20, 20), rng.Float(-160, -90) }; q.maxLife = q.life = rng.Float(0.2f, 0.4f); q.size = 1.6f;
                q.col = rng.Chance(0.5f) ? Color{ 255, 150, 40, 255 } : Color{ 255, 220, 90, 255 }; parts.push_back(q);
            }
            if (e.burnTick <= 0) { e.burnTick = 0.5f; DamageEnemy(e, e.burnDps * 0.5f, false, 0, true); if (!e.alive) continue; }
        }
        if (e.flying) { UpdateBird(e, dt); continue; }
        if (int lc = (int)(Center(e.box).x / TILE); lvl.IsLava(lc)) {         // knocked into lava: burns up
            int lrow = 0; for (const auto& lv : lvl.lava) if (lc >= lv.x0 && lc <= lv.x1) lrow = lv.row;
            if (e.box.y + e.box.h > lrow * (float)TILE + 12) {
                Burst(Center(e.box), { 255, 140, 40, 255 }, 14, 200);
                DamageEnemy(e, e.hp + 1, false, 0, true);
                if (!e.alive) continue;
            }
        }
        if (e.kind == 4) { UpdateGolem(e, dt); continue; }
        if (e.kind == 5) { UpdateSentinel(e, dt); continue; }
        if (e.kind == 6) { UpdateTroll(e, dt); continue; }
        if (e.kind == 1 || e.kind == 3) { UpdateGoblin(e, dt); continue; }
        const bool held = e.freezeT > 0 || e.rootT > 0 || e.stunT > 0;
        Vec ec = Center(e.box);
        float dx = pc.x - ec.x, adx = std::fabs(dx);
        bool sameLevel = std::fabs(pc.y - ec.y) < 110;
        int frontCol = (int)((e.facing > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE);
        int midRow = (int)((e.box.y + e.box.h / 2) / TILE), footRow = (int)((e.box.y + e.box.h + 2) / TILE);
        bool wallAhead = lvl.IsSolid(frontCol, midRow);
        bool groundAhead = lvl.At(frontCol, footRow) != world::Empty;

        if (held) {                                        // frozen in ice / held by roots: no AI, no pounce
            e.vel.x = 0;
            if (e.ai == Enemy::Windup || e.ai == Enemy::Lunge) { e.ai = Enemy::Recover; e.aiT = 0.2f; }
        } else if (e.hurtT <= 0) {
            switch (e.ai) {
            case Enemy::Patrol:
                if (wallAhead || (!groundAhead && e.onGround) || std::fabs(ec.x - e.homeX) > 120) {
                    e.facing = -e.facing; e.homeX = ec.x - e.facing * 100;
                }
                if (e.onGround) e.vel.x = Approach(e.vel.x, e.facing * e.speed * 0.4f, 800 * dt);
                {
                    const int hf = (int)std::lround((pl.box.y + pl.box.h) / TILE), mf = (int)std::lround((e.box.y + e.box.h) / TILE);
                    if (adx < 280 && (sameLevel || (hf < mf && hf >= mf - 5))) e.ai = Enemy::Chase;   // also when the hero is up on a reachable perch
                }
                break;
            case Enemy::Chase: {
                if (!e.onGround) {                         // committed to a gap jump: no air steering;
                    if (e.airPush) e.vel.x = e.facing * (e.climbing ? std::max(e.speed, 0.0f) : e.leapVx);   // keep pressing toward the far ledge
                    break;
                }
                e.climbing = false; e.airPush = false; e.bstate = 0;
                e.facing = dx < 0 ? -1 : 1;
                {                                              // the hero is right below: drop through the plank, or head for the nearest way down
                    const int hf = (int)std::lround((pl.box.y + pl.box.h) / TILE), mf = (int)std::lround((e.box.y + e.box.h) / TILE);
                    if (hf < mf + 2 || adx > 220) e.detour = 0;
                    else if (e.detour) e.facing = e.detour;
                    else if (adx < 64) {
                        const int cc = (int)(ec.x / TILE);
                        if (lvl.At(cc, mf) == world::Platform && !lvl.IsBridge(cc, mf)) e.dropT = 0.3f;
                        else {
                            int bestK = 99;
                            for (int dir : { -1, 1 })
                                for (int k = 1; k <= 10; ++k) {
                                    const int c = cc + dir * k;
                                    if (lvl.IsSolid(c, mf - 1)) break;               // a wall: no way down this side
                                    if (lvl.At(c, mf) != world::Empty) continue;
                                    bool land = false; for (int r = mf + 1; r <= mf + 10 && !land; ++r) land = lvl.At(c, r) != world::Empty && !lvl.IsLava(c);
                                    if (land && k < bestK) { bestK = k; e.detour = dir; }
                                    break;
                                }
                            if (e.detour) e.facing = e.detour;
                        }
                    }
                }
                e.vel.x = Approach(e.vel.x, e.facing * e.speed, 900 * dt);
                if (wallAhead) {
                    int step = 0;                              // how many tiles up is the ledge in front?
                    while (step < 5 && lvl.IsSolid(frontCol, footRow - 1 - step)) ++step;
                    if (step <= 3) {
                        e.vel.y = -std::sqrt(2 * GRAVITY * (step * TILE + 14.0f));
                        e.climbing = true; e.airPush = true; e.jumpKind = 3;
                        e.climbFromY = e.box.y;
                        statClimbs++;
                    } else e.vel.x = 0;                       // too tall: wait below
                }
                const int heroFeet = (int)std::lround((pl.box.y + pl.box.h) / TILE), myFeet = (int)std::lround((e.box.y + e.box.h) / TILE);
                if (e.onGround && !groundAhead) {
                    int ledge = LedgeAhead(e, e.facing);
                    bool dropOk = false;                       // the hero is below: step down to him if there is ground right under the edge
                    if (heroFeet > myFeet + 1 && adx < 300) {
                        const int c = (int)((e.facing > 0 ? e.box.x + e.box.w + 6 : e.box.x - 6) / TILE);
                        for (int r = footRow; r < footRow + 10 && !dropOk; ++r) if (lvl.At(c, r) != world::Empty) dropOk = !lvl.IsLava(c);
                        if (dropOk) { e.vel.x = e.facing * std::min(e.speed, 120.0f); e.jumpKind = 4; }   // walk off gently: land right below the edge
                    }
                    if (dropOk) {}
                    else if (ledge == 1) {                     // leap the gap: aim for the far ledge (speed from its distance and height)
                        const int c0 = (int)((e.facing > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE), row = (int)((e.box.y + e.box.h + 2) / TILE);
                        float dist = 4 * (float)TILE, rise = 0;
                        for (int k = 1; k <= 4; ++k) {
                            int cc = c0 + e.facing * k, hit = -99;
                            for (int r = row - 1; r <= row + 2 && hit == -99; ++r) if (lvl.At(cc, r) == world::Solid && lvl.At(cc, r - 1) == world::Empty) hit = r;
                            if (hit != -99) {                  // land on the middle of the first tile of the far ledge (or a tile further in if it's wide)
                                const int c2 = lvl.At(cc + e.facing, hit) == world::Solid && lvl.At(cc + e.facing, hit - 1) == world::Empty ? cc + e.facing : cc;
                                dist = std::fabs(c2 * (float)TILE + 16 - Center(e.box).x); rise = (row - hit) * (float)TILE; break;
                            }
                        }
                        const float vy = std::sqrt(2 * GRAVITY * (std::max(rise, 0.0f) + 70.0f)), disc = std::max(0.0f, vy * vy - 2 * GRAVITY * rise);   // a low arc: clears the far lip without hitting cave ceilings
                        const float t = (vy + std::sqrt(disc)) / GRAVITY;
                        e.leapVx = std::clamp(dist / std::max(t, 0.2f), 90.0f, 420.0f);
                        e.vel.y = -vy; e.vel.x = e.facing * e.leapVx; e.jumpT = 0; e.airPush = true; e.jumpKind = 1;
                    }
                    else if (ledge == 2 && !dropOk) e.vel.x = 0;                                           // wait at the edge
                }
                if (heroFeet <= myFeet - 6 && adx < 260 && e.onGround) { e.ai = Enemy::Patrol; e.homeX = ec.x; break; }   // too high (treetops): prowl below instead of standing frozen
                // the hero is up on a branch / platform / ledge 2-5 rows above: crouch, then leap up onto it
                if (e.onGround && !e.flying && heroFeet <= myFeet - 2 && heroFeet >= myFeet - 5 && adx < 170 && e.jumpT > 1.4f && (pl.onGround || pl.hanging)) {
                    int land = -1;                                 // a column the hero's footing reaches with room to stand
                    const int hc = (int)(pc.x / TILE);
                    for (int k = 0; k <= 3 && land < 0; ++k)
                        for (int sgn : { -e.facing, e.facing }) {
                            const int c = hc + sgn * k;
                            if (lvl.At(c, heroFeet) != world::Empty && lvl.At(c, heroFeet - 1) == world::Empty && lvl.At(c, heroFeet - 2) == world::Empty) { land = c; break; }
                        }
                    if (land >= 0) { e.ai = Enemy::Windup; e.aiT = 0.4f; e.bstate = 7; e.home = land; e.vel.x = 0;
                                     if (e.voiceT <= 0) { Sfx(e.kind == 2 ? "wolf_snarl" : "wolf_growl", ec, 0.6f, e.kind == 2 ? 1.8f : 1.0f); e.voiceT = 1.5f; } }
                }
                if (adx < 60 + e.box.w / 2 && sameLevel && e.onGround) {
                    e.ai = Enemy::Windup; e.aiT = 0.35f;
                    if (e.voiceT <= 0) { Sfx("wolf_snarl", ec, 0.75f, 1.1f - 0.12f * e.form); e.voiceT = 1.6f; }
                }
                if (adx > 480) { e.ai = Enemy::Patrol; e.homeX = ec.x; }
                break;
            }
            case Enemy::Windup:
                e.vel.x *= 0.8f;
                if (e.bstate == 7) {                           // leap up onto a platform / branch: telegraphed crouch, then a ballistic jump
                    if (e.aiT > 0) break;
                    e.bstate = 0;
                    const float tx = e.home * (float)TILE + 16, ty = (int)std::lround((pl.box.y + pl.box.h) / TILE) * (float)TILE;
                    const float rise = std::max(40.0f, (e.box.y + e.box.h) - ty + 26.0f);
                    const float vy = std::sqrt(2 * GRAVITY * rise), tUp = vy / GRAVITY, tDown = std::sqrt(2 * 26.0f / GRAVITY);
                    e.vel.y = -vy; e.vel.x = (tx - Center(e.box).x) / (tUp + tDown);
                    e.facing = e.vel.x < 0 ? -1 : 1;
                    e.jumpT = 0; e.airPush = false; e.climbing = true; e.climbFromY = e.box.y; e.jumpKind = 2;
                    e.ai = Enemy::Chase; statClimbs++;
                    Sfx("jump", Center(e.box), 0.4f, 0.7f);
                    break;
                }
                if (e.aiT <= 0) {
                    int ledge = LedgeAhead(e, e.facing);
                    if (ledge == 2 && !groundAhead) { e.ai = Enemy::Recover; e.aiT = 0.4f; break; }      // no pouncing into a pit
                    // shorten the pounce so it never carries the wolf past a ledge it cannot clear
                    float want = e.speed * 2.6f * 0.3f, room = 0;
                    int row = (int)((e.box.y + e.box.h + 2) / TILE);
                    float edgeX = e.facing > 0 ? e.box.x + e.box.w : e.box.x;
                    while (room < want) {
                        int c = (int)((edgeX + e.facing * (room + 4)) / TILE);
                        bool ground = false;
                        for (int r = row; r < row + 4; ++r) if (lvl.At(c, r) != world::Empty) ground = true;
                        if (!ground) break;
                        room += 8;
                    }
                    float spd = std::min(e.speed * 2.6f, std::max(room, 0.0f) / 0.42f);
                    e.ai = Enemy::Lunge; e.aiT = 0.3f; e.vel.x = e.facing * spd; e.vel.y = -180.0f; e.dealtHit = false;
                }
                break;
            case Enemy::Lunge:
                if (e.aiT <= 0) { e.ai = Enemy::Recover; e.aiT = 0.5f + (e.kind == 0 ? 0.35f * EarlyEase() : 0.0f); }
                break;
            case Enemy::Recover:
                if (e.onGround) e.vel.x *= 0.9f;
                if (e.onGround && !groundAhead && LedgeAhead(e, e.vel.x < 0 ? -1 : 1) != 0) e.vel.x = 0;
                if (e.aiT <= 0) e.ai = Enemy::Chase;
                break;
            }
        } else {
            e.vel.x *= 0.92f;
        }
        e.vel.y = std::min(e.vel.y + GRAVITY * dt, MAX_FALL);
        const float slowK = e.slowT > 0 && e.onGround ? 0.45f : 1.0f;     // frost slow (never mid-jump: a slowed leap would fall short)
        e.vel.x *= slowK;
        if (e.dropT > 0) e.dropT -= dt;
        world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, (e.climbing && e.vel.y < 0) || e.dropT > 0);   // rising through branches / planks on a climb or leap
        e.vel.x /= slowK;
        if (e.box.y > lvl.PixelH() + 64) {
            if (e.lastHitT < 1.5f) PitDeath(e, true);      // knocked into the pit by the player: counts as a kill, drops at the lip
            else { e.alive = false; statFalls++; if (bot) std::printf("fall: kind %d jump %d ai %d jumpedT %.2f hurtT %.2f lastHit %.2f vx %.0f leapVx %.0f\n", e.kind, e.jumpKind, (int)e.ai, e.jumpT, e.hurtT, e.lastHitT, e.vel.x, e.leapVx); }
            continue;
        }
        e.lastHitT += dt; e.jumpT += dt;
        if (e.climbing && e.onGround) {
            if (e.box.y > e.climbFromY - 8) { statClimbFails++; if (bot && statClimbFails < 12) { int c = (int)((Center(e.box).x) / TILE), r = (int)((e.box.y + e.box.h + 2) / TILE); std::printf("climbfail hit %.2f ai %d vx %.0f col %d row %d face %d surf %d %d %d %d w %.0f form %d\n", e.lastHitT, (int)e.ai, e.vel.x, c, r, e.facing, lvl.surf[std::max(0,c-1)], lvl.surf[c], lvl.surf[std::min(lvl.w-1,c+1)], lvl.surf[std::min(lvl.w-1,c+2)], e.box.w, e.form); } }
            e.climbing = false;
        }
        e.stuckT += dt;                                   // stuck detector for --sim: chasing but not moving
        if (e.stuckT >= 1.0f) {
            const float adx = std::fabs(pc.x - Center(e.box).x), ady = std::fabs(pc.y - Center(e.box).y);
            bool chasingFar = e.ai == Enemy::Chase && ((adx > 90 && ady < 110) || (ady >= 64 && adx < 220));   // can't close in, or can't get up / down to the hero
            bool waitingAtPit = e.onGround && LedgeAhead(e, e.facing) == 2;
            const bool heldNow = e.rootT > 0 || e.freezeT > 0 || e.stunT > 0 || e.hurtT > 0;   // rooted / frozen / stunned by the hero is not "stuck"
            if (chasingFar && !waitingAtPit && !heldNow && !e.heldRecently && std::fabs(e.box.x - e.stuckX) < 4) {
                statStuck++;
                if (bot) {                                    // why: what the hero stands on, how far up, the step ahead
                    const int c = (int)(Center(e.box).x / TILE), r = (int)std::lround((e.box.y + e.box.h) / TILE);
                    const int hc = (int)(pc.x / TILE), hr = (int)std::lround((pl.box.y + pl.box.h) / TILE);
                    const int dir = pc.x < Center(e.box).x ? -1 : 1;
                    const uint8_t under = lvl.At(hc, hr);
                    const char* on = pl.hanging ? "hanging" : !pl.onGround ? "air" : under == world::Platform ? "platform/branch" : "ground";
                    int step = 0; for (int k = 1; k <= 3; ++k) { int sx = c + dir * k; if (sx < 0 || sx >= lvl.w) break; if (lvl.surf[sx] < 0) { step = -99; break; } step = std::max(step, r - lvl.surf[sx]); }
                    const char* kn[7] = { "wolf", "goblin", "spider", "lizard", "golem", "sentinel", "troll" };
                    const int fc = (int)((e.facing > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE);
                    std::string key = TextFormat("%-8s hero %+d rows up on %-15s ground ahead %s  [wall %d gnd %d ledge %d face-hero %d slow %d near %d]", kn[std::clamp(e.kind, 0, 6)], r - hr, on,
                                                 step == -99 ? "PIT" : step > 0 ? TextFormat("+%d step", step) : "flat",
                                                 (int)lvl.IsSolid(fc, (int)((e.box.y + e.box.h / 2) / TILE)), (int)(lvl.At(fc, (int)((e.box.y + e.box.h + 2) / TILE)) != world::Empty),
                                                 e.onGround ? LedgeAhead(e, e.facing) : -1, (int)((pc.x < Center(e.box).x ? -1 : 1) == e.facing), (int)(e.slowT > 0), [&] { int n = 0; for (const auto& o : enemies) if (&o != &e && o.alive && Dist(Center(o.box), Center(e.box)) < 40) ++n; return n; }());
                    stuckSpots[key]++;
                    stuckWhere[key] = TextFormat("e.g. depth %d col %d row %d", depth, c, r);
                }
            }
            e.stuckX = e.box.x; e.stuckT = 0; e.heldRecently = false;
        }
        if (e.rootT > 0 || e.freezeT > 0 || e.stunT > 0 || e.hurtT > 0) e.heldRecently = true;

        if (e.freezeT <= 0 && Overlap(e.box, pl.box)) {
            float kd = pc.x < Center(e.box).x ? -1.0f : 1.0f;
            if (e.ai == Enemy::Lunge && !e.dealtHit) { DamagePlayer(e.dmg, kd); e.dealtHit = true; }
            else if (e.ai != Enemy::Lunge) DamagePlayer(e.dmg * 0.4f, kd);
        }
    }
    // Simple separation so packs spread out
    for (size_t i = 0; i < enemies.size(); ++i)
        for (size_t j = i + 1; j < enemies.size(); ++j) {
            Enemy &a = enemies[i], &b = enemies[j];
            if (!a.alive || !b.alive || a.flying || b.flying || !Overlap(a.box, b.box)) continue;
            float push = (Center(a.box).x < Center(b.box).x ? -1.0f : 1.0f) * 40.0f * dt;
            auto Safe = [&](const Enemy& e, float nx) {        // never shove a wolf into a wall or off its ledge
                int r0 = (int)(e.box.y / TILE), r1 = (int)((e.box.y + e.box.h - 1) / TILE);
                for (int r = r0; r <= r1; ++r)
                    if (lvl.IsSolid((int)(nx / TILE), r) || lvl.IsSolid((int)((nx + e.box.w) / TILE), r)) return false;
                if (!e.onGround) return true;
                int row = (int)((e.box.y + e.box.h + 2) / TILE);
                return lvl.At((int)(nx / TILE), row) != world::Empty && lvl.At((int)((nx + e.box.w) / TILE), row) != world::Empty;
            };
            if (Safe(a, a.box.x + push)) a.box.x += push;
            if (Safe(b, b.box.x - push)) b.box.x -= push;
        }
    enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [](const Enemy& e) { return !e.alive; }), enemies.end());
}

void Game::DamageEnemy(Enemy& e, float dmg, bool crit, float knockDir, bool dot) {
    if (!dot && e.freezeT > 0) {                                   // hitting a frozen wolf shatters the ice
        dmg *= 1.5f; crit = true; e.freezeT = 0;
        Burst(Center(e.box), SPELLS[SP_FROST].col, 14, 170);
        Text({ Center(e.box).x, e.box.y - 18 }, "SHATTER", SPELLS[SP_FROST].col);
    }
    if (e.kind == 4) {                                            // Crystal Golem: stone hide shrugs off most damage unless its core is exposed
        if (e.home == 0) { e.home = 1; e.bcd = 1.0f; }
        if (e.bt <= 0) {
            dmg *= 0.35f;
            if (!dot && rng.Chance(0.35f)) Text({ Center(e.box).x, e.box.y - 20 }, "ARMORED", { 170, 180, 200, 255 });
        } else if (!dot) { dmg *= 1.25f; crit = true; }
    }
    e.hp -= dmg;
    e.lastHitT = 0;
    if (dot) {
        Text({ Center(e.box).x, e.box.y - 6 }, std::to_string((int)std::lround(dmg)), { 255, 160, 70, 255 });
    } else {
        e.hurtT = 0.18f;
        if (e.rootT <= 0 && e.stunT <= 0 && e.kind < 4) { e.vel.x = knockDir * 260.0f / e.scale; e.vel.y = -140.0f / e.scale; }
        if (e.form == 0 && !e.elite && e.kind < 4 && e.ai == Enemy::Windup) { e.ai = Enemy::Recover; e.aiT = 0.3f; }   // base wolves get interrupted
        Text({ Center(e.box).x, e.box.y - 6 }, std::to_string((int)std::lround(dmg)) + (crit ? "!" : ""),
             crit ? Color{ 255, 210, 60, 255 } : Color{ 255, 255, 255, 255 });
        Burst(Center(e.box), { 150, 28, 28, 255 }, crit ? 6 : 3, 140);
        Event(crit ? EV_CRIT : EV_HIT, Center(e.box), knockDir, Form(e).body);
        Sfx(crit ? "hit_heavy" : "hit", Center(e.box), crit ? 0.9f : 0.7f);
        if (e.hp > 0 && e.voiceT <= 0) {
            if (e.flying) Sfx("hawk_screech", Center(e.box), 0.7f, 1.25f);
            else if (e.kind == 1) Sfx("goblin", Center(e.box), 0.7f, 1.3f);
            else if (e.kind == 3) Sfx("goblin", Center(e.box), 0.7f, 0.75f);
            else if (e.kind == 5) Sfx("rock_smash", Center(e.box), 0.45f, 0.7f);
            else if (e.kind == 6) Sfx("wolf_hurt", Center(e.box), 0.7f, 0.5f);
            else if (e.kind == 2) Sfx("wolf_hurt", Center(e.box), 0.45f, 1.9f);
            else Sfx("wolf_hurt", Center(e.box), 0.6f, 1.1f - 0.12f * e.form);
            e.voiceT = 0.8f;
        }
    }
    if (e.hp <= 0) {
        e.alive = false;
        kills++;
        MaybeDropGear(e);
        if (Has(items::L_HOLLOWBAND)) { pl.hp = std::min(pl.st.MaxHp(), pl.hp + pl.st.MaxHp() * 0.04f); pl.mana = std::min(pl.st.MaxMana(), pl.mana + 4.0f); }
        if (e.flying) { Sfx("hawk_screech", Center(e.box), 1.0f, 0.8f); Sfx("wings", Center(e.box), 0.7f, 0.8f); }
        else if (e.kind == 1) Sfx("goblin", Center(e.box), 0.9f, 0.8f);
        else if (e.kind == 3) Sfx("goblin", Center(e.box), 0.9f, 0.55f);
        else if (e.kind == 4) {                                   // the golem shatters: its crystal heart is the treasure
            Sfx("shatter", Center(e.box), 1.0f, 0.6f); Sfx("explode_big", Center(e.box), 0.9f, 0.7f);
            shake = std::max(shake, 0.6f);
            Burst(Center(e.box), { 120, 230, 255, 255 }, 40, 320);
            const bool hadBlade = pl.swordTier > 0;
            GiveFlameBlade();
            if (!hadBlade) Notice("The Crystal Golem shatters!  From its burning heart: the GOLEMHEART BLADE", Color{ 255, 140, 50, 255 });
            else Notice(TextFormat("The Crystal Golem shatters!  Its heart forges your weapons: +%d", pl.weaponRank), Color{ 255, 140, 50, 255 });
            Burst(Center(e.box), { 255, 140, 50, 255 }, 30, 260);
            DropScroll({ Center(e.box).x - 20, e.box.y + 20 }, -1, true);
            DropScroll({ Center(e.box).x + 20, e.box.y + 20 }, -1, true);
            for (int i = 0; i < 3; ++i) { Orb h; h.pos = Center(e.box); h.vel = { rng.Float(-120, 120), -260 }; h.heal = true; orbs.push_back(h); }
            shocks.clear();
        }
        else if (e.kind == 5 || e.kind == 6) {                   // a heavy falls: the ground shakes, and it often carries a scroll
            if (e.kind == 5) { Sfx("rock_smash", Center(e.box), 1.0f, 0.45f); Sfx("shatter", Center(e.box), 0.8f, 0.5f); }
            else { Sfx("wolf_die", Center(e.box), 1.0f, 0.45f); Sfx("rock_smash", Center(e.box), 0.8f, 0.6f); }
            shake = std::max(shake, 0.35f);
            Burst(Center(e.box), e.kind == 5 ? Color{ 160, 150, 132, 255 } : Color{ 110, 120, 96, 255 }, 26, 260);
            if (rng.Chance(0.4f)) DropScroll({ Center(e.box).x, e.box.y + 10 }, -1, true);
            for (int i = 0; i < 2; ++i) { Orb h; h.pos = Center(e.box); h.vel = { rng.Float(-120, 120), -240 }; h.heal = true; orbs.push_back(h); }
        }
        else if (e.kind == 2) Sfx("wolf_die", Center(e.box), 0.6f, 1.8f);
        else Sfx("wolf_die", Center(e.box), 0.8f, 1.05f - 0.12f * e.form);
        shake = std::max(shake, 0.1f);
        int nOrbs = std::clamp(e.xp / 10, 1, 5);
        for (int i = 0; i < nOrbs; ++i) {
            Orb o; o.pos = Center(e.box); o.vel = { rng.Float(-120, 120), rng.Float(-260, -120) };
            o.xp = e.xp / nOrbs + (i == 0 ? e.xp % nOrbs : 0);
            orbs.push_back(o);
        }
        if (rng.Chance(0.10f)) { Orb h; h.pos = Center(e.box); h.vel = { rng.Float(-80, 80), -220 }; h.heal = true; orbs.push_back(h); }
        if (++depthKills >= 3 && !levelScrollDropped) {          // every depth: the 3rd kill drops a spell scroll (a new spell while any is left)
            levelScrollDropped = true;
            size_t before = scrolls.size();
            DropScroll(Center(e.box), pl.spellRank[SP_FIRE] == 0 ? SP_FIRE : -1);
            if (scrolls.size() > before) Notice("A spell scroll dropped!", SPELLS[scrolls.back().spell].col);
        } else if (e.elite && rng.Chance(0.3f)) DropScroll(Center(e.box), -1, true);   // elites: new spell, or a rank if the hero's level allows
        else if (rng.Chance(0.015f)) DropScroll(Center(e.box));
        Burst(Center(e.box), Form(e).body, 6, 180);
        Event(EV_DEATH, Center(e.box), e.scale, Form(e).body);
    }
}
