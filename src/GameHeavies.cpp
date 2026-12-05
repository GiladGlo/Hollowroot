// Hollowroot - Ruins Deep heavies: the Ruin Sentinel (open ruins, depths 7 and 9) and the Barrow Troll (catacombs, depth 8).
// Fewer, bigger and more formidable than the packs: lots of health, no knockback, roots can't hold them, frost only slows.
#include "GameInternal.h"

void Game::SpawnHeavy(float x, float th, int kind) {
    if (enemies.size() >= 60) return;
    int col = (int)(x / TILE), found = col;
    if (col < 2 || col >= lvl.w - 2) return;
    if (lvl.exitKind && col >= lvl.featX - 2) col = lvl.featX - 4;      // never inside the exit structure
    while (col < lvl.w - 2 && (lvl.IsLava(col) || lvl.InLair(col) || lvl.surf[col] < 0)) ++col;
    float gy = lvl.GroundYNear(col, &found);
    if (gy < 0) return;
    Enemy e;
    e.kind = kind;
    e.form = std::clamp((rng.Chance(rpg::EvolvedChance(th)) ? 1 : 0) + (world::RegionStep(depth) == 2 ? 1 : 0) + (depth > 9 ? 1 : 0), 0, 2);
    if (kind == 5 && world::RegionStep(depth) == 2) e.form = std::max(e.form, 2);   // the summit's guardians crackle with the storm
    e.elite = false;
    const FormDef& d = Form(e);
    const float m = rpg::EnemyMult(th);
    e.scale = d.scale;
    const float w = (kind == 5 ? 50.0f : 62.0f) * e.scale, h = (kind == 5 ? 94.0f : 80.0f) * e.scale;
    e.box = { found * (float)TILE + 16 - w / 2, gy - h, w, h };
    const float tough = kind == 5 ? 1.35f : 1.0f, punch = kind == 5 ? 1.15f : 1.0f;   // balance: sentinels are the toughest regulars (hero damage now grows with level)
    e.maxHp = e.hp = d.hp * m * tough;
    e.dmg = d.dmg * rpg::EnemyHitMult(th) * punch;
    e.speed = d.speed;
    e.xp = rpg::EnemyXp(d.xp, depth, pl.level);
    e.homeX = e.box.x;
    e.ai = Enemy::Chase;
    e.bcd = rng.Float(0.8f, 1.6f);
    e.facing = Center(pl.box).x < e.box.x ? -1 : 1;
    e.uid = ++uidNext;
    enemies.push_back(e);
    Burst({ Center(e.box).x, e.box.y + e.box.h }, { 120, 110, 100, 255 }, 10, 90);
}

void Game::ShowHeavyHint(const Enemy& e) {
    const bool sentinel = e.kind == 5;
    heavyHint[sentinel ? 0 : 1] = true;
    Notice(TextFormat("%s: %s", Form(e).name, sentinel ? "Jump or roll through shockwaves" : "Fire stops its healing"),
           sentinel ? Color{255,190,110,255} : Color{190,230,140,255});
    heavyNotice = true;
}

