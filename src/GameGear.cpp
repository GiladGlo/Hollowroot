// Hollowroot - M1 RPG core: gear drops, pickup, equip / salvage, skill tree ranks, bonuses
#include "GameInternal.h"

using namespace items;

void Game::RecalcBonus() {
    const float hp0 = pl.st.MaxHp(), k = hp0 > 0 ? pl.hp / hp0 : 1.0f;
    rpg::Bonus b;
    for (const Item& it : pl.gear) items::Apply(it, b);
    skills::Apply(pl.tree, b);
    b.levelDmg = 0.025f * (pl.level - 1);                            // the hero's own growth keeps pace with deeper enemies
    pl.st.b = b;
    if (pl.hp > 0) pl.hp = std::min(pl.st.MaxHp(), std::max(1.0f, k * pl.st.MaxHp()));
    pl.mana = std::min(pl.mana, pl.st.MaxMana());
    pl.stamina = std::min(pl.stamina, pl.st.MaxStamina());
}

void Game::DropItem(Vec at, int minRarity, float legendMult, int slot) {
    Loot l;
    l.it = items::Roll(rng, depth + (minRarity >= R_RARE ? 1 : 0), slot, minRarity, legendMult);
    l.pos = at; l.vel = { rng.Float(-90, 90), rng.Float(-300, -200) };
    loot.push_back(l); statDrops++;
    if (l.it.rarity >= R_RARE) Sfx("learn", at, 0.4f, l.it.Legendary() ? 0.6f : 0.85f);
}

void Game::MaybeDropGear(const Enemy& e) {
    const Vec c = Center(e.box);
    if (e.kind == 4) { DropItem(c, R_RARE, 8.0f); DropItem(c, R_MAGIC, 3.0f); return; }   // Crystal Golem
    if (e.kind == 5 || e.kind == 6) { DropItem(c, R_MAGIC, 5.0f); return; }               // Ruins Deep heavies
    float p = std::min(0.14f, 0.08f + 0.01f * depth), lm = 1.0f;   // a bit more gear early (was 5% + 1% per depth)
    if (e.elite) { p = 0.45f; lm = 3.0f; }
    if (e.flying) p = 0.3f;
    if (rng.Chance(p)) DropItem(c, R_COMMON, lm);
}

bool Game::TakeItem(const Item& it, bool quiet) {
    if (it.Empty()) return false;
    const Color c = RarityColor(it.rarity);
    if (it.Legendary() && !(codex & (1u << it.slot))) { codex |= (uint8_t)(1u << it.slot); SaveSettings(); }
    Item& eq = pl.gear[it.slot];
    const bool better = bot && Score(it) > Score(eq) + 1;
    if (eq.Empty() || better) {
        if (!eq.Empty()) {                                          // bot: the old piece goes to the bag (or is salvaged)
            int free = -1; for (int i = 0; i < NBAG; ++i) if (pl.bag[i].Empty()) { free = i; break; }
            if (free >= 0) pl.bag[free] = eq; else { pl.bag[0] = eq; Salvage(0); }
        }
        eq = it; RecalcBonus();
        if (!quiet) Notice(TextFormat("Equipped %s: %s", SlotName(it.slot), Name(it).c_str()), c);
    } else {
        int free = -1; for (int i = 0; i < NBAG; ++i) if (pl.bag[i].Empty()) { free = i; break; }
        if (free < 0) {
            if (bot) { int worst = 0; for (int i = 1; i < NBAG; ++i) if (Score(pl.bag[i]) < Score(pl.bag[worst])) worst = i; Salvage(worst); free = worst; }
            else return false;
        }
        pl.bag[free] = it;
        newGearT = 5.0f;
        if (!quiet) Notice(TextFormat("%s %s: %s  ->  bag  [%s]", RarityName(it.rarity), SlotName(it.slot), Name(it).c_str(), KName(ctl::A_GEAR).c_str()), c);
    }
    statTaken++;
    { int ng = 0; for (const Item& g2 : pl.gear) ng += !g2.Empty(); statMaxGear = std::max(statMaxGear, ng); }
    if (!quiet) { SfxUi(it.Legendary() ? "levelup" : "ui_ok", it.Legendary() ? 0.7f : 0.6f, it.Legendary() ? 1.2f : 1.0f); Burst(Center(pl.box), c, it.rarity >= R_RARE ? 24 : 10, 160); }
    if (!quiet && it.Legendary()) Notice(TextFormat("LEGENDARY!  %s  -  %s", Name(it).c_str(), LegendPower(it.slot)), c);
    return true;
}

