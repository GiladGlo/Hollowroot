#include "Game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

using world::Box;
using world::Vec;
using world::TILE;

namespace {

struct FormDef { const char* name; float hp, dmg, speed, scale; int xp; Color body, eye; };
// Wolf family: Base -> Evolved (+60%) -> Corrupted (+150%)
const FormDef WOLF[3] = {
    { "Wolf",        30, 8,  140, 1.00f, 12, { 128, 116, 104, 255 }, { 250, 220, 120, 255 } },
    { "Dire Wolf",   48, 13, 165, 1.25f, 22, {  86,  76,  98, 255 }, { 255, 150,  60, 255 } },
    { "Shadow Wolf", 75, 20, 190, 1.40f, 40, {  44,  34,  66, 255 }, { 255,  40,  60, 255 } },
};

bool Overlap(const Box& a, const Box& b) {
    return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
}
float Approach(float v, float target, float step) {
    return v < target ? std::min(v + step, target) : std::max(v - step, target);
}
Vec Center(const Box& b) { return { b.x + b.w / 2, b.y + b.h / 2 }; }
const char* BiomeName(int d) {
    if (d <= 3) return "Whispering Forest";
    if (d <= 6) return "Rootways";
    if (d <= 9) return "Crystal Caves";
    return "Abyssal Caverns";
}

bool KLeft()    { return IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT); }
bool KRight()   { return IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT); }
bool KDown()    { return IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN); }
bool KJumpP()   { return IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_UP); }
bool KJumpH()   { return IsKeyDown(KEY_SPACE) || IsKeyDown(KEY_W) || IsKeyDown(KEY_UP); }
bool KAttack()  { return IsKeyPressed(KEY_J) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT); }
bool KBow()     { return IsKeyPressed(KEY_K) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT); }
bool KRoll()    { return IsKeyPressed(KEY_LEFT_SHIFT) || IsKeyPressed(KEY_L); }

constexpr float GRAVITY = 1800.0f, JUMP_V = 635.0f, MAX_FALL = 900.0f;

} // namespace

// ---------------------------------------------------------------- flow

void Game::Init() {
    state = State::Title;
    rng = rpg::Rng(std::random_device{}());
    runSeed = (uint32_t)rng.Int(1, 1 << 30);
    lvl = world::Generate(runSeed, 1);   // background for title screen
    cam = { lvl.start.x + 200, lvl.PixelH() - VH / 2.0f };
}

void Game::StartRun() {
    runSeed = (uint32_t)rng.Int(1, 1 << 30);
    pl.hp = pl.st.MaxHp();
    pl.stamina = 30;
    kills = 0;
    EnterDepth(1);
    state = State::Playing;
}

void Game::DebugStartAtWave(int d) {
    StartRun();
    if (d > 1) EnterDepth(d);
    pl.box.x = lvl.spawns[0].x - 200;
    pl.box.y = lvl.GroundYNear((int)(pl.box.x / TILE)) - pl.box.h;
    cam = Center(pl.box);
    banner = 0;
}

bool Game::DebugWarpToPlatform(int k) {
    int n = 0;
    for (int x = 1; x < lvl.w; ++x)
        for (int y = 0; y < lvl.h; ++y)
            if (lvl.At(x, y) == world::Platform && lvl.At(x - 1, y) != world::Platform) {
                if (n++ < k) continue;
                pl.box.x = x * (float)TILE + 20; pl.box.y = y * (float)TILE - pl.box.h; pl.vel = {};
                cam = Center(pl.box);
                enemies.clear();
                waveDone.assign(waveDone.size(), true);
                return true;
            }
    return false;
}

void Game::EnterDepth(int d) {
    depth = d;
    lvl = world::Generate(runSeed + (uint32_t)d * 101u, d);
    threat = rpg::Threat(depth, pl.level);
    enemies.clear(); arrows.clear(); orbs.clear(); parts.clear(); texts.clear();
    waveDone.assign(lvl.spawns.size(), false);
    pl.box.x = lvl.start.x - pl.box.w / 2;
    pl.box.y = lvl.start.y - pl.box.h;
    pl.vel = {};
    pl.lastSafe = { pl.box.x, pl.box.y };
    pl.facing = 1;
    cam = Center(pl.box);
    banner = 3.0f;
}