// Ruin Sentinel: a carved stone guardian with a great maul. Slow. Up close it sweeps (knocks you back hard);
// a little further out it raises the maul and SLAMS - a heavy hit in front and shockwaves running along the
// ground both ways (jump them or roll). Frost slows it; roots can't hold it.
void Game::UpdateSentinel(Enemy& e, float dt) {
    const Vec pc = Center(pl.box), ec = Center(e.box);
    e.vel.y = std::min(e.vel.y + GRAVITY * dt, MAX_FALL);
    e.freezeT = std::min(e.freezeT, 0.5f); e.rootT = 0; e.stunT = std::min(e.stunT, 0.4f);
    const bool held = e.freezeT > 0 || e.stunT > 0;
    const float dx = pc.x - ec.x, adx = std::fabs(dx), ady = std::fabs(pc.y - ec.y);
    const int toward = dx < 0 ? -1 : 1;
    const bool sees = adx < BOW_RANGE && ady < 620 && state == State::Playing;   // heavies notice a hero high above (and throw)
    const float slow = e.slowT > 0 ? 0.55f : 1.0f;
    const float rage = e.hp < e.maxHp * 0.4f ? 1.25f : 1.0f;            // cracked and glowing: quicker below 40%
    if (held) { e.vel.x = 0; if (e.ai == Enemy::Windup) e.aiT += dt; }  // frozen mid-swing: the swing waits
    else if (HeavyMove(e, dt)) {}
    else if (e.ai == Enemy::Windup) {
        e.vel.x = 0;
        if (e.aiT <= 0) {
            const float reach = (e.bstate == 1 ? 74.0f : 88.0f) * e.scale;
            Box hit{ e.facing > 0 ? e.box.x + e.box.w * 0.5f : e.box.x + e.box.w * 0.5f - reach, e.box.y + e.box.h * (e.bstate == 1 ? 0.55f : 0.2f), reach, e.box.h * (e.bstate == 1 ? 0.5f : 0.7f) };
            if (e.bstate == 1) {                                    // SLAM
                const Vec at = { ec.x + e.facing * 54.0f * e.scale, e.box.y + e.box.h };
                if (Overlap(hit, pl.box) && pl.rollT <= 0) DamagePlayer(e.dmg * 1.4f, (float)e.facing);
                Shock w; w.pos = at; w.dmg = e.dmg * 0.6f; w.speed = 290.0f * rage; w.life = 1.15f;
                w.dir = -1; shocks.push_back(w); w.dir = 1; shocks.push_back(w);
                Sfx("explode_big", at, 0.75f, 0.55f); Sfx("rock_smash", at, 1.0f, 0.5f);
                Event(EV_LAND, at, 1400);
                Burst(at, { 150, 140, 125, 255 }, 18, 240);
                shake = std::max(shake, 0.35f);
                e.ai = Enemy::Recover; e.aiT = 1.0f / rage; e.bcd = 1.3f / rage;
            } else {                                                // SWEEP: a wide sideways swing that throws you back
                Sfx("swing", ec, 1.0f, 0.45f);
                if (Overlap(hit, pl.box) && pl.rollT <= 0) { DamagePlayer(e.dmg, (float)e.facing); pl.vel.x = e.facing * 460.0f; pl.vel.y = -220.0f; }
                e.ai = Enemy::Recover; e.aiT = 0.65f / rage; e.bcd = 1.0f / rage;
            }
        }
    } else if (e.ai == Enemy::Recover) {
        e.vel.x = 0;
        if (e.aiT <= 0) e.ai = Enemy::Chase;
    } else {
        e.ai = Enemy::Chase;
        e.bcd -= dt;
        if (sees) {
            e.facing = toward;
            const float feetGap = std::fabs((e.box.y + e.box.h) - (pl.box.y + pl.box.h));   // standing on the same level?
            if (e.bcd <= 0 && e.onGround && feetGap < 40 && adx < 150 * e.scale && (adx < 80 || (LedgeAhead(e, toward) == 0 && !lvl.IsSolid((int)((toward > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE), (int)((e.box.y + e.box.h - 2) / TILE))))) {
                e.ai = Enemy::Windup;
                if (adx < 72 * e.scale && rng.Chance(0.55f)) { e.bstate = 2; e.aiT = 0.55f / rage; }
                else { e.bstate = 1; e.aiT = 0.95f / rage; Sfx("rock_smash", ec, 0.5f, 0.4f); }
                e.vel.x = 0;
            } else HeavyChase(e, dt, toward, adx > 64 * e.scale, adx, e.speed * slow * rage);
        } else e.vel.x = 0;
    }
    world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, (e.ai == Enemy::Lunge && (e.bstate == 5 || e.bstate == 6) && e.vel.y < 0) || e.climbing);   // rising through planks on a hop / leap, or dropping off one
    if (e.box.y > lvl.PixelH() + 64) { PitDeath(e, true); return; }   // a heavy only ends up in a pit through the hero
    if (Overlap(e.box, pl.box) && pl.rollT <= 0 && pl.invuln <= 0) DamagePlayer(e.dmg * 0.3f, (float)toward);
    e.lastHitT += dt;
}