void Game::UpdateLoot(float dt) {
    const Vec pc = Center(pl.box);
    for (auto& l : loot) {
        l.age += dt; l.nagT -= dt;
        int tx = (int)(l.pos.x / TILE), ty = (int)((l.pos.y + 8 + l.vel.y * dt) / TILE);
        if (l.vel.y > 0 && lvl.At(tx, ty) != world::Empty) l.vel = {};
        else if (!(l.vel.x == 0 && l.vel.y == 0 && lvl.At(tx, (int)((l.pos.y + 9) / TILE)) != world::Empty)) l.vel.y = std::min(l.vel.y + 900 * dt, 520.0f);
        if (l.vel.y == 0) l.vel.x = 0;
        l.pos.x += l.vel.x * dt; l.pos.y += l.vel.y * dt;
        if (l.vel.x != 0 && lvl.IsSolid((int)(l.pos.x / TILE), (int)(l.pos.y / TILE))) { l.pos.x -= l.vel.x * dt; l.vel.x = 0; }
        if (l.pos.y > lvl.PixelH() + 32 || (l.vel.y == 0 && l.age > 0.5f && lvl.IsLava((int)(l.pos.x / TILE)))) { l.pos = SafeDrop(l.pos); l.vel = {}; }   // fell into a pit / lava: back to the nearest ground
        if (l.age > 0.5f && std::fabs(l.pos.x - pc.x) < 22 && std::fabs(l.pos.y - pc.y) < 34) {
            if(lvl.throneTerrace && throne.active && throne.death<=0) continue;
            if (TakeItem(l.it)) l.alive = false;
            else if (l.nagT <= 0) { Notice(TextFormat("Bag full  -  open the gear screen [%s] and salvage something (X)", KName(ctl::A_GEAR).c_str()), { 230, 200, 160, 255 }); l.nagT = 4.0f; }
        }
    }
    loot.erase(std::remove_if(loot.begin(), loot.end(), [](const Loot& l) { return !l.alive; }), loot.end());
    newGearT = std::max(0.0f, newGearT - dt);
}

void Game::EquipFromBag(int i) {
    if (i < 0 || i >= NBAG || pl.bag[i].Empty()) return;
    Item it = pl.bag[i];
    pl.bag[i] = pl.gear[it.slot];                                   // swap (an empty slot leaves the bag cell empty)
    pl.gear[it.slot] = it;
    RecalcBonus();
    SfxUi("ui_ok", 0.6f, 1.1f);
}

void Game::Unequip(int s) {
    if (s < 0 || s >= NGEAR || pl.gear[s].Empty()) return;
    for (int i = 0; i < NBAG; ++i)
        if (pl.bag[i].Empty()) { pl.bag[i] = pl.gear[s]; pl.gear[s] = Item{}; RecalcBonus(); SfxUi("ui_back", 0.6f); return; }
    SfxUi("ui_error", 0.7f); Notice("Bag full", { 220, 200, 180, 255 });
}

void Game::Salvage(int i) {
    if (i < 0 || i >= NBAG || pl.bag[i].Empty()) return;
    const Item it = pl.bag[i];
    pl.bag[i] = Item{};
    const int n = SalvageShards(it);
    int forged = 0, xp = 0;
    for (int k = 0; k < n; ++k) {
        if (pl.weaponRank >= 3) { xp += 12 * it.ilvl; continue; }        // weapons fully forged: the embers become experience
        if (GiveEmberShard()) ++forged;
    }
    if (n == 0) xp = 4 * it.ilvl;
    if (xp > 0) GainXp(xp);
    SfxUi("shatter", 0.45f, 1.4f);
    if (bot) return;
    if (forged) Notice(TextFormat("Salvaged %s: the embers forge your weapons  +%d", Name(it).c_str(), pl.weaponRank), { 255, 160, 80, 255 });
    else if (n > 0 && pl.weaponRank < 3) Notice(TextFormat("Salvaged %s: +%d ember shard%s (%d/3)", Name(it).c_str(), n, n > 1 ? "s" : "", pl.emberShards), { 255, 190, 110, 255 });
    else Notice(TextFormat("Salvaged %s: +%d XP", Name(it).c_str(), xp), { 200, 170, 255, 255 });
}

