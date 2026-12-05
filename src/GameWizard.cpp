#include "GameInternal.h"

// Reserve a clear approach and headroom for a full jump on the first ruins wave.
void Game::PlaceWizardEncounter() {
    if (depth < 7 || depth > 9 || lvl.spawns.empty()) return;
    const int target = int(lvl.spawns.front().x / TILE);
    int best = -1;
    for (int x = int(lvl.start.x / TILE) + 7; x < lvl.w - 6; ++x) {
        int row = lvl.surf[x];
        if (row < 5 || (best >= 0 && std::abs(best - target) <= std::abs(x - target))) continue;
        bool open = true;
        for (int c = x - 5; c <= x + 1 && open; ++c) {
            open = lvl.surf[c] == row && lvl.IsSolid(c, row) && !lvl.IsLava(c) && !lvl.InLair(c) && !lvl.IsBridge(c, row);
            for (int y = row - 1; y >= row - 5 && open; --y) open = lvl.At(c, y) == world::Empty;
        }
        if (open) best = x;
    }
    if (best >= 0) lvl.spawns.front() = { (best + .5f) * TILE, float(lvl.surf[best] * TILE) };
}

void Game::SpawnWizard(world::Vec feet, float th) {
    Enemy e;
    e.kind = SkeletonWizard;
    e.box = { feet.x - 10, feet.y - 48, 20, 48 };
    e.hp = e.maxHp = Form(e).hp * rpg::EnemyMult(th);
    e.dmg = Form(e).dmg * rpg::EnemyHitMult(th) * RegularHit();
    e.speed = Form(e).speed;
    e.xp = rpg::EnemyXp(Form(e).xp, depth, pl.level);
    e.uid = ++uidNext;
    e.facing = Center(pl.box).x < feet.x ? -1 : 1;
    e.onGround = true;
    e.throwCd = .45f;
    e.ai = Enemy::Chase;
    enemies.push_back(e);
}