// Barrow Troll: huge, hunched, carries a club. Lowers its head and CHARGES across the room (a heavy hit that flings
// you), hurls chunks of rubble from range, and smashes the ground up close. It regenerates quickly - unless it has
// been burned in the last few seconds (fire arrows, the Golemheart Blade, Firebolt).
void Game::UpdateTroll(Enemy& e, float dt) {
    const Vec pc = Center(pl.box), ec = Center(e.box);
    e.vel.y = std::min(e.vel.y + GRAVITY * dt, MAX_FALL);
    e.freezeT = std::min(e.freezeT, 0.6f); e.rootT = 0; e.stunT = std::min(e.stunT, 0.5f);
    if (e.burnT > 0) e.bt = 4.0f;                                       // fire wounds stop the healing for a while
    else e.bt = std::max(0.0f, e.bt - dt);
    if (e.bt <= 0 && e.hp < e.maxHp && e.lastHitT > 0.6f) {            // regeneration
        e.hp = std::min(e.maxHp, e.hp + e.maxHp * 0.03f * dt);
        if (rng.Chance(dt * 8)) Burst({ e.box.x + rng.Float(0, e.box.w), e.box.y + rng.Float(0, e.box.h * 0.7f) }, { 120, 230, 110, 255 }, 1, 40);
        e.orbitA -= dt;
        if (e.orbitA <= 0 && e.hp < e.maxHp * 0.9f) { Text({ ec.x, e.box.y - 14 }, "REGENERATING", { 140, 235, 120, 255 }); e.orbitA = 3.0f; }
    }
    const bool held = e.freezeT > 0 || e.stunT > 0;
    const float dx = pc.x - ec.x, adx = std::fabs(dx), ady = std::fabs(pc.y - ec.y);
    const int toward = dx < 0 ? -1 : 1;
    const bool sees = adx < BOW_RANGE && ady < 620 && state == State::Playing;   // heavies notice a hero high above (and throw)
    const float slow = e.slowT > 0 ? 0.55f : 1.0f;
    if (held) { e.vel.x = 0; if (e.ai == Enemy::Lunge && e.bstate == 1) { e.ai = Enemy::Recover; e.aiT = 0.5f; } }
    else if (HeavyMove(e, dt)) {}
    else if (e.ai == Enemy::Windup) {
        e.vel.x = 0;
        if (e.aiT <= 0) {
            if (e.bstate == 1) {                                    // CHARGE: off it goes
                e.ai = Enemy::Lunge; e.aiT = 1.25f; e.dealtHit = false;
                Sfx("wolf_growl", ec, 1.0f, 0.4f);
            } else if (e.bstate == 3) {                             // RUBBLE: a big lob at where the hero will be
                Vec hand = { ec.x + e.facing * 16.0f * e.scale, e.box.y - 6 };
                float T = std::clamp(adx / 300.0f, 0.55f, 1.3f) + std::max(0.0f, ec.y - pc.y - 60.0f) / 700.0f;   // high targets: a taller arc that comes down on them
                Vec tgt = { pc.x + pl.vel.x * T * 0.45f + rng.Float(-12, 12), pc.y };
                Rock r; r.pos = hand; r.dmg = e.dmg * 0.9f; r.type = 3; r.origin = hand; r.range = BOW_RANGE;
                r.vel = { (tgt.x - hand.x) / T, (tgt.y - hand.y) / T - 0.5f * ROCK_G * T };
                r.spin = rng.Float(-8, 8);
                rocks.push_back(r);
                Sfx("throw", hand, 0.9f, 0.55f);
                e.ai = Enemy::Recover; e.aiT = 0.6f; e.bcd = 1.4f;
            } else {                                                // SMASH: the club comes down in front
                const float reach = 80.0f * e.scale;
                Box hit{ e.facing > 0 ? e.box.x + e.box.w * 0.5f : e.box.x + e.box.w * 0.5f - reach, e.box.y + e.box.h * 0.4f, reach, e.box.h * 0.65f };
                const Vec at = { ec.x + e.facing * 50.0f * e.scale, e.box.y + e.box.h };
                if (Overlap(hit, pl.box) && pl.rollT <= 0) { DamagePlayer(e.dmg * 1.3f, (float)e.facing); pl.vel.x = e.facing * 300.0f; }
                Sfx("rock_smash", at, 1.0f, 0.6f); Event(EV_LAND, at, 1100);
                Burst(at, { 110, 100, 90, 255 }, 14, 200);
                shake = std::max(shake, 0.25f);
                e.ai = Enemy::Recover; e.aiT = 0.7f; e.bcd = 1.1f;
            }
        }
    } else if (e.ai == Enemy::Lunge) {                              // charging: unstoppable until it hits, a wall, an edge or runs out
        const int ledge = LedgeAhead(e, e.facing);
        const bool wall = lvl.IsSolid((int)((e.facing > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE), (int)((e.box.y + e.box.h * 0.5f) / TILE));
        e.vel.x = e.facing * 430.0f * slow;
        if (!e.dealtHit && Overlap(e.box, pl.box) && pl.rollT <= 0) {
            DamagePlayer(e.dmg * 1.5f, (float)e.facing); pl.vel.x = e.facing * 560.0f; pl.vel.y = -280.0f;
            e.dealtHit = true; shake = std::max(shake, 0.3f);
        }
        if (rng.Chance(dt * 20)) Burst({ ec.x - e.facing * 20.0f, e.box.y + e.box.h }, { 120, 110, 95, 255 }, 1, 80);
        if (e.aiT <= 0 || ledge != 0 || wall || e.dealtHit) {
            if (wall) { Sfx("rock_smash", ec, 0.9f, 0.5f); shake = std::max(shake, 0.25f); e.stunT = 0.8f; Text({ ec.x, e.box.y - 14 }, "DAZED", { 255, 230, 140, 255 }); }
            e.vel.x = 0; e.ai = Enemy::Recover; e.aiT = 1.1f; e.bcd = 1.3f;      // winded: the moment to punish it
        }
    } else if (e.ai == Enemy::Recover) {
        e.vel.x *= 0.8f;
        if (e.aiT <= 0) e.ai = Enemy::Chase;
    } else {
        e.ai = Enemy::Chase;
        e.bcd -= dt;
        if (sees) {
            e.facing = toward;
            const float feetGap = std::fabs((e.box.y + e.box.h) - (pl.box.y + pl.box.h));
            if (e.bcd <= 0 && e.onGround && feetGap < 40) {
                if (adx < 82 * e.scale && ady < 80) { e.ai = Enemy::Windup; e.bstate = 4; e.aiT = 0.6f; }
                else if (adx > 150 && adx < 440 && ady < 50 && LedgeAhead(e, toward) == 0 && rng.Chance(0.6f)) {
                    e.ai = Enemy::Windup; e.bstate = 1; e.aiT = 0.75f;
                    Sfx("wolf_growl", ec, 1.0f, 0.35f); Text({ ec.x, e.box.y - 14 }, "ROAR!", { 255, 150, 90, 255 });
                } else if (adx > 190) { e.ai = Enemy::Windup; e.bstate = 3; e.aiT = 0.75f; }
                else e.bcd = 0.3f;
                if (e.ai == Enemy::Windup) e.vel.x = 0;
            }
            if (e.ai == Enemy::Chase) HeavyChase(e, dt, toward, adx > 70 * e.scale, adx, e.speed * slow);
        } else e.vel.x = 0;
    }
    world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, (e.ai == Enemy::Lunge && (e.bstate == 5 || e.bstate == 6) && e.vel.y < 0) || e.climbing);   // rising through planks on a hop / leap, or dropping off one
    if (e.box.y > lvl.PixelH() + 64) { PitDeath(e, true); return; }   // a heavy only ends up in a pit through the hero
    if (e.ai != Enemy::Lunge && Overlap(e.box, pl.box) && pl.rollT <= 0 && pl.invuln <= 0) DamagePlayer(e.dmg * 0.3f, (float)toward);
    e.lastHitT += dt;
}