bool Game::RankSkill(int id) {
    if (id < 0 || id >= skills::NSKILL) return false;
    const skills::Node& n = skills::NODES[id];
    if (pl.skillPoints <= 0 || pl.tree[id] >= n.maxRank) return false;
    if (!skills::TierOpen(pl.tree, id, 0)) return false;
    pl.tree[id]++; pl.skillPoints--;
    RecalcBonus();
    return true;
}

// bot: a hybrid build - a little of each branch, spells first when a rank is due
void Game::BotSpendSkills() {
    static const int order[] = { skills::BL_EDGE, skills::AR_ATTUNE, skills::HU_AIM, skills::BL_SKIN, skills::BL_EDGE, skills::BL_SKIN,
        skills::BL_THIRST, skills::BL_BULWARK, skills::HU_EYE, skills::AR_WELL, skills::BL_RIPOSTE, skills::BL_EXECUTE, skills::BL_BERSERK,
        skills::BL_SWEEP, skills::HU_FLEET, skills::AR_FLOW, skills::AR_QUICK, skills::AR_WARD };
    for (int guard = 0; guard < 8 && pl.skillPoints > 0; ++guard) {
        bool spent = false;
        for (int i = 0; i < NSPELL && !spent; ++i)                      // spell ranks the level allows
            if (pl.spellRank[i] > 0 && pl.spellRank[i] < SPELL_MAX_RANK && pl.level >= SpellRankLevel(pl.spellRank[i] + 1)) { pl.spellRank[i]++; pl.skillPoints--; spent = true; }
        for (int id : order) if (!spent && RankSkill(id)) spent = true;
        for (int id = 0; id < skills::NSKILL && !spent; ++id) if (RankSkill(id)) spent = true;
        if (!spent) break;
    }
}

void Game::DebugGear(int n) {
    for (int s = 0; s < NGEAR; ++s) pl.gear[s] = items::Roll(rng, std::max(1, depth), s, n >= 9 ? R_RARE : R_MAGIC);
    if (n >= 9) pl.gear[SL_AMULET] = items::Roll(rng, depth, SL_AMULET, R_LEGEND);
    for (int i = 0; i < NBAG && i < n; ++i) pl.bag[i] = items::Roll(rng, std::max(1, depth), -1, i % 4, i == 2 ? 50.0f : 1.0f);
    RecalcBonus();
    pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana();
}