void Game::UpdateWizard(Enemy& e, float dt) {
    const Vec hero = Center(pl.box), center = Center(e.box);
    float dx = hero.x - center.x;
    int toward = dx < 0 ? -1 : 1;
    const float adx = std::fabs(dx);
    const float castY = e.box.y + e.box.h - 29;
    e.throwCd -= dt;
    e.levitCd -= dt;
    e.wardFx -= dt;
    e.vel.x = 0;
    const bool held = e.freezeT > 0 || e.stunT > 0 || e.rootT > 0;
    const bool sameLane = std::fabs(hero.y - castY) < 35;
    const bool clear = LineClear({ center.x + 14 * e.facing, castY }, hero);
    const bool aware = adx < BOW_RANGE * 1.15f && std::fabs(hero.y - center.y) < 420 && state == State::Playing;
    // Levitation: when the hero is on another lane or out of sight, rise and float into a casting spot.
    if (!e.levit) {
        const bool cutOff = aware && !held && (!sameLane || !clear) && e.onGround;
        e.levitT = cutOff ? e.levitT + dt : 0;
        if (e.levitT > 0.6f && e.levitCd <= 0 && e.ai != Enemy::Windup) {
            e.levit = true;
            e.levitT = 0;
            e.vel.y = -60;
            Sfx("fire_cast", center, .4f, 1.6f);
        }
    }
    if (e.levit) {
        e.levitT += dt;
        bool ground = false;
        const int cx = int(center.x / TILE), fr = int((e.box.y + e.box.h) / TILE);
        for (int r = fr; r <= fr + 1 && !ground; ++r)
            ground = r >= 0 && r < lvl.h && cx >= 0 && cx < lvl.w && lvl.At(cx, r) != world::Empty && !lvl.IsLava(cx);
        if (held || e.levitT > 9.f || (!aware && e.levitT > 2.f) || (sameLane && clear && ground && e.levitT > 1.f)) {
            e.levit = false;
            e.levitCd = held ? 2.5f : 3.5f;
        }
    }
    if (e.levit)
        e.vel.y = 0;
    else
        e.vel.y = std::min(e.vel.y + GRAVITY * dt, MAX_FALL);
    if (held) {
        if (e.ai == Enemy::Windup) {
            e.ai = Enemy::Recover;
            e.aiT = .65f;
        }
    } else if (e.ai == Enemy::Windup) {
        if (e.aiT <= 0) {
            Rock shot;
            shot.type = WizardFireball;
            shot.dmg = e.dmg;
            shot.pos = { center.x + 14 * e.facing, castY };
            shot.vel = { 205.f * e.facing, 0 };
            shot.life = BOW_RANGE / 205.f + 0.1f;
            shot.origin = shot.pos;
            shot.range = BOW_RANGE;
            rocks.push_back(shot);
            Sfx("fire_cast", shot.pos, .62f, 1.28f);
            e.ai = Enemy::Recover;
            e.aiT = .70f;
            e.throwCd = 2.15f;
        }
    } else if (e.ai == Enemy::Recover) {
        if (e.aiT <= 0) e.ai = Enemy::Chase;
    } else {
        e.facing = toward;
        if (sameLane && clear && adx <= BOW_RANGE && e.throwCd <= 0 && (e.onGround || e.levit) && state == State::Playing) {
            e.ai = Enemy::Windup;
            e.aiT = WizardWindup;
            Sfx("fire_cast", center, .54f, .65f);
        } else if (e.levit) { // float to ~220 px from the hero, at his casting height
            const float tx = hero.x - toward * 220.f;
            const float fx = tx - center.x, fy = (hero.y - castY);
            const float sp = e.speed * 0.9f * (e.slowT > 0 ? .5f : 1.f);
            e.vel.x = std::fabs(fx) > 12 ? (fx < 0 ? -sp : sp) : 0;
            e.vel.y = std::fabs(fy) > 4 ? std::clamp(fy * 3.f, -sp, sp) : 0;
        } else if (aware && (adx > 280 || !sameLane || !clear) && adx > 60 && LedgeAhead(e, toward) == 0)
            e.vel.x = toward * e.speed * (e.slowT > 0 ? .5f : 1.f);
    }
    world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, e.levit);
    if (e.levit) e.onGround = false;
    if (e.box.y > lvl.PixelH() + 64) PitDeath(e, e.lastHitT < 1.5f);
    e.lastHitT += dt;
}

// Hero hangs 4 tiles above the wizard: he should levitate up toward the hero's lane; spell damage on him is warded while aloft.
bool Game::TestWizardLevit() {
    StartRun();
    enemies.clear();
    rocks.clear();
    const world::Box hb = pl.box;
    const Vec feet = { hb.x + hb.w * .5f + 260, hb.y + hb.h };
    SpawnWizard(feet, threat);
    if (enemies.empty()) return false;
    {
        Enemy& w = enemies.back();
        w.hp = w.maxHp = 1e6f;
    }
    pl.box.y = hb.y - 4 * TILE;
    pl.box.x = hb.x;
    const float y0 = enemies.back().box.y;
    bool rose = false;
    float best = 0;
    for (int f = 0; f < 360; ++f) {
        pl.box = hb;
        pl.box.y = hb.y - 4 * TILE;
        pl.vel = {};
        pl.hp = pl.st.MaxHp();
        UpdateEnemies(1.f / 60);
        rocks.clear();
        if (enemies.empty()) break;
        rose |= enemies.back().levit;
        best = std::max(best, y0 - enemies.back().box.y);
    }
    if (enemies.empty()) return false;
    Enemy& w = enemies.back();
    w.levit = true;
    float h = w.hp;
    DamageEnemy(w, 100, false, 0, false, true);
    const float warded = h - w.hp;
    h = w.hp;
    DamageEnemy(w, 100, false, 0, false, false);
    const float physical = h - w.hp;
    std::printf("wizard levitate: rose %d by %.0f px, spell hit %.0f vs physical %.0f\n", rose, best, warded, physical);
    return rose && best > 2.5f * TILE && warded < 30 && physical > 99;
}