void Game::Update(float dt) {
    time += dt;
    switch (state) {
    case State::Title:
        cam.x += 40 * dt;
        if (cam.x > lvl.PixelW() - VW) cam.x = VW / 2.0f;
        if (IsKeyPressed(KEY_ENTER)) StartRun();
        if (IsKeyPressed(KEY_ESCAPE)) wantQuit = true;
        return;
    case State::Paused:
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) state = State::Playing;
        if (IsKeyPressed(KEY_Q)) { state = State::Title; }
        return;
    case State::CharPanel: {
        if (IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_C) || IsKeyPressed(KEY_ESCAPE)) state = State::Playing;
        int* attr[5] = { &pl.st.str, &pl.st.dex, &pl.st.intl, &pl.st.vit, &pl.st.agi };
        for (int i = 0; i < 5; ++i)
            if (pl.attrPoints > 0 && IsKeyPressed(KEY_ONE + i)) {
                (*attr[i])++; pl.attrPoints--;
                if (i == 3) pl.hp += 10;
            }
        return;
    }
    case State::Dead:
        if (IsKeyPressed(KEY_ENTER)) StartRun();
        return;
    case State::Playing: break;
    }

    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) { state = State::Paused; return; }
    if (IsKeyPressed(KEY_TAB) || IsKeyPressed(KEY_C)) { state = State::CharPanel; return; }

    if (hitStop > 0) { hitStop -= dt; return; }
    banner = std::max(0.0f, banner - dt);
    shake  = std::max(0.0f, shake - dt);

    UpdatePlayer(dt);
    UpdateWaves();
    UpdateEnemies(dt);
    UpdateProjectiles(dt);

    for (auto& p : parts) { p.vel.y += 400 * dt; p.pos.x += p.vel.x * dt; p.pos.y += p.vel.y * dt; p.life -= dt; }
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Particle& p) { return p.life <= 0; }), parts.end());
    for (auto& t : texts) { t.t += dt; t.pos.y -= 30 * dt; }
    texts.erase(std::remove_if(texts.begin(), texts.end(), [](const FloatTxt& t) { return t.t > 1.0f; }), texts.end());

    // Camera with look-ahead
    Vec pc = Center(pl.box);
    float tx = pc.x + pl.facing * 40, ty = pc.y - 20;
    float k = std::min(1.0f, 6.0f * dt);
    cam.x += (tx - cam.x) * k;
    cam.y += (ty - cam.y) * k;
    cam.x = std::clamp(cam.x, VW / 2.0f, lvl.PixelW() - VW / 2.0f);
    cam.y = std::clamp(cam.y, VH / 2.0f, lvl.PixelH() - VH / 2.0f);

    // Exit portal
    Vec feet = { pc.x, pl.box.y + pl.box.h };
    if (std::fabs(feet.x - lvl.exit.x) < 22 && std::fabs(feet.y - lvl.exit.y) < 40) {
        pl.hp = std::min(pl.st.MaxHp(), pl.hp + pl.st.MaxHp() * 0.3f);
        EnterDepth(depth + 1);
    }

    if (pl.hp <= 0) {
        lostXp = pl.xp / 2;          // lose half the progress toward next level, never a level
        pl.xp -= lostXp;
        state = State::Dead;
    }
}

// ---------------------------------------------------------------- player