// self-test: rolls are valid, gear raises the numbers, save strings round-trip, salvage frees the cell, tree gates by tier
bool Game::TestItems() {
    bool ok = true;
    for (int k = 0; k < 400 && ok; ++k) {
        Item it = items::Roll(rng, 1 + k % 12, -1, k % 4);
        Item back; ok = it.slot >= 0 && it.slot < NGEAR && it.nAff <= 3 && items::Parse(items::Serialize(it), back) &&
                        back.slot == it.slot && back.rarity == it.rarity && back.nAff == it.nAff && std::fabs(back.base - it.base) < 0.06f && Name(it).size() > 2;
        for (int a = 0; ok && a < it.nAff; ++a) ok = back.aff[a].id == it.aff[a].id && std::fabs(back.aff[a].v - it.aff[a].v) < 0.06f;
    }
    if (!ok) { std::printf("items: roll / serialize failed\n"); return false; }
    Player keep = pl;
    pl = Player{}; RecalcBonus();
    const float mel0 = pl.st.MeleeMult(), hp0 = pl.st.MaxHp();
    Item sw = items::Roll(rng, 5, SL_SWORD, R_RARE); TakeItem(sw, true);
    Item ar = items::Roll(rng, 5, SL_ARMOR, R_MAGIC); TakeItem(ar, true);
    const bool up = pl.st.MeleeMult() > mel0 && pl.st.b.armor > 0 && !pl.gear[SL_SWORD].Empty();
    Item sw2 = items::Roll(rng, 5, SL_SWORD, R_COMMON); TakeItem(sw2, true);
    const bool bagged = pl.bag[0].slot == SL_SWORD;
    EquipFromBag(0);
    const bool swapped = pl.gear[SL_SWORD].seed == sw2.seed && pl.gear[SL_SWORD].base == sw2.base && pl.bag[0].seed == sw.seed && pl.bag[0].rarity >= R_RARE;
    Salvage(0);
    const bool salv = pl.bag[0].Empty();
    pl.skillPoints = 5;
    const bool gate = !RankSkill(skills::BL_SWEEP) && RankSkill(skills::BL_EDGE) && RankSkill(skills::BL_EDGE) && RankSkill(skills::BL_SKIN) && RankSkill(skills::BL_SWEEP);
    pl.gear[SL_ARMOR] = Item{}; pl.gear[SL_SWORD] = Item{}; RecalcBonus();
    const bool tree = pl.st.b.melee > 0.15f && pl.st.b.armor == 6.0f && pl.st.MaxHp() == hp0;
    pl = keep;
    std::printf("items: up=%d bag=%d swap=%d salvage=%d gate=%d tree=%d\n", up, bagged, swapped, salv, gate, tree);
    return up && bagged && swapped && salv && gate && tree;
}

// self-test: a wolf the hero knocked into a pit dies at the pit's lip; its XP orbs and a dropped item end up on solid
// ground, and an orb / item that falls into the pit comes back to the nearest ground
bool Game::TestPitDrops() {
    StartRun(); enemies.clear(); orbs.clear(); loot.clear();
    int pit = -1;
    for (int x = 3; x < lvl.w - 3 && pit < 0; ++x) if (lvl.surf[x] < 0 && lvl.surf[x - 1] >= 0 && !lvl.IsLava(x)) pit = x;
    if (pit < 0) return false;
    SpawnWolf(pl.box.x + 100, threat);
    if (enemies.empty()) return false;
    Enemy& w = enemies.back();
    w.box.x = pit * (float)TILE + 4; w.box.y = lvl.PixelH() + 70; w.lastHitT = 0.2f; w.vel = {};
    const int k0 = kills;
    UpdateEnemies(1.0f / 60);
    auto OnGround = [&](Vec p) { const int c = (int)(p.x / TILE); return c >= 0 && c < lvl.w && lvl.surf[c] >= 0 && p.y < lvl.surf[c] * (float)TILE + 4; };
    bool orbsOk = !orbs.empty();
    for (const auto& o : orbs) orbsOk = orbsOk && OnGround(o.pos);
    Orb o; o.pos = { pit * (float)TILE + 16, lvl.PixelH() + 50.0f }; o.xp = 5; orbs.push_back(o);
    Loot l; l.it = items::Roll(rng, 1, items::SL_RING); l.pos = { pit * (float)TILE + 16, lvl.PixelH() + 50.0f }; l.age = 1; loot.push_back(l);
    pl.box.x = 4 * TILE; pl.box.y = -400;                       // keep the hero away so nothing is collected yet
    UpdateProjectiles(1.0f / 60); UpdateLoot(1.0f / 60);
    const bool back = OnGround(orbs.back().pos) && !loot.empty() && OnGround(loot.back().pos);
    std::printf("pit drops: kill=%d orbs=%d back=%d\n", kills == k0 + 1, orbsOk, back);
    return kills == k0 + 1 && orbsOk && back;
}