// ---------------------------------------------------------------- mobility shared by the heavies
// High ground is no refuge: a heavy hops up steps of 1-3 rows, LEAPS onto a ledge (or over a gap) where the hero
// stands - a glowing mark shows where it will land, and the landing slams out shockwaves - and when it truly can't
// reach the hero it rips up a block of stone and throws it. Kept out of reach for a while, it walks faster.
bool Game::HeavyMove(Enemy& e, float dt) {
    const Vec ec = Center(e.box);
    e.jumpT += dt;
    if (e.ai == Enemy::Windup && (e.bstate == 5 || e.bstate == 6 || e.bstate == 7)) {
        e.vel.x = 0;
        if (e.aiT > 0) return true;
        if (e.bstate == 5) {                                       // HOP up the step in front
            const float up = std::clamp((e.box.y + e.box.h) - e.climbFromY, (float)TILE, 3.0f * TILE);   // height of the step / plank top
            e.vel.y = -std::sqrt(2 * GRAVITY * (up + 22.0f));
            e.vel.x = e.facing * std::max(e.speed, 150.0f);
            e.ai = Enemy::Lunge; e.aiT = 1.2f;
            Sfx("rock_smash", ec, 0.45f, 0.55f);
        } else if (e.bstate == 6) {                                // LEAP at the marked spot
            const float dx = e.homeX - ec.x, dy = e.climbFromY - (e.box.y + e.box.h);
            const float T = std::clamp(0.55f + std::fabs(dx) / 900.0f + std::max(0.0f, -dy) / 1200.0f, 0.6f, 0.95f);
            e.vel.x = dx / T; e.vel.y = dy / T - 0.5f * GRAVITY * T;
            e.facing = dx < 0 ? -1 : 1;
            e.ai = Enemy::Lunge; e.aiT = 1.6f;
            Sfx("swing", ec, 1.0f, 0.4f); Burst({ ec.x, e.box.y + e.box.h }, { 130, 120, 105, 255 }, 12, 160);
        } else {                                                   // THROW the block it tore out of the ground
            const Vec pc = Center(pl.box);
            Vec hand = { ec.x, e.box.y - 10 };
            const float T = std::clamp(std::fabs(pc.x - hand.x) / 300.0f, 0.6f, 1.3f) + std::max(0.0f, hand.y - pc.y - 60.0f) / 700.0f;
            Vec tgt = { pc.x + pl.vel.x * T * 0.4f, pc.y };
            Rock r; r.pos = hand; r.dmg = e.dmg * 0.9f; r.type = 3; r.origin = hand; r.range = BOW_RANGE; r.spin = rng.Float(-6, 6);
            r.vel = { (tgt.x - hand.x) / T, (tgt.y - hand.y) / T - 0.5f * ROCK_G * T };
            rocks.push_back(r);
            Sfx("throw", hand, 1.0f, 0.45f);
            e.ai = Enemy::Recover; e.aiT = 0.6f; e.bcd = std::max(e.bcd, 0.8f);
        }
        return true;
    }
    if (e.ai == Enemy::Lunge && (e.bstate == 5 || e.bstate == 6)) {
        if (e.bstate == 5 && !e.onGround) e.vel.x = e.facing * std::max(e.speed, 150.0f);   // keep pressing over the lip
        const bool landed = e.onGround && e.aiT < (e.bstate == 5 ? 1.1f : 1.5f);
        if (!landed && e.aiT > -1.0f) return true;
        const Vec at = { ec.x, e.box.y + e.box.h };
        if (e.bstate == 6) {                                       // the landing slam
            const Vec pc = Center(pl.box);
            if (std::fabs(pc.x - at.x) < 78 * e.scale && std::fabs(pl.box.y + pl.box.h - at.y) < 50 && pl.rollT <= 0)
                DamagePlayer(e.dmg * 1.2f, pc.x < at.x ? -1.0f : 1.0f);
            Shock w; w.pos = at; w.dmg = e.dmg * 0.6f; w.speed = 270.0f; w.life = 0.9f;
            w.dir = -1; shocks.push_back(w); w.dir = 1; shocks.push_back(w);
            Sfx("explode_big", at, 0.8f, 0.5f); Sfx("rock_smash", at, 1.0f, 0.45f);
            Event(EV_LAND, at, 1700);
            Burst(at, { 150, 138, 120, 255 }, 24, 260);
            shake = std::max(shake, 0.4f);
            e.ai = Enemy::Recover; e.aiT = 0.9f; e.bcd = std::max(e.bcd, 0.9f); e.jumpT = 0;
        } else {
            Sfx("rock_smash", at, 0.6f, 0.5f); Burst(at, { 140, 130, 115, 255 }, 8, 120);
            shake = std::max(shake, 0.12f);
            e.ai = Enemy::Chase;
        }
        e.vel.x = 0;
        return true;
    }
    return false;
}