void Game::UpdatePlayer(float dt) {
    Player& p = pl;
    const rpg::Stats& st = p.st;
    p.invuln = std::max(0.0f, p.invuln - dt);
    p.hurtFlash = std::max(0.0f, p.hurtFlash - dt);
    p.rollCd = std::max(0.0f, p.rollCd - dt);
    p.bowCd = std::max(0.0f, p.bowCd - dt);
    p.bowAnim = std::max(0.0f, p.bowAnim - dt);
    p.comboWindow = std::max(0.0f, p.comboWindow - dt);
    p.jumpBuf = std::max(0.0f, p.jumpBuf - dt);
    p.dropT = std::max(0.0f, p.dropT - dt);

    Input in;
    if (bot) in = BotInput(dt);
    else in = { KLeft(), KRight(), KDown(), KJumpP(), KJumpH(), KAttack(), KBow(), KRoll() };
    int dir = (in.right ? 1 : 0) - (in.left ? 1 : 0);

    // Roll
    if (in.roll && p.rollT <= 0 && p.rollCd <= 0 && p.stamina >= 10) {
        p.rollT = 0.30f; p.rollCd = st.RollCooldown(); p.stamina -= 10; p.staminaDelay = 0.6f;
        p.invuln = std::max(p.invuln, 0.30f); p.attackT = 0;
        if (dir) p.facing = dir;
        Burst({ Center(p.box).x, p.box.y + p.box.h }, { 170, 150, 120, 255 }, 6, 60);
    }
    if (p.rollT > 0) {
        p.rollT -= dt;
        p.vel.x = p.facing * 420.0f;
    } else {
        float target = dir * st.MoveSpeed();
        if (p.attackT > 0 && p.onGround) target *= 0.3f;
        if (p.drawT > 0 && p.onGround) target *= 0.35f;           // slow down while drawing the bow
        float accel = p.onGround ? (dir ? 2000.0f : 2400.0f) : 1400.0f;
        p.vel.x = Approach(p.vel.x, target, accel * dt);
        if (dir && p.attackT <= 0 && p.drawT <= 0) p.facing = dir;
    }

    // Jump (buffer + coyote time), drop-through with Down + Jump
    if (in.jumpP) p.jumpBuf = 0.12f;
    p.coyote = p.onGround ? 0.10f : std::max(0.0f, p.coyote - dt);
    if (p.jumpBuf > 0 && p.coyote > 0) { p.vel.y = -JUMP_V; p.jumpBuf = 0; p.coyote = 0; }
    float g = (p.vel.y < 0 && !in.jumpH) ? GRAVITY * 2.2f : GRAVITY;
    p.vel.y = std::min(p.vel.y + g * dt, MAX_FALL);

    // Stamina / HP regen
    if (p.staminaDelay > 0) p.staminaDelay -= dt;
    else p.stamina = std::min(30.0f, p.stamina + 15.0f * dt);
    p.hp = std::min(st.MaxHp(), p.hp + st.HpRegen() * dt);

    // Melee: 3-hit combo
    if (in.attack && p.attackT <= 0 && p.rollT <= 0) {
        p.combo = p.comboWindow > 0 ? (p.combo % 3) + 1 : 1;
        p.attackT = p.combo == 3 ? 0.36f : 0.28f;
        p.comboWindow = p.attackT + 0.35f;
        p.swingId++;
        p.vel.x += p.facing * 60.0f;
    }
    if (p.attackT > 0) {
        float dur = p.combo == 3 ? 0.36f : 0.28f, el = dur - p.attackT;
        if (el >= 0.05f && el <= 0.17f) {
            float w = p.combo == 3 ? 46.0f : 36.0f, h = p.combo == 3 ? 40.0f : 32.0f;
            Box hb{ p.facing > 0 ? p.box.x + p.box.w : p.box.x - w, p.box.y + p.box.h / 2 - h / 2 - 2, w, h };
            for (auto& e : enemies) {
                if (!e.alive || e.lastSwingHit == p.swingId || !Overlap(hb, e.box)) continue;
                e.lastSwingHit = p.swingId;
                bool crit = rng.Chance(st.CritChance());
                float dmg = 12.0f * st.MeleeMult() * (p.combo == 3 ? 1.5f : 1.0f) * (crit ? 1.75f : 1.0f);
                DamageEnemy(e, dmg, crit, (float)p.facing);
                hitStop = 0.04f;
            }
        }
        p.attackT -= dt;
    }

    // Bow
    // Bow: a short draw (BOW_DRAW s), then the arrow is released; bowAnim drives the whole animation
    if (in.bow && p.bowCd <= 0 && p.rollT <= 0 && p.attackT <= 0) {
        p.bowCd = 0.5f; p.bowAnim = BOW_ANIM; p.drawT = BOW_DRAW;
    }
    if (p.drawT > 0 && (p.rollT > 0 || p.hurtFlash > 0)) { p.drawT = 0; p.bowAnim = 0; }   // interrupted
    if (p.drawT > 0 && (p.drawT -= dt) <= 0) {
        p.drawT = 0;
        Arrow a;
        a.pos = { Center(p.box).x + p.facing * 16.0f, p.box.y + 11 };
        a.vel = { p.facing * 520.0f, -40 };
        a.crit = rng.Chance(st.CritChance());
        a.dmg = 9.0f * st.RangedMult() * (a.crit ? 1.75f : 1.0f);
        arrows.push_back(a);
    }

    world::MoveAndCollide(lvl, p.box, p.vel, dt, p.onGround, p.dropT > 0);
    if (p.onGround) {
        int c0 = (int)(p.box.x / TILE), c1 = (int)((p.box.x + p.box.w) / TILE);
        int row = (int)((p.box.y + p.box.h + 1) / TILE);
        if (lvl.At(c0, row) != world::Empty && lvl.At(c1, row) != world::Empty) p.lastSafe = { p.box.x, p.box.y };
    }

    // Fell into a pit: lose 25% max HP, respawn at last safe ground
    if (p.box.y > lvl.PixelH() + 64) {
        p.invuln = 0;
        DamagePlayer(st.MaxHp() * 0.25f, 0);
        p.box.x = p.lastSafe.x; p.box.y = p.lastSafe.y; p.vel = {};
        p.invuln = 1.0f;
    }
}