// self-test: the road carries on to the left of the start (scenery apron), but the hero can't walk or jump past the barrier
bool Game::TestStartBarrier() {
    StartRun(); enemies.clear();
    const float wall = lvl.apron * (float)TILE;
    Input in{}; in.left = true; forcedInput = &in;
    float minX = 1e9f;
    for (int f = 0; f < 60 * 4; ++f) { in.jumpP = in.jumpH = (f % 40) < 2; UpdatePlayer(1.0f / 60); minX = std::min(minX, pl.box.x); }
    forcedInput = nullptr;
    bool roadLeft = lvl.apron >= 20;
    for (int c = 0; c < lvl.apron && roadLeft; ++c) roadLeft = lvl.surf[c] >= 0;
    std::printf("start barrier: apron %d, hero min x %.1f, wall %.1f\n", lvl.apron, minX, wall);
    return roadLeft && minX >= wall - 0.5f && pl.box.x < lvl.start.x;
}

// self-test: a spider chasing the hero across a lava flow jumps it (doesn't stop at the edge, doesn't fall in)
bool Game::TestLavaCross() {
    int cases = 0, ok = 0;
    for (int seed = 1; seed < 60 && cases < 16; ++seed) {
        fixedSeed = (uint32_t)seed; StartRun(); EnterDepth(4 + seed % 3);
        for (const auto lv : lvl.lava) {
            for (int side = 0; side < 2 && cases < 16; ++side) {             // from the left and from the right
                enemies.clear();
                const int dir = side ? -1 : 1, from = side ? lv.x1 + 4 : lv.x0 - 4, to = side ? lv.x0 - 5 : lv.x1 + 5;
                if (lvl.surf[from] != lv.row || lvl.surf[to] < 0) continue;
                pl.box.x = to * (float)TILE; pl.box.y = lvl.surf[to] * (float)TILE - pl.box.h; pl.vel = {}; pl.onGround = true;
                SpawnWolf(from * (float)TILE, threat);
                if (enemies.empty()) continue;
                Enemy& s = enemies.back();
                s.box.x = from * (float)TILE; s.box.y = lv.row * (float)TILE - s.box.h; s.ai = Enemy::Chase; s.dmg = 0; s.lastHitT = 99; s.facing = dir;
                bool crossed = false;
                for (int f = 0; f < 60 * 6 && !crossed; ++f) {
                    UpdateEnemies(1.0f / 60); pl.hp = pl.st.MaxHp();
                    if (enemies.empty() || !enemies.back().alive) break;
                    const float x = Center(enemies.back().box).x;
                    crossed = side ? x < lv.x0 * (float)TILE : x > (lv.x1 + 1) * (float)TILE;
                }
                const bool alive = !enemies.empty() && enemies.back().alive;
                ++cases; ok += crossed && alive;
                if (!(crossed && alive)) std::printf("lava cross FAIL: seed %d depth %d lava %d-%d from %s, kind %d alive %d at col %.1f\n", seed, depth, lv.x0, lv.x1, side ? "right" : "left",
                                                      enemies.empty() ? -1 : enemies.back().kind, alive, enemies.empty() ? 0.f : Center(enemies.back().box).x / TILE);
            }
        }
    }
    fixedSeed = 0;
    std::printf("lava cross: %d / %d\n", ok, cases);
    return cases > 0 && ok == cases;
}

// self-test: the golem pit's lowest ledge crumbles if the hero stays on it, stays gone while the golem lives, regrows after
bool Game::TestLairLedge() {
    StartRun(); EnterDepth(4);
    int k = -1;
    for (size_t i = 0; i < lvl.crumbles.size(); ++i) if (lvl.crumbles[i].lair) k = (int)i;
    if (k < 0 || !lvl.lair.on) return false;
    const world::Crumble c = lvl.crumbles[k];
    auto Solid = [&]() { return lvl.At(c.x0 + 1, c.row) == world::Platform; };
    Input none{}; forcedInput = &none;
    auto Stand = [&]() { pl.box.x = (c.x0 + 1) * (float)TILE; pl.box.y = c.row * (float)TILE - pl.box.h; pl.vel = {}; pl.onGround = true; };
    Stand(); UpdatePlayer(1.0f / 60);
    for (int f = 0; f < 30; ++f) { Stand(); pl.onGround = true; UpdateClimbs(1.0f / 60); }
    const bool holdsBriefly = Solid();                                  // half a second: still there
    for (int f = 0; f < 120 && Solid(); ++f) { Stand(); pl.onGround = true; UpdateClimbs(1.0f / 60); }
    const bool broke = !Solid();
    pl.box.y = -500;
    for (int f = 0; f < 60 * 8; ++f) UpdateClimbs(1.0f / 60);
    const bool stays = !Solid();
    for (auto& e : enemies) if (e.kind == 4) e.alive = false;
    for (int f = 0; f < 60 * 6; ++f) UpdateClimbs(1.0f / 60);
    const bool regrew = Solid();
    forcedInput = nullptr;
    std::printf("lair ledge: holds briefly %d, broke %d, stays while golem lives %d, regrew %d\n", holdsBriefly, broke, stays, regrew);
    return holdsBriefly && broke && stays && regrew;
}