void Game::HeavyChase(Enemy& e, float dt, int toward, bool walk, float adx, float spd) {
    const float rise = (e.box.y + e.box.h) - (pl.box.y + pl.box.h);      // > 0: the hero stands higher
    const int ledge = LedgeAhead(e, toward);
    const int frontCol = (int)((toward > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE), footRow = (int)((e.box.y + e.box.h + 2) / TILE);
    int step = 0; while (step < 6 && lvl.IsSolid(frontCol, footRow - 1 - step)) ++step;
    int plank = 0;                                                       // a one-way plank across its path, too low to pass under
    for (int r = footRow - 1; r >= footRow - 4 && !plank; --r)
        if (lvl.At(frontCol, r) == world::Platform && !lvl.IsBridge(frontCol, r) && r * (float)TILE + 9 > e.box.y) plank = footRow - r;
    if (e.climbing) {                                                    // dropping through a plank: straight down until the head is clear of it
        if (e.box.y >= e.climbFromY || e.onGround) e.climbing = false;
        else { e.vel.x = 0; return; }
    }
    const int under = (int)((e.box.y + e.box.h + 2) / TILE), uc = (int)(Center(e.box).x / TILE);
    if (e.onGround && !e.climbing && rise < -40 && lvl.At(uc, under) == world::Platform && !lvl.IsBridge(uc, under)) {
        bool room = true;                                                // the hero is below: drop through the plank if there's room under it
        for (int c = (int)(e.box.x / TILE); c <= (int)((e.box.x + e.box.w - 0.01f) / TILE); ++c) {   // (under every column the body covers)
            if (lvl.At(c, under) == world::Solid) { room = false; break; }
            int floor = under + 1;
            while (floor < lvl.h && lvl.At(c, floor) == world::Empty) ++floor;
            if ((floor - under) * (float)TILE - 9 < e.box.h + 4) room = false;
        }
        if (room) { e.climbing = true; e.climbFromY = under * (float)TILE + 10; e.vel.y = 60; e.vel.x = 0; e.onGround = false; return; }
        walk = true;                                                     // too low to stand under: walk off its end instead
        if (adx < 8) toward = e.facing;
    }
    const bool cutOff = step > 3 || ledge != 0 || rise > 40;               // can't simply walk up to the hero
    e.stuckT = cutOff ? e.stuckT + dt : std::max(0.0f, e.stuckT - 2 * dt);
    const float hurry = e.stuckT > 3.0f ? 1.18f : 1.0f;
    if (e.bcd <= 0 && e.onGround && pl.onGround && state == State::Playing) {
        const bool leapUp = rise > 50 && rise <= 190 && adx <= 250;
        const bool leapAcross = (ledge != 0 || step > 3) && adx <= 270 && rise > -220 && rise <= 190;
        if ((leapUp || leapAcross) && e.jumpT > 2.2f) {
            e.ai = Enemy::Windup; e.bstate = 6; e.aiT = 1.0f; e.vel.x = 0;
            e.homeX = Center(pl.box).x; e.climbFromY = pl.box.y + pl.box.h;   // the marked landing spot
            Sfx("rock_smash", Center(e.box), 0.6f, 0.35f);
            return;
        }
        const bool unreachable = rise > 190 || ((ledge != 0 || step > 3) && adx > 270);
        if (unreachable && adx < BOW_RANGE && e.throwCd <= 0) {
            e.ai = Enemy::Windup; e.bstate = e.kind == 6 ? 3 : 7; e.aiT = e.kind == 6 ? 0.75f : 0.9f; e.vel.x = 0;
            e.throwCd = 3.0f;
            Burst({ Center(e.box).x + toward * 20.0f, e.box.y + e.box.h }, { 130, 120, 105, 255 }, 10, 140);
            Sfx("rock_smash", Center(e.box), 0.7f, 0.6f);
            return;
        }
    }
    e.throwCd -= dt;
    const bool wantPlank = plank >= 1 && plank <= 3 && (rise > 40 || adx > 160);   // a hero sheltering just under a low plank gets the slam instead
    if (walk && e.onGround && ((step >= 1 && step <= 3) || (step == 0 && wantPlank))) {   // a step or a low plank: crouch and hop up onto it
        e.ai = Enemy::Windup; e.bstate = 5; e.aiT = 0.22f; e.vel.x = 0; e.facing = toward;
        e.climbFromY = (footRow - (step ? step : plank)) * (float)TILE;
        return;
    }
    e.vel.x = (walk && ledge == 0 && step == 0 && plank == 0) ? toward * spd * hurry : 0.0f;
}