// Simple auto-player for screenshot / balance runs (--bot): walk right, fight what's close, jump gaps
Game::Input Game::BotInput(float dt) {
    Input in{};
    botT += dt;
    Vec pc = Center(pl.box);
    const Enemy* near = nullptr;
    float best = 1e9f;
    for (const auto& e : enemies) {
        float d = std::fabs(Center(e.box).x - pc.x);
        if (d < best) { best = d; near = &e; }
    }
    int col = (int)(pc.x / TILE), row = (int)((pl.box.y + pl.box.h + 2) / TILE);
    if (near && best < 70) {
        bool left = Center(near->box).x < pc.x;
        if ((left ? -1 : 1) != pl.facing) { in.left = left; in.right = !left; }
        in.attack = std::fmod(botT, 0.3f) < dt;
        in.roll = near->ai == Enemy::Lunge && std::fmod(botT, 1.7f) < dt;
    } else if (near && best < 300 && std::fmod(botT, 0.9f) < dt) {
        in.bow = true;
        if ((Center(near->box).x < pc.x ? -1 : 1) != pl.facing) in.left = Center(near->box).x < pc.x, in.right = !in.left;
    } else {
        in.right = true;
        bool pitAhead = lvl.At(col + 2, row) == world::Empty && lvl.At(col + 1, row) == world::Empty;
        bool wallAhead = lvl.IsSolid(col + 1, row - 1);
        in.jumpP = in.jumpH = pl.onGround && (pitAhead || wallAhead);
        if (!pl.onGround && pl.vel.y < 0) in.jumpH = true;
    }
    return in;
}

void Game::DamagePlayer(float dmg, float knockDir) {
    if (pl.invuln > 0) return;
    pl.hp -= dmg;
    pl.invuln = 0.7f; pl.hurtFlash = 0.2f;
    pl.vel.x = knockDir * 220.0f; pl.vel.y = -220.0f;
    pl.attackT = 0;
    shake = 0.25f;
    Text(Center(pl.box), "-" + std::to_string((int)std::ceil(dmg)), { 255, 80, 80, 255 });
    Burst(Center(pl.box), { 200, 30, 40, 255 }, 8, 120);
}

void Game::GainXp(int xp) {
    if (pl.level >= rpg::kMaxLevel) return;
    pl.xp += xp;
    while (pl.level < rpg::kMaxLevel && pl.xp >= rpg::XpToNext(pl.level)) {
        pl.xp -= rpg::XpToNext(pl.level);
        pl.level++;
        pl.attrPoints += 3;
        pl.skillPoints += 1;
        pl.hp = pl.st.MaxHp();
        Text({ Center(pl.box).x, pl.box.y - 16 }, "LEVEL UP!", { 255, 220, 80, 255 });
        Burst(Center(pl.box), { 255, 220, 80, 255 }, 30, 200);
    }
}

// ---------------------------------------------------------------- enemies

void Game::UpdateWaves() {
    float pcx = Center(pl.box).x;
    for (size_t i = 0; i < lvl.spawns.size(); ++i) {
        if (waveDone[i] || std::fabs(pcx - lvl.spawns[i].x) > 260) continue;
        waveDone[i] = true;
        threat = rpg::Threat(depth, pl.level);
        int n = rpg::WaveSize(threat), front = (n + 1) / 2;
        float away = lvl.spawns[i].x >= pcx ? 1.0f : -1.0f;
        for (int k = 0; k < front; ++k) SpawnWolf(lvl.spawns[i].x + away * (40 + k * 30), threat);
        for (int k = front; k < n; ++k) SpawnWolf(pcx - away * (360 + (k - front) * 30), threat);   // flankers
        Text({ pcx, pl.box.y - 30 }, n - front > 0 ? "AMBUSH!" : "", { 255, 120, 60, 255 });
    }
}

void Game::SpawnWolf(float x, float th) {
    if (enemies.size() >= 60) return;
    int col = (int)(x / TILE), found = col;
    if (col < 1 || col >= lvl.w - 1) return;
    float gy = lvl.GroundYNear(col, &found);
    if (gy < 0) return;
    Enemy e;
    e.form = 0;
    if (th >= 8 && rng.Chance(rpg::EvolvedChance(th) * 0.4f)) e.form = 2;
    else if (rng.Chance(rpg::EvolvedChance(th))) e.form = 1;
    e.elite = rng.Chance(rpg::EliteChance(th));
    const FormDef& d = WOLF[e.form];
    float m = rpg::EnemyMult(th);
    e.scale = d.scale * (e.elite ? 1.1f : 1.0f);
    e.box = { found * (float)TILE + 16 - 15 * e.scale, gy - 20 * e.scale, 30 * e.scale, 20 * e.scale };
    e.maxHp = e.hp = d.hp * m * (e.elite ? 1.8f : 1.0f);
    e.dmg = d.dmg * m;
    e.speed = d.speed * (e.elite ? 1.15f : 1.0f);
    e.xp = rpg::EnemyXp(d.xp * (e.elite ? 3 : 1), depth, pl.level);
    e.homeX = e.box.x;
    e.ai = Enemy::Chase;
    e.facing = Center(pl.box).x < e.box.x ? -1 : 1;
    enemies.push_back(e);
    Burst(Center(e.box), { 90, 80, 70, 255 }, 6, 60);
}