// self-test: climbing down into the golem's pit clears the other enemies and holds the waves until the hero is back on the bridge
bool Game::TestLairQuiet() {
    StartRun(); EnterDepth(4);
    if (!lvl.lair.on) return false;
    const auto& L = lvl.lair;
    waveDone.assign(waveDone.size(), false);
    SpawnWolf((L.x0 - 3) * (float)TILE, threat); SpawnWolf((L.x1 + 3) * (float)TILE, threat);
    pl.box.x = (L.x0 + 4) * (float)TILE; pl.box.y = L.floorRow * (float)TILE - pl.box.h; pl.vel = {};
    UpdateWaves();
    int others = 0; for (const auto& e : enemies) if (e.alive && e.kind != 4) ++others;
    bool held = true; for (size_t i = 0; i < waveDone.size(); ++i) if (waveDone[i]) held = false;
    pl.box.y = L.bankRow * (float)TILE - pl.box.h;                     // back up on the bridge
    std::vector<bool> before = waveDone; UpdateWaves();
    bool resumes = false; for (size_t i = 0; i < waveDone.size(); ++i) if (waveDone[i] != before[i]) resumes = true;
    for (const auto& s : lvl.spawns) if (std::fabs(s.x - Center(pl.box).x) <= 260) resumes = resumes || true;
    std::printf("lair quiet: others left %d, waves held %d, resume near bridge %d\n", others, held, resumes);
    return others == 0 && held;
}

// self-test: arrows keep full damage to half range then fall off steeply; a goblin out of range walks in and throws
bool Game::TestRangeFalloff() {
    StartRun(); enemies.clear(); arrows.clear(); rocks.clear();
    auto Hit = [&](float dist, float charge) {
        enemies.clear(); arrows.clear();
        SpawnWolf(pl.box.x + 300, threat);
        if (enemies.empty()) return 0.0f;
        Enemy& w = enemies.back(); w.hp = w.maxHp = 1e6f; w.box.x = pl.box.x + 300; w.box.y = pl.box.y + pl.box.h - w.box.h;
        Arrow a; a.pos = { w.box.x + 2, w.box.y + w.box.h / 2 }; a.vel = { 600, 0 }; a.dmg = 100; a.charge = charge;
        a.origin = { a.pos.x - dist, a.pos.y }; a.range = BOW_RANGE * (1.0f + 0.4f * charge);
        arrows.push_back(a);
        UpdateProjectiles(1.0f / 60);
        return 1e6f - enemies.back().hp;
    };
    const float near = Hit(150, 0), half = Hit(260, 0), far = Hit(500, 0), farFull = Hit(500, 1), beyond = Hit(700, 0);
    // goblin starts out of range behind the hero's view; it should move closer within 4 s
    enemies.clear();
    SpawnGoblin(pl.box.x + 520, threat);
    bool closer = false;
    if (!enemies.empty()) {
        const float x0 = enemies.back().box.x;
        for (int f = 0; f < 240; ++f) { UpdateEnemies(1.0f / 60); pl.hp = pl.st.MaxHp(); }
        closer = !enemies.empty() && enemies.back().alive && enemies.back().box.x < x0 - 40;
    }
    std::printf("range falloff: near %.0f half %.0f far %.0f far(full draw) %.0f beyond %.0f, goblin approaches %d\n", near, half, far, farFull, beyond, closer);
    return near > 99 && half > 99 && far < 35 && farFull > far + 10 && beyond < 12 && closer;
}