// What is in front of an enemy's feet: 0 walkable (or a short step down), 1 a gap it can jump, 2 a drop it must not take
int Game::LedgeAhead(const Enemy& e, int dir) const {
    int c = (int)((dir > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE);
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
        Vec ec = Center(e.box);
        float dx = pc.x - ec.x, adx = std::fabs(dx);
        bool sameLevel = std::fabs(pc.y - ec.y) < 110;
        int frontCol = (int)((e.facing > 0 ? e.box.x + e.box.w + 2 : e.box.x - 2) / TILE);
        int midRow = (int)((e.box.y + e.box.h / 2) / TILE), footRow = (int)((e.box.y + e.box.h + 2) / TILE);
        bool wallAhead = lvl.IsSolid(frontCol, midRow);
        bool groundAhead = lvl.At(frontCol, footRow) != world::Empty;

        if (e.hurtT <= 0) {
            switch (e.ai) {
            case Enemy::Patrol:
                if (wallAhead || (!groundAhead && e.onGround) || std::fabs(ec.x - e.homeX) > 120) {
                    e.facing = -e.facing; e.homeX = ec.x - e.facing * 100;
                }
                if (e.onGround) e.vel.x = Approach(e.vel.x, e.facing * e.speed * 0.4f, 800 * dt);
                if (adx < 280 && sameLevel) e.ai = Enemy::Chase;
                break;
            case Enemy::Chase:
                if (!e.onGround) {                         // committed to a gap jump: no air steering;
                    if (e.airPush) e.vel.x = e.facing * std::max(e.speed, e.climbing ? 0.0f : 260.0f);   // keep pressing toward the far ledge
                    break;
                }
                e.climbing = false; e.airPush = false;
                e.facing = dx < 0 ? -1 : 1;
                e.vel.x = Approach(e.vel.x, e.facing * e.speed, 900 * dt);
                if (wallAhead) {
                    int step = 0;                              // how many tiles up is the ledge in front?
                    while (step < 5 && lvl.IsSolid(frontCol, footRow - 1 - step)) ++step;
                    if (step <= 3) {
                        e.vel.y = -std::sqrt(2 * GRAVITY * (step * TILE + 14.0f));
                        e.climbing = true; e.airPush = true;
                        e.climbFromY = e.box.y;
                        statClimbs++;
                    } else e.vel.x = 0;                       // too tall: wait below
                }
                if (e.onGround && !groundAhead) {
                    int ledge = LedgeAhead(e, e.facing);
                    if (ledge == 1) { e.vel.y = -600; e.vel.x = e.facing * std::max(e.speed, 260.0f); e.jumpT = 0; e.airPush = true; }   // leap the gap
                    else if (ledge == 2) e.vel.x = 0;                                                      // wait at the edge
                }
                if (adx < 60 + e.box.w / 2 && sameLevel && e.onGround) { e.ai = Enemy::Windup; e.aiT = 0.35f; }
                if (adx > 480) { e.ai = Enemy::Patrol; e.homeX = ec.x; }
                break;
            case Enemy::Windup:
                e.vel.x *= 0.8f;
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
                if (e.aiT <= 0) { e.ai = Enemy::Recover; e.aiT = 0.5f; }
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
        world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, false);
        if (e.box.y > lvl.PixelH() + 64) {
            e.alive = false;
            if (e.lastHitT < 1.5f) {                       // knocked into the pit by the player: counts as a kill
                kills++;
                GainXp(e.xp);
                Text({ Center(pl.box).x, pl.box.y - 20 }, "+" + std::to_string(e.xp) + " XP", { 190, 140, 255, 255 });
            } else { statFalls++; if (bot) std::printf("fall: ai %d jumpedT %.2f hurtT %.2f lastHit %.2f vx %.0f\n", (int)e.ai, e.jumpT, e.hurtT, e.lastHitT, e.vel.x); }
            continue;
        }
        e.lastHitT += dt; e.jumpT += dt;
        if (e.climbing && e.onGround) {
            if (e.box.y > e.climbFromY - 8) { statClimbFails++; if (bot && statClimbFails < 12) { int c = (int)((Center(e.box).x) / TILE), r = (int)((e.box.y + e.box.h + 2) / TILE); std::printf("climbfail hit %.2f ai %d vx %.0f col %d row %d face %d surf %d %d %d %d w %.0f form %d\n", e.lastHitT, (int)e.ai, e.vel.x, c, r, e.facing, lvl.surf[std::max(0,c-1)], lvl.surf[c], lvl.surf[std::min(lvl.w-1,c+1)], lvl.surf[std::min(lvl.w-1,c+2)], e.box.w, e.form); } }
            e.climbing = false;
        }
        e.stuckT += dt;                                   // stuck detector for --sim: chasing but not moving
        if (e.stuckT >= 1.0f) {
            bool chasingFar = e.ai == Enemy::Chase && std::fabs(pc.x - Center(e.box).x) > 90 && std::fabs(pc.y - Center(e.box).y) < 110;
            bool waitingAtPit = e.onGround && LedgeAhead(e, e.facing) == 2;
            if (chasingFar && !waitingAtPit && std::fabs(e.box.x - e.stuckX) < 4) statStuck++;
            e.stuckX = e.box.x; e.stuckT = 0;
        }

        if (Overlap(e.box, pl.box)) {
            float kd = pc.x < Center(e.box).x ? -1.0f : 1.0f;
            if (e.ai == Enemy::Lunge && !e.dealtHit) { DamagePlayer(e.dmg, kd); e.dealtHit = true; }
            else if (e.ai != Enemy::Lunge) DamagePlayer(e.dmg * 0.4f, kd);
        }
    }
    // Simple separation so packs spread out
    for (size_t i = 0; i < enemies.size(); ++i)
        for (size_t j = i + 1; j < enemies.size(); ++j) {
            Enemy &a = enemies[i], &b = enemies[j];
            if (!a.alive || !b.alive || !Overlap(a.box, b.box)) continue;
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

void Game::DamageEnemy(Enemy& e, float dmg, bool crit, float knockDir) {
    e.hp -= dmg;
    e.lastHitT = 0;
    e.hurtT = 0.18f;
    e.vel.x = knockDir * 260.0f / e.scale;
    e.vel.y = -140.0f / e.scale;
    if (e.form == 0 && !e.elite && e.ai == Enemy::Windup) { e.ai = Enemy::Recover; e.aiT = 0.3f; }   // base wolves get interrupted
    Text({ Center(e.box).x, e.box.y - 6 }, std::to_string((int)std::lround(dmg)) + (crit ? "!" : ""),
         crit ? Color{ 255, 210, 60, 255 } : Color{ 255, 255, 255, 255 });
    Burst(Center(e.box), { 180, 30, 30, 255 }, crit ? 10 : 5, 140);
    if (e.hp <= 0) {
        e.alive = false;
        kills++;
        shake = std::max(shake, 0.1f);
        int nOrbs = std::clamp(e.xp / 10, 1, 5);
        for (int i = 0; i < nOrbs; ++i) {
            Orb o; o.pos = Center(e.box); o.vel = { rng.Float(-120, 120), rng.Float(-260, -120) };
            o.xp = e.xp / nOrbs + (i == 0 ? e.xp % nOrbs : 0);
            orbs.push_back(o);
        }
        if (rng.Chance(0.10f)) { Orb h; h.pos = Center(e.box); h.vel = { rng.Float(-80, 80), -220 }; h.heal = true; orbs.push_back(h); }
        Burst(Center(e.box), WOLF[e.form].body, 16, 180);
    }
}

// ---------------------------------------------------------------- projectiles & pickups

void Game::UpdateProjectiles(float dt) {
    for (auto& a : arrows) {
        a.life -= dt;
        if (a.stuck) { if (a.life <= 0) a.alive = false; continue; }     // stuck in the ground / a cliff
        a.vel.y += 300 * dt;
        a.pos.x += a.vel.x * dt; a.pos.y += a.vel.y * dt;
        if (a.life <= 0) { a.alive = false; continue; }
        if (lvl.IsSolid((int)(a.pos.x / TILE), (int)(a.pos.y / TILE)) || lvl.At((int)(a.pos.x / TILE), (int)(a.pos.y / TILE)) == world::Platform) {
            a.stuck = true; a.life = 6.0f;
            a.pos.x -= a.vel.x * dt * 0.6f; a.pos.y -= a.vel.y * dt * 0.6f;   // leave the shaft poking out
            Burst(a.pos, { 160, 130, 95, 255 }, 5, 70);
            continue;
        }
        for (auto& e : enemies) {
            if (!e.alive) continue;
            const Box& b = e.box;
            if (a.pos.x >= b.x && a.pos.x <= b.x + b.w && a.pos.y >= b.y && a.pos.y <= b.y + b.h) {
                DamageEnemy(e, a.dmg, a.crit, a.vel.x < 0 ? -0.5f : 0.5f);
                Burst(a.pos, { 230, 220, 200, 255 }, 4, 90);
                a.alive = false; break;
            }
        }
    }
    arrows.erase(std::remove_if(arrows.begin(), arrows.end(), [](const Arrow& a) { return !a.alive; }), arrows.end());

    Vec pc = Center(pl.box);
    for (auto& o : orbs) {
        o.age += dt;
        float dx = pc.x - o.pos.x, dy = pc.y - o.pos.y, d = std::sqrt(dx * dx + dy * dy);
        if (o.age > 0.4f && d < 130) {
            float s = 900 * dt / std::max(d, 1.0f);
            o.vel.x += dx * s * 2; o.vel.y += dy * s * 2;
            o.vel.x *= 0.92f; o.vel.y *= 0.92f;
        } else {
            o.vel.y += 600 * dt;
            int tx = (int)(o.pos.x / TILE), ty = (int)((o.pos.y + o.vel.y * dt + 3) / TILE);
            if (lvl.At(tx, ty) != world::Empty && o.vel.y > 0) { o.vel.y *= -0.4f; o.vel.x *= 0.7f; }
        }
        o.pos.x += o.vel.x * dt; o.pos.y += o.vel.y * dt;
        if (d < 14 && o.age > 0.3f) {
            o.alive = false;
            if (o.heal) {
                float h = pl.st.MaxHp() * 0.15f;
                pl.hp = std::min(pl.st.MaxHp(), pl.hp + h);
                Text(pc, "+" + std::to_string((int)h) + " HP", { 90, 255, 120, 255 });
            } else GainXp(o.xp);
        }
        if (o.pos.y > lvl.PixelH() + 64) o.alive = false;
    }
    orbs.erase(std::remove_if(orbs.begin(), orbs.end(), [](const Orb& o) { return !o.alive; }), orbs.end());
}

void Game::Burst(Vec p, Color c, int n, float speed) {
    for (int i = 0; i < n; ++i) {
        Particle q; q.pos = p;
        float a = rng.Float(0, 6.2832f), s = rng.Float(0.3f, 1.0f) * speed;
        q.vel = { std::cos(a) * s, std::sin(a) * s - speed * 0.3f };
        q.maxLife = q.life = rng.Float(0.25f, 0.6f);
        q.size = rng.Float(1.5f, 3.0f);
        q.col = c;
        parts.push_back(q);
    }
}

void Game::Text(Vec p, const std::string& s, Color c) {
    if (!s.empty()) texts.push_back({ p, s, c, 0 });
}

// ---------------------------------------------------------------- rendering

void Game::DrawHud() {
    float maxHp = pl.st.MaxHp();
    DrawRectangle(8, 8, 124, 12, { 0, 0, 0, 160 });
    DrawRectangle(10, 10, (int)(120 * std::max(0.0f, pl.hp) / maxHp), 8, { 200, 50, 60, 255 });
    DrawText(TextFormat("%d/%d", (int)std::ceil(std::max(0.0f, pl.hp)), (int)maxHp), 14, 9, 10, WHITE);
    DrawRectangle(8, 22, 124, 6, { 0, 0, 0, 160 });
    DrawRectangle(10, 23, (int)(120 * pl.stamina / 30.0f), 4, { 90, 200, 110, 255 });
    DrawText(TextFormat("Lv %d", pl.level), 138, 9, 10, { 255, 230, 140, 255 });

    const char* right = TextFormat("Depth %d   Threat %.1f   Kills %d", depth, threat, kills);
    DrawRectangle(VW - MeasureText(right, 10) - 14, 6, MeasureText(right, 10) + 10, 15, { 0, 0, 0, 120 });
    DrawText(right, VW - MeasureText(right, 10) - 8, 9, 10, WHITE);

    int need = rpg::XpToNext(pl.level);
    DrawRectangle(0, VH - 5, VW, 5, { 0, 0, 0, 170 });
    DrawRectangle(0, VH - 4, (int)(VW * (float)pl.xp / need), 3, { 170, 110, 255, 255 });
    DrawText(TextFormat("XP %d / %d", pl.xp, need), 8, VH - 16, 10, { 210, 190, 255, 255 });

    if (pl.attrPoints > 0 && std::fmod(time, 1.0f) < 0.7f) {
        const char* t = TextFormat("+%d attribute points  [TAB]", pl.attrPoints);
        DrawText(t, VW - MeasureText(t, 10) - 8, VH - 16, 10, { 255, 220, 80, 255 });
    }
    if (banner > 0) {
        unsigned char a = (unsigned char)(255 * std::min(1.0f, banner));
        const char* t1 = TextFormat("DEPTH %d", depth);
        DrawText(t1, VW / 2 - MeasureText(t1, 30) / 2, 70, 30, { 255, 240, 210, a });
        DrawText(BiomeName(depth), VW / 2 - MeasureText(BiomeName(depth), 10) / 2, 104, 10, { 230, 220, 200, a });
    }
}

void Game::DrawCharPanel() {
    DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 150 });
    DrawRectangle(170, 50, 300, 250, { 26, 24, 34, 240 });
    DrawRectangleLines(170, 50, 300, 250, { 200, 170, 110, 255 });
    DrawText("CHARACTER", 184, 60, 20, { 255, 230, 160, 255 });
    DrawText(TextFormat("Level %d    Points: %d    Skill pts: %d", pl.level, pl.attrPoints, pl.skillPoints), 184, 86, 10, WHITE);
    const rpg::Stats& s = pl.st;
    const char* names[5] = { "1  Strength", "2  Dexterity", "3  Intellect", "4  Vitality", "5  Agility" };
    int vals[5] = { s.str, s.dex, s.intl, s.vit, s.agi };
    const char* eff[5] = {
        TextFormat("melee x%.2f", s.MeleeMult()), TextFormat("ranged x%.2f  crit %.1f%%", s.RangedMult(), s.CritChance() * 100),
        "spells arrive in M1", TextFormat("max HP %d", (int)s.MaxHp()), TextFormat("speed %d", (int)s.MoveSpeed()) };
    for (int i = 0; i < 5; ++i) {
        int y = 110 + i * 24;
        DrawText(names[i], 184, y, 10, pl.attrPoints > 0 ? Color{ 255, 220, 80, 255 } : LIGHTGRAY);
        DrawText(TextFormat("%d", vals[i]), 290, y, 10, WHITE);
        DrawText(eff[i], 320, y, 10, GRAY);
    }
    DrawText("Press 1-5 to spend points.  TAB to close.", 184, 280, 10, GRAY);
}

void Game::DrawOverlay() {

    switch (state) {
    case State::Title: {
        DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 110 });
        DrawText("HOLLOWROOT", VW / 2 - MeasureText("HOLLOWROOT", 40) / 2, 70, 40, { 255, 230, 160, 255 });
        DrawText("prototype M0", VW / 2 - MeasureText("prototype M0", 10) / 2, 116, 10, LIGHTGRAY);
        const char* lines[] = { "A/D move    SPACE jump", "J / Left mouse  sword combo    K / Right mouse  bow",
                                "SHIFT dodge roll    TAB character    ESC pause", "", "Press ENTER to descend" };
        for (int i = 0; i < 5; ++i)
            DrawText(lines[i], VW / 2 - MeasureText(lines[i], 10) / 2, 170 + i * 18, 10, i == 4 ? Color{ 255, 220, 80, 255 } : WHITE);
        break;
    }
    case State::Playing:   DrawHud(); break;
    case State::CharPanel: DrawHud(); DrawCharPanel(); break;
    case State::Paused:
        DrawHud();
        DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 140 });
        DrawText("PAUSED", VW / 2 - MeasureText("PAUSED", 30) / 2, 140, 30, WHITE);
        DrawText("ESC resume    Q quit to title", VW / 2 - MeasureText("ESC resume    Q quit to title", 10) / 2, 180, 10, LIGHTGRAY);
        break;
    case State::Dead:
        DrawRectangle(0, 0, VW, VH, { 40, 0, 0, 170 });
        DrawText("YOU DIED", VW / 2 - MeasureText("YOU DIED", 40) / 2, 110, 40, { 230, 60, 60, 255 });
        DrawText(TextFormat("Fell at depth %d with %d kills.  Lost %d XP (level kept).", depth, kills, lostXp),
                 VW / 2 - MeasureText(TextFormat("Fell at depth %d with %d kills.  Lost %d XP (level kept).", depth, kills, lostXp), 10) / 2, 165, 10, WHITE);
        DrawText("Press ENTER for a new run", VW / 2 - MeasureText("Press ENTER for a new run", 10) / 2, 195, 10, { 255, 220, 80, 255 });
        break;
    }
}

void Game::Sim(float seconds, int startDepth) {
    bot = true;
    int deaths = 0, maxDepth = 1;
    DebugStartAtWave(startDepth);
    for (int f = 0; f < (int)(seconds * 60); ++f) {
        Update(1.0f / 60);
        maxDepth = std::max(maxDepth, depth);
        if (state == State::Dead) { deaths++; StartRun(); }
    }
    char line[200];
    std::snprintf(line, sizeof line, "SIM %.0fs: kills %d, enemy self-falls %d, climbs %d (failed %d), stuck-seconds %d, player deaths %d, max depth %d, level %d\n", seconds, kills, statFalls, statClimbs, statClimbFails, statStuck, deaths, maxDepth, pl.level);
    std::fputs(line, stdout);
    if (FILE* f = std::fopen("sim_result.txt", "w")) { std::fputs(line, f); std::fclose(f); }
}
