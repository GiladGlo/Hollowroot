#include "Game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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

// Goblin family: slow rock-throwers that keep their distance -> tougher Brute -> Warlord
const FormDef GOBLIN[3] = {
    { "Goblin",         22, 10, 55, 1.00f, 14, {  96, 140,  70, 255 }, { 255, 230, 120, 255 } },
    { "Goblin Brute",   38, 15, 60, 1.15f, 24, {  78, 112,  58, 255 }, { 255, 160,  60, 255 } },
    { "Goblin Warlord", 60, 22, 65, 1.28f, 42, { 130,  72,  58, 255 }, { 255,  60,  60, 255 } },
};
// Crystal Caves (depths 4-6) replace them: cave spiders (fast biters) and lizard men (spear throwers / stabbers)
const FormDef SPIDER[3] = {
    { "Cave Spider",     26, 8,  165, 1.00f, 13, {  70,  74,  92, 255 }, { 120, 255, 220, 255 } },
    { "Crystal Spider",  44, 13, 185, 1.20f, 24, {  90, 120, 160, 255 }, { 150, 220, 255, 255 } },
    { "Widow Queen",     72, 21, 205, 1.38f, 42, {  40,  24,  40, 255 }, { 255,  50,  80, 255 } },
};
const FormDef LIZARD[3] = {
    { "Lizard Man",      36, 12, 70, 1.00f, 18, {  70, 120,  80, 255 }, { 255, 210,  60, 255 } },
    { "Lizard Warrior",  58, 18, 76, 1.10f, 30, {  60,  96, 110, 255 }, { 255, 150,  40, 255 } },
    { "Lizard Chieftain",90, 26, 82, 1.20f, 50, { 120,  60,  50, 255 }, { 255,  60,  40, 255 } },
};
const FormDef& Form(const Enemy& e) {
    const FormDef* t = e.kind == 1 ? GOBLIN : e.kind == 2 ? SPIDER : e.kind == 3 ? LIZARD : WOLF;
    return t[std::clamp(e.form, 0, 2)];
}
constexpr float ROCK_G = 760.0f;

bool Overlap(const Box& a, const Box& b) {
    return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
}
float Approach(float v, float target, float step) {
    return v < target ? std::min(v + step, target) : std::max(v - step, target);
}
Vec Center(const Box& b) { return { b.x + b.w / 2, b.y + b.h / 2 }; }
const char* BiomeName(int d) {
    static const char* N[3] = { "Whispering Forest", "Crystal Caves", "Ruins Deep" };
    return N[world::Region(d)];
}

bool KLeft()    { return IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT); }
bool KRight()   { return IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT); }
bool KDown()    { return IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN); }
bool KJumpP()   { return IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_UP); }
bool KDownP()   { return IsKeyPressed(KEY_S) || IsKeyPressed(KEY_DOWN); }
bool KJumpH()   { return IsKeyDown(KEY_SPACE) || IsKeyDown(KEY_UP); }
bool KAttack()  { return IsKeyPressed(KEY_Q) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT); }
bool KBow()     { return IsKeyPressed(KEY_W) || IsMouseButtonPressed(MOUSE_BUTTON_RIGHT); }
bool KBowHeld() { return IsKeyDown(KEY_W) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT); }
bool KRoll()    { return IsKeyPressed(KEY_LEFT_SHIFT) || IsKeyPressed(KEY_E); }
bool KSprint()  { return IsKeyDown(KEY_LEFT_SHIFT); }
int  KSpell()   { for (int i = 0; i < NSPELL; ++i) if (IsKeyPressed(KEY_ONE + i) || IsKeyPressed(KEY_KP_1 + i)) return i; return -1; }
float Dist(world::Vec a, world::Vec b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

// ---- character screen layout (virtual 640x360), shared by drawing and mouse input
constexpr int CP_X = 34, CP_Y = 14, CP_W = 572, CP_H = 330, CP_AX = CP_X + 192, CP_AW = CP_W - 204;
Rectangle AttrRect(int i) { return { (float)CP_AX, (float)(CP_Y + 40 + i * 42), (float)CP_AW, 38 }; }
Rectangle SpellRect(int i) { return { (float)(CP_AX + i * 93), (float)(CP_Y + 264), 88, 38 }; }
Vector2 VMouse() {                                           // mouse in virtual HUD coordinates
    float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight(), s = std::min(sw / VW, sh / VH);
    Vector2 m = GetMousePosition();
    return { (m.x - (sw - VW * s) / 2) / s, (m.y - (sh - VH * s) / 2) / s };
}
void DrawSpellIcon(int i, float cx, float cy, Color c, bool known) {
    switch (i) {
    case SP_FIRE: DrawCircle((int)cx + 2, (int)cy, 6, c); DrawTriangle({ cx - 9, cy }, { cx + 1, cy + 5 }, { cx + 1, cy - 5 }, c); DrawCircle((int)cx + 2, (int)cy, 3, known ? Color{ 255, 235, 150, 255 } : c); break;
    case SP_FROST: for (int k = 0; k < 3; ++k) { float a = k * PI / 3; DrawLineEx({ cx - std::cos(a) * 9, cy - std::sin(a) * 9 }, { cx + std::cos(a) * 9, cy + std::sin(a) * 9 }, 2, c); } break;
    case SP_LIGHTNING: DrawLineEx({ cx + 4, cy - 10 }, { cx - 3, cy + 1 }, 2.5f, c); DrawLineEx({ cx - 3, cy + 1 }, { cx + 3, cy - 1 }, 2.5f, c); DrawLineEx({ cx + 3, cy - 1 }, { cx - 4, cy + 10 }, 2.5f, c); break;
    case SP_ROOT: for (int k = -1; k <= 1; ++k) DrawLineBezier({ cx + k * 6, cy + 10 }, { cx + k * 3 - 2, cy - 9 }, 2, c); break;
    }
}
void DrawAttrIcon(int i, float cx, float cy, Color c) {
    switch (i) {
    case 0: DrawLineEx({ cx - 6, cy + 6 }, { cx + 6, cy - 6 }, 2.2f, c); DrawLineEx({ cx - 6, cy }, { cx, cy + 6 }, 2, c); DrawCircle((int)(cx - 6), (int)(cy + 6), 1.8f, c); break;   // sword
    case 1: DrawRing({ cx - 2, cy }, 6.5f, 8, -70, 70, 12, c); DrawLineEx({ cx + 0.7f, cy - 7.5f }, { cx + 0.7f, cy + 7.5f }, 1, c); DrawLineEx({ cx - 7, cy }, { cx + 8, cy }, 1.4f, c); break;   // bow
    case 2: DrawPoly({ cx, cy }, 4, 7.5f, 0, c); DrawPoly({ cx, cy }, 4, 3.5f, 0, { 230, 240, 255, 255 }); break;                                   // arcane gem
    case 3: DrawCircle((int)(cx - 3), (int)(cy - 2), 3.6f, c); DrawCircle((int)(cx + 3), (int)(cy - 2), 3.6f, c); DrawTriangle({ cx - 6.6f, cy - 1 }, { cx, cy + 7 }, { cx + 6.6f, cy - 1 }, c); break;   // heart
    default: for (int k = 0; k < 2; ++k) { float x = cx - 5 + k * 6; DrawLineEx({ x, cy - 6 }, { x + 5, cy }, 2, c); DrawLineEx({ x + 5, cy }, { x, cy + 6 }, 2, c); } break;   // speed chevrons
    }
}
void KeyCap(float x, float y, const char* k, bool lit) {
    DrawRectangleRounded({ x, y, 13, 13 }, 0.3f, 4, lit ? Color{ 70, 60, 34, 255 } : Color{ 40, 38, 46, 255 });
    DrawRectangleRoundedLinesEx({ x, y, 13, 13 }, 0.3f, 4, 1, lit ? Color{ 230, 190, 100, 255 } : Color{ 90, 88, 100, 255 });
    DrawText(k, (int)(x + 7 - MeasureText(k, 10) / 2.0f), (int)y + 2, 10, lit ? Color{ 255, 230, 150, 255 } : Color{ 160, 160, 170, 255 });
}

constexpr float GRAVITY = 1800.0f, JUMP_V = 635.0f, MAX_FALL = 900.0f, ARROW_G = 300.0f;

} // namespace

//                               name              mana  cooldown  colour
const SpellDef SPELLS[NSPELL] = { { "Firebolt",        8, 0.45f, { 255, 130,  40, 255 } },
                                  { "Frost Nova",     18, 6.0f,  { 120, 210, 255, 255 } },
                                  { "Chain Lightning",14, 2.5f,  { 255, 236, 110, 255 } },
                                  { "Root Snare",     14, 7.0f,  { 130, 205,  80, 255 } } };

// ---------------------------------------------------------------- flow

void Game::Init() {
    state = State::Title;
    rng = rpg::Rng(fixedSeed ? fixedSeed : std::random_device{}());   // --seed N: repeatable levels for tests
    runSeed = (uint32_t)rng.Int(1, 1 << 30);
    lvl = world::Generate(runSeed, 1);   // background for title screen
    cam = { lvl.start.x + 200, lvl.PixelH() - VH / 2.0f };
}

void Game::StartRun() {
    debugBoosted = false;
    runSeed = (uint32_t)rng.Int(1, 1 << 30);
    pl.hp = pl.st.MaxHp();
    pl.stamina = pl.st.MaxStamina(); pl.exhaustT = 0; pl.hanging = false;
    pl.mana = pl.st.MaxMana();
    if (allSpells) for (int i = 0; i < NSPELL; ++i) pl.spellRank[i] = std::max(pl.spellRank[i], 1);
    for (float& c : pl.spellCd) c = 0;
    kills = 0; msgT = 0;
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
                if (k == 99) {                                // test: first platform with a pit right beside it
                    int xe = x; while (lvl.At(xe + 1, y) == world::Platform) ++xe;
                    if (!(x > 0 && lvl.surf[x - 1] < 0) && !(xe + 1 < lvl.w && lvl.surf[xe + 1] < 0) && !(lvl.surf[x] < 0) && !(lvl.surf[xe] < 0)) continue;
                } else if (n++ < k) continue;
                pl.box.x = x * (float)TILE + 20; pl.box.y = y * (float)TILE - pl.box.h; pl.vel = {};
                cam = Center(pl.box);
                enemies.clear();
                waveDone.assign(waveDone.size(), true);
                return true;
            }
    return false;
}

bool Game::DebugWarpToClimb(int stage) {
    if (stage == 3) {                                       // next to the first pit
        for (int c = 4; c < lvl.w; ++c)
            if (lvl.surf[c] < 0) {
                pl.box.x = (c - 3) * (float)TILE; pl.box.y = lvl.surf[c - 3] * (float)TILE - pl.box.h; pl.vel = {};
                cam = Center(pl.box); enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [](const Enemy& e) { return !e.flying; }), enemies.end()); waveDone.assign(waveDone.size(), true);
                return true;
            }
        return false;
    }
    if (lvl.climbs.empty()) return false;
    const auto& t = lvl.climbs[0];
    int row = stage == 0 ? t.groundRow : stage == 1 ? (t.groundRow + t.topRow) / 2 : stage == 4 ? t.topRow : t.topRow + 3;
    for (int r = row; r < lvl.h; ++r)                      // stand on whatever is under that row near the trunk
        for (int dx = 0; dx <= 4; ++dx)
            for (int sgn : { 1, -1 }) {
                int c = t.cx + sgn * (dx + 1);
                if (lvl.At(c, r) != world::Empty && lvl.At(c, r - 1) == world::Empty) {
                    pl.box.x = c * (float)TILE + 7; pl.box.y = r * (float)TILE - pl.box.h; pl.vel = {};
                    cam = Center(pl.box); enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [](const Enemy& e) { return !e.flying; }), enemies.end()); waveDone.assign(waveDone.size(), true);
                    return true;
                }
            }
    return false;
}

void Game::DebugJumpRegion() {                                 // F9: title -> new run at depth 4; in play -> first depth of the next region
    const int target = state == State::Title ? 4 : ((depth - 1) / 3 + 1) * 3 + 1;
    if (state == State::Title) StartRun();
    for (int i = 0; i < NSPELL; ++i) pl.spellRank[i] = SPELL_MAX_RANK;            // every spell at rank 5
    if (!debugBoosted) {                                                           // 40 attribute points, 8 in each of the five
        debugBoosted = true;
        pl.st.str += 8; pl.st.dex += 8; pl.st.intl += 8; pl.st.vit += 8; pl.st.agi += 8;
    }
    pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana(); pl.stamina = pl.st.MaxStamina();
    EnterDepth(target);
    Notice(TextFormat("DEBUG: jumped to depth %d", target), { 200, 200, 255, 255 });
}

void Game::EnterDepth(int d) {
    depth = d;
    lvl = world::Generate(runSeed + (uint32_t)d * 101u, d);
    threat = rpg::Threat(depth, pl.level);
    enemies.clear(); arrows.clear(); rocks.clear(); orbs.clear(); parts.clear(); texts.clear(); bolts.clear(); scrolls.clear(); fx.clear();
    waveDone.assign(lvl.spawns.size(), false);
    pl.box.x = lvl.start.x - pl.box.w / 2;
    pl.box.y = lvl.start.y - pl.box.h;
    pl.vel = {};
    pl.peakY = pl.box.y;
    pl.lastSafe = { pl.box.x, pl.box.y };
    pl.facing = 1;
    cam = Center(pl.box);
    banner = 3.0f;
    crumbleT.assign(lvl.crumbles.size(), 0.0f); crumbleGone.assign(lvl.crumbles.size(), 0.0f);
    cacheOpen.assign(lvl.climbs.size(), false);
    for (size_t i = 0; i < lvl.climbs.size(); ++i) SpawnBird((int)i);
    depthKills = 0; levelScrollDropped = false;
    PlaceCampfire();
    PlaceRemains();
}

void Game::Update(float dt) {
    time += dt;
    if (IsKeyPressed(KEY_F5)) {                                   // cycle graphics quality
        gfxQuality = (gfxQuality + 1) % 3; SaveSettings();
        const char* q[3] = { "Low", "High", "Ultra" };
        if (state == State::Playing) Notice(TextFormat("Graphics: %s", q[gfxQuality]), { 200, 220, 255, 255 });
    }
    switch (state) {
    case State::Title:
        cam.x += 40 * dt;
        if (cam.x > lvl.PixelW() - VW) cam.x = VW / 2.0f;
        if (IsKeyPressed(KEY_O)) { titleOpts = !titleOpts; SfxUi(titleOpts ? "ui_open" : "ui_back", 0.6f); }
        if (titleOpts) { UpdateVolumeMenu(); if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER)) { titleOpts = false; SfxUi("ui_back", 0.6f); } return; }
        if (IsKeyPressed(KEY_F9)) { DebugJumpRegion(); return; }     // debug: start a run in the Crystal Caves
        if (IsKeyPressed(KEY_ENTER) && !IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) StartRun();
        else if (IsKeyPressed(KEY_L)) OpenSlots(false);
        else if (IsKeyPressed(KEY_ESCAPE)) wantQuit = true;
        return;
    case State::Slots:
        UpdateSlots(dt);
        return;
    case State::Paused:
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) { state = State::Playing; SfxUi("ui_back", 0.6f); }
        if (IsKeyPressed(KEY_Q)) { state = State::Title; }
        UpdateVolumeMenu();
        return;
    case State::CharPanel: {
        if (IsKeyPressed(KEY_C) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_TAB)) state = State::Playing;
        int* attr[5] = { &pl.st.str, &pl.st.dex, &pl.st.intl, &pl.st.vit, &pl.st.agi };
        for (float& f : panelFlash) f = std::max(0.0f, f - dt);
        Vector2 m = VMouse();
        panelHover = -1;
        for (int i = 0; i < 5; ++i) if (CheckCollisionPointRec(m, AttrRect(i))) panelHover = i;
        for (int i = 0; i < NSPELL; ++i) if (CheckCollisionPointRec(m, SpellRect(i))) panelHover = 5 + i;
        const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        for (int i = 0; i < 5; ++i)
            if (pl.attrPoints > 0 && (IsKeyPressed(KEY_ONE + i) || (click && panelHover == i))) {
                (*attr[i])++; pl.attrPoints--; panelFlash[i] = 0.35f; SfxUi("ui_ok", 0.6f);
                if (i == 3) pl.hp += 10;
            }
        // spell cards are shown in key order (card k = key k+1). Drag a card onto another to swap their keys;
        // a click (no drag) or 6-9 ranks it up; Shift+6-9 moves that card one place to the left.
        auto RankUp = [&](int k) {
            int s = pl.slot[k];
            if (pl.skillPoints <= 0 || pl.spellRank[s] <= 0 || pl.spellRank[s] >= SPELL_MAX_RANK) return;
            if (pl.level < SpellRankLevel(pl.spellRank[s] + 1)) { SfxUi("ui_error", 0.7f); Notice(TextFormat("%s rank %d needs level %d", SPELLS[s].name, pl.spellRank[s] + 1, SpellRankLevel(pl.spellRank[s] + 1)), { 200, 200, 200, 255 }); return; }
            pl.spellRank[s]++; pl.skillPoints--; panelFlash[5 + k] = 0.35f; SfxUi("learn", 0.6f, 1.1f);
        };
        const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        for (int k = 0; k < NSPELL; ++k)
            if (IsKeyPressed(KEY_SIX + k)) {
                if (shift && k > 0) { std::swap(pl.slot[k], pl.slot[k - 1]); panelFlash[5 + k - 1] = 0.35f; }
                else if (!shift) RankUp(k);
            }
        if (click && panelHover >= 5) { panelDrag = panelHover - 5; panelDragFrom = m; }
        if (panelDrag >= 0 && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            const bool moved = std::fabs(m.x - panelDragFrom.x) + std::fabs(m.y - panelDragFrom.y) > 6;
            if (moved && panelHover >= 5 && panelHover - 5 != panelDrag) {
                std::swap(pl.slot[panelDrag], pl.slot[panelHover - 5]);
                panelFlash[panelHover] = 0.35f; panelFlash[5 + panelDrag] = 0.35f;
            } else if (!moved && panelHover == 5 + panelDrag) RankUp(panelDrag);
            panelDrag = -1;
        }
        if (state != State::CharPanel) panelDrag = -1;
        return;
    }
    case State::Dead:
        if (IsKeyPressed(KEY_ENTER) && !IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) StartRun();
        else if (IsKeyPressed(KEY_L)) OpenSlots(false);
        return;
    case State::Playing:
        if (IsKeyPressed(KEY_F9)) { DebugJumpRegion(); return; }
        break;
    }

    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) { state = State::Paused; SfxUi("ui_open", 0.5f); return; }
    if (IsKeyPressed(KEY_C)) { state = State::CharPanel; SfxUi("ui_open", 0.7f); return; }
    if (IsKeyPressed(KEY_TAB)) CycleTarget();
    if (IsKeyPressed(KEY_F) && NearRemains()) { SearchRemains(); }
    else if (IsKeyPressed(KEY_F) && NearCampfire()) {                 // rest at the campfire: full recovery, then pick a save slot
        pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana(); pl.stamina = pl.st.MaxStamina(); pl.exhaustT = 0;
        SfxUi("heal", 0.6f);
        OpenSlots(true);
        return;
    }

    if (hitStop > 0) { hitStop -= dt; return; }
    msgT = std::max(0.0f, msgT - dt); noManaT = std::max(0.0f, noManaT - dt);
    banner = std::max(0.0f, banner - dt);
    shake  = std::max(0.0f, shake - dt);

    UpdatePlayer(dt);
    UpdateWaves();
    UpdateEnemies(dt);
    UpdateProjectiles(dt);
    UpdateSpells(dt);
    UpdateClimbs(dt);

    for (auto& p : parts) { p.vel.y += 400 * dt; p.pos.x += p.vel.x * dt; p.pos.y += p.vel.y * dt; p.life -= dt; }
    parts.erase(std::remove_if(parts.begin(), parts.end(), [](const Particle& p) { return p.life <= 0; }), parts.end());
    for (auto& t : texts) { t.t += dt; t.pos.y -= 30 * dt; }
    texts.erase(std::remove_if(texts.begin(), texts.end(), [](const FloatTxt& t) { return t.t > 1.0f; }), texts.end());

    // music: are enemies engaging the hero?
    {
        bool fight = false;
        const Vec pcm = Center(pl.box);
        for (const auto& e : enemies) {
            if (!e.alive) continue;
            const Vec ec = Center(e.box);
            const float d = std::fabs(ec.x - pcm.x) + 0.5f * std::fabs(ec.y - pcm.y);
            if (e.flying ? e.bstate >= 1 && d < 500 : d < 360) { fight = true; break; }
        }
        combatMusic = fight;
    }
    // Camera with look-ahead
    Vec pc = Center(pl.box);
    // look higher when up in a treetop or when the nest's hawk is around, so the sky above the player stays in view
    float wantLift = 0;
    if (pl.box.y < (world::SKY_ROWS + 4) * (float)TILE) wantLift = 45;
    for (const auto& e : enemies) if (e.alive && e.flying && std::fabs(Center(e.box).x - pc.x) < 420) wantLift = 75;
    camLift += (wantLift - camLift) * std::min(1.0f, 2.5f * dt);
    float tx = pc.x + pl.facing * 40, ty = pc.y - 20 - camLift;
    float k = std::min(1.0f, 6.0f * dt);
    cam.x += (tx - cam.x) * k;
    cam.y += (ty - cam.y) * k;
    cam.x = std::clamp(cam.x, VW / 2.0f, lvl.PixelW() - VW / 2.0f);
    cam.y = std::clamp(cam.y, VH / 2.0f - 110.0f, lvl.PixelH() - VH / 2.0f);   // may rise above the level top: open sky up there

    // Exit portal
    Vec feet = { pc.x, pl.box.y + pl.box.h };
    if (std::fabs(feet.x - lvl.exit.x) < 22 && std::fabs(feet.y - lvl.exit.y) < 40) {
        pl.hp = std::min(pl.st.MaxHp(), pl.hp + pl.st.MaxHp() * 0.3f);
        EnterDepth(depth + 1);
        SfxUi("portal", 0.9f);
    }

    if (pl.hp <= 0) {
        lostXp = pl.xp / 2;          // lose half the progress toward next level, never a level
        pl.xp -= lostXp;
        state = State::Dead;
        SfxUi("die", 1.0f);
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
    p.castT = std::max(0.0f, p.castT - dt);
    if (p.novaT > 0 && (p.novaT -= dt) <= 0) { p.novaT = 0; ReleaseNova(); }
    for (float& c : p.spellCd) c = std::max(0.0f, c - dt);
    p.mana = std::min(st.MaxMana(), p.mana + st.ManaRegen() * dt);

    Input in;
    if (forcedInput) in = *forcedInput;
    else if (bot) in = BotInput(dt);
    else {
        in = { KLeft(), KRight(), KDown(), KJumpP(), KJumpH(), KAttack(), KBow(), KRoll(), KSpell(), KBowHeld(), KSprint() };
        in.downP = KDownP();
        if (in.spell >= 0) in.spell = p.slot[in.spell];          // keys follow the order set on the character screen
    }
    if (Enemy* t = FindTarget(560)) curTarget = t->uid; else curTarget = -1;
    if (debugHoldBow) { in.bow = !p.drawing; in.bowHeld = true; }
    if (debugWalk) in.right = true;
    int dir = (in.right ? 1 : 0) - (in.left ? 1 : 0);
    p.exhaustT = std::max(0.0f, p.exhaustT - dt);
    p.hangCd = std::max(0.0f, p.hangCd - dt);
    p.pullT = std::max(0.0f, p.pullT - dt);
    const bool tired = p.exhaustT > 0;

    // ---- hanging from a ledge: stamina drains; Jump pulls up, Down (or running out of stamina) lets go
    if (p.hanging) {
        p.vel = {}; p.onGround = false; p.peakY = p.box.y;
        SpendStamina(4.0f * dt);
        if (in.jumpP && p.stamina >= 6 && !tired) {
            SpendStamina(6);
            p.hanging = false; p.pullT = 0.22f;
            p.box.y = p.hangTop - p.box.h - 0.1f;
            if (!p.hangUnder) p.box.x = p.facing > 0 ? p.hangCol * (float)TILE + 1 : (p.hangCol + 1) * (float)TILE - p.box.w - 1;
            p.hangUnder = false;
            p.onGround = true; p.peakY = p.box.y; p.jumpBuf = 0; p.coyote = 0; p.lastSafe = { p.box.x, p.box.y };
            Event(EV_JUMP, { Center(p.box).x, p.box.y + p.box.h });
            return;                                           // the Space press is used up by the pull-up (no extra jump)
        } else if (in.downP || p.stamina <= 0 || p.exhaustT > 0) {   // let go (Down again): drop through the branch below the hands
            p.hanging = false; p.hangCd = 0.4f; p.vel.y = 40;
            if (p.hangUnder) { p.dropT = 0.2f; p.hangUnder = false; }
        }
        if (p.hanging) return;
    }
    if (p.staminaDelay > 0) p.staminaDelay -= dt;
    else if (!p.sprinting && !(p.drawing && p.drawHold > BOW_DRAW)) p.stamina = std::min(st.MaxStamina(), p.stamina + st.StaminaRegen() * dt);

    p.rollBuf = in.roll ? 0.25f : std::max(0.0f, p.rollBuf - dt);
    // Roll
    if (in.roll && p.rollT <= 0 && p.rollCd <= 0 && p.stamina >= 10 && !tired) {
        p.rollT = 0.30f; p.rollCd = st.RollCooldown(); SpendStamina(10);
        Sfx("roll", Center(p.box), 0.8f);
        p.invuln = std::max(p.invuln, 0.30f); p.attackT = 0;
        if (dir) p.facing = dir;
        Event(EV_ROLL, { Center(p.box).x, p.box.y + p.box.h }, (float)p.facing);
    }
    if (p.rollT > 0) {
        p.rollT -= dt;
        p.vel.x = p.facing * 420.0f;
    } else {
        float target = dir * st.MoveSpeed();
        // sprint: keep holding Shift while moving (a tap of Shift is still the roll)
        p.sprinting = in.sprint && dir != 0 && !tired && p.stamina > 0 && p.attackT <= 0 && !p.drawing && p.castT <= 0;
        if (p.sprinting) { target *= 1.45f; SpendStamina(12.0f * dt); }
        if (tired) target *= 0.6f;
        if (p.attackT > 0 && p.onGround) target *= 0.3f;
        if (p.drawT > 0 && p.onGround) target *= 0.35f;           // slow down while drawing the bow
        if (p.castT > 0 && p.onGround) target *= 0.5f;
        float accel = p.onGround ? (dir ? 2000.0f : 2400.0f) : 1400.0f;
        p.vel.x = Approach(p.vel.x, target, accel * dt);
        if (dir && p.attackT <= 0 && p.drawT <= 0 && p.castT <= 0) p.facing = dir;
    }

    // Jump (buffer + coyote time), drop-through with Down + Jump
    if (in.jumpP) p.jumpBuf = 0.12f;
    p.coyote = p.onGround ? 0.10f : std::max(0.0f, p.coyote - dt);
    if (p.jumpBuf > 0 && p.coyote > 0) { p.vel.y = -JUMP_V; p.jumpBuf = 0; p.coyote = 0; if (p.onGround) Event(EV_JUMP, { Center(p.box).x, p.box.y + p.box.h }); Sfx("jump", Center(p.box), 0.6f); }
    float g = (p.vel.y < 0 && !in.jumpH) ? GRAVITY * 2.2f : GRAVITY;
    p.vel.y = std::min(p.vel.y + g * dt, MAX_FALL);

    p.hp = std::min(st.MaxHp(), p.hp + st.HpRegen() * dt);

    // Melee: 3-hit combo
    if (in.attack && p.attackT <= 0 && p.rollT <= 0) {
        if (tired || p.stamina < 1) { if (noManaT <= 0) { Text({ Center(p.box).x, p.box.y - 12 }, "Too tired", { 255, 140, 110, 255 }); noManaT = 0.6f; } goto noSwing; }
        p.combo = p.comboWindow > 0 ? (p.combo % 3) + 1 : 1;
        SpendStamina(p.combo == 3 ? 7.0f : 4.0f);
        p.attackT = p.combo == 3 ? 0.36f : 0.28f;
        Sfx("swing", Center(p.box), p.combo == 3 ? 1.0f : 0.8f, p.combo == 3 ? 0.85f : 1.0f + 0.06f * p.combo);
        p.comboWindow = p.attackT + 0.35f;
        p.swingId++;
        p.vel.x += p.facing * 60.0f;
    }
noSwing:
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

    // Bow: press to draw; hold to charge (speed, damage, range; full draw = crit); release fires.
    // A tap still fires a quick shot once the short draw (BOW_DRAW) is done. Arrows are aimed at the current target.
    if (in.bow && !p.drawing && p.bowCd <= 0 && p.rollT <= 0 && p.attackT <= 0 && p.castT <= 0) { p.drawing = true; p.drawHold = 0; p.charge = 0; Sfx("bow_draw", Center(p.box), 0.7f); }
    if (p.drawing && (p.rollT > 0 || p.hurtFlash > 0)) { p.drawing = false; p.bowAnim = 0; aimArc.clear(); }   // interrupted
    if (p.drawing) {
        p.drawHold += dt;
        if (p.drawHold > BOW_DRAW) SpendStamina(9.0f * dt);   // holding a charged draw is tiring
        const bool shaky = p.stamina <= 0;
        if (!shaky) p.charge = std::clamp((p.drawHold - BOW_DRAW) / 0.84f, 0.0f, 1.0f);
        p.bowAnim = BOW_ANIM - std::min(p.drawHold, BOW_DRAW - 0.001f);    // hold the full-draw pose
        Enemy* t = FindTarget(560);
        if (t && std::fabs(Center(t->box).x - Center(p.box).x) > 4) p.facing = Center(t->box).x < Center(p.box).x ? -1 : 1;
        const Vec from = { Center(p.box).x + p.facing * 12.0f, p.box.y + 5 };   // at the bow grip: the skinned hero holds the bow at shoulder height
        const float speed = 520.0f + 380.0f * p.charge;
        const Vec v = ArrowVel(from, speed, t);
        p.aimAng = std::atan2(-v.y, std::fabs(v.x));
        aimArc.clear();
        if (p.drawHold > BOW_DRAW) {                          // trajectory preview
            Vec q = from, w = v;
            for (int i = 0; i < 60; ++i) {
                for (int k = 0; k < 3; ++k) { w.y += ARROW_G * 0.012f; q.x += w.x * 0.012f; q.y += w.y * 0.012f; }
                if (lvl.IsSolid((int)(q.x / TILE), (int)(q.y / TILE))) break;
                aimArc.push_back(q);
            }
        }
        if ((!in.bowHeld || shaky) && p.drawHold >= BOW_DRAW) {
            if (shaky && in.bowHeld) { p.charge *= 0.5f; Text({ Center(p.box).x, p.box.y - 12 }, "shaky!", { 255, 160, 120, 255 }); }
            Arrow a;
            a.pos = from; a.vel = v; a.charge = p.charge;
            a.crit = p.charge >= 0.98f || rng.Chance(st.CritChance());
            a.dmg = 9.0f * st.RangedMult() * (1.0f + 1.5f * p.charge) * (a.crit ? 1.75f : 1.0f);
            a.life = 2.6f;
            arrows.push_back(a);
            Sfx("bow_release", Center(p.box), 0.8f + 0.2f * p.charge, 1.1f - 0.2f * p.charge);
            p.drawing = false; p.bowCd = 0.34f; p.bowAnim = BOW_ANIM - BOW_DRAW; aimArc.clear();
        }
    } else p.aimAng *= 0.8f;
    p.drawT = p.drawing ? 1.0f : 0.0f;                        // flag used elsewhere: slows movement, locks facing, blocks casting

    if (in.spell >= 0) CastSpell(in.spell);

    // ---- Down on a branch: lower yourself to hang beneath it (Down again drops, Jump climbs back up)
    if (in.downP && p.onGround && !tired && p.stamina > 2 && p.rollT <= 0 && p.attackT <= 0 && !p.drawing && p.hangCd <= 0) {
        const int fr = (int)((p.box.y + p.box.h + 1) / TILE);
        const int cxm = (int)((p.box.x + p.box.w / 2) / TILE);
        if (lvl.At(cxm, fr) == world::Platform && lvl.At(cxm, fr + 1) == world::Empty && lvl.At(cxm, fr + 2) != world::Solid) {
            p.hanging = true; p.hangUnder = true; p.hangCol = cxm; p.hangTop = fr * (float)TILE;
            p.box.y = p.hangTop - 4;
            p.vel = {}; p.onGround = false; p.peakY = p.box.y;
            return;
        }
    }

    // ---- ledge grab: falling past the top of a ledge/branch while holding toward it
    if (!p.onGround && p.vel.y > 0 && dir != 0 && p.hangCd <= 0 && p.rollT <= 0 && !tired && p.stamina > 2 && p.attackT <= 0 && !p.drawing) {
        int cx = dir > 0 ? (int)((p.box.x + p.box.w + 3) / TILE) : (int)((p.box.x - 3) / TILE);
        int r = (int)((p.box.y + 8) / TILE);
        float top = r * (float)TILE;
        bool ledge = lvl.At(cx, r) != world::Empty && lvl.At(cx, r - 1) == world::Empty && lvl.At(cx, r - 2) != world::Solid;
        bool reach = top >= p.box.y - 2 && top <= p.box.y + 16;
        int ownCol = dir > 0 ? (int)((p.box.x + p.box.w - 1) / TILE) : (int)((p.box.x + 1) / TILE);
        if (ledge && reach && ownCol != cx && lvl.At(ownCol, r) == world::Empty) {
            p.hanging = true; p.hangCol = cx; p.hangTop = top; p.facing = dir;
            p.box.y = top - 4;
            p.box.x = dir > 0 ? cx * (float)TILE - p.box.w - 0.5f : (cx + 1) * (float)TILE + 0.5f;
            p.vel = {}; p.peakY = p.box.y;
            return;
        }
    }
    const bool wasOnGround = p.onGround; const float fallV = p.vel.y;
    world::MoveAndCollide(lvl, p.box, p.vel, dt, p.onGround, p.dropT > 0);
    if (!wasOnGround && p.onGround && fallV > 300) { Event(EV_LAND, { Center(p.box).x, p.box.y + p.box.h }, fallV); Sfx("land", Center(p.box), std::min(1.0f, fallV / 800.0f)); p.stepDist = 0; }
    if (p.onGround && std::fabs(p.vel.x) > 20 && p.rollT <= 0) {                // footsteps: grass, or wood on branches / decks
        p.stepDist += std::fabs(p.vel.x) * dt;
        if (p.stepDist > 34) {
            p.stepDist = 0;
            const bool wood = lvl.At((int)((p.box.x + p.box.w / 2) / TILE), (int)((p.box.y + p.box.h + 2) / TILE)) == world::Platform;
            Sfx(wood ? "step_wood" : "step_grass", { Center(p.box).x, p.box.y + p.box.h }, p.sprinting ? 0.55f : 0.4f);
        }
    }
    if (!p.onGround) p.peakY = std::min(p.peakY, p.box.y);
    else {
        if (!wasOnGround) {                                   // falling damage beyond 5 tiles: 4% max HP per extra tile, a roll on landing cuts it to 40%
            float tiles = (p.box.y - p.peakY) / TILE;
            if (tiles > 5.0f) {
                float dmg = st.MaxHp() * 0.04f * (tiles - 5.0f);
                bool rolled = p.rollT > 0 || p.rollBuf > 0;
                if (rolled) { dmg *= 0.4f; Text({ Center(p.box).x, p.box.y - 24 }, "ROLL!", { 160, 230, 255, 255 }); }
                p.hp -= dmg; p.hurtFlash = 0.25f; shake = std::max(shake, 0.2f + 0.02f * tiles);
                Text(Center(p.box), "-" + std::to_string((int)std::ceil(dmg)), { 255, 80, 80, 255 });
                Event(EV_LAND, { Center(p.box).x, p.box.y + p.box.h }, 1400);
            }
        }
        p.peakY = p.box.y;
    }
    if (p.onGround) {
        int c0 = (int)(p.box.x / TILE), c1 = (int)((p.box.x + p.box.w) / TILE);
        int row = (int)((p.box.y + p.box.h + 1) / TILE);
        if (lvl.At(c0, row) != world::Empty && lvl.At(c1, row) != world::Empty && !lvl.IsLava(c0) && !lvl.IsLava(c1)) p.lastSafe = { p.box.x, p.box.y };
    }

    // Lava: a quarter of max HP, set alight, and flung back onto the nearer bank
    for (const auto& lv : lvl.lava) {
        const float lx0 = lv.x0 * (float)TILE, lx1 = (lv.x1 + 1) * (float)TILE, cx = Center(p.box).x;
        if (cx < lx0 + 2 || cx > lx1 - 2 || p.box.y + p.box.h < lv.row * (float)TILE + 12) continue;
        p.invuln = 0;
        const bool left = cx - lx0 < lx1 - cx;
        DamagePlayer(st.MaxHp() * 0.25f, left ? -1.0f : 1.0f);
        p.burnT = 2.0f; p.burnTick = 0.5f;
        p.box.x = left ? lx0 - p.box.w - 4 : lx1 + 4;
        p.box.y = lv.row * (float)TILE - p.box.h - 1;
        p.vel = { (left ? -1.0f : 1.0f) * 160.0f, -380.0f }; p.peakY = p.box.y;
        p.hanging = false; p.rollT = 0;
        p.invuln = 1.0f;
        Text({ cx, p.box.y - 20 }, "BURNED!", { 255, 150, 40, 255 });
        Sfx("explode", { cx, lv.row * (float)TILE }, 0.6f, 1.4f);
        Burst({ cx, lv.row * (float)TILE }, { 255, 140, 40, 255 }, 16, 220);
        Event(EV_BREAK, { cx, lv.row * (float)TILE }, 0, { 255, 120, 30, 255 });
        break;
    }
    if (p.burnT > 0) {                                       // after-burn: three small ticks, embers off the hero
        p.burnT -= dt; p.burnTick -= dt;
        if (rng.Chance(dt * 18)) {
            Particle q; q.pos = { p.box.x + rng.Float(0, p.box.w), p.box.y + rng.Float(0, p.box.h * 0.7f) };
            q.vel = { rng.Float(-20, 20), rng.Float(-160, -90) }; q.maxLife = q.life = rng.Float(0.2f, 0.4f); q.size = 1.6f;
            q.col = rng.Chance(0.5f) ? Color{ 255, 150, 40, 255 } : Color{ 255, 220, 90, 255 }; parts.push_back(q);
        }
        if (p.burnTick <= 0 && p.burnT > 0) {
            p.burnTick = 0.6f;
            float d = st.MaxHp() * 0.02f; p.hp -= d;
            Text(Center(p.box), "-" + std::to_string((int)std::ceil(d)), { 255, 150, 60, 255 });
        }
    }

    // Fell into a pit: lose 25% max HP, respawn at last safe ground
    if (p.box.y > lvl.PixelH() + 64) {
        p.invuln = 0;
        DamagePlayer(st.MaxHp() * 0.25f, 0);
        p.box.x = p.lastSafe.x; p.box.y = p.lastSafe.y; p.vel = {}; p.peakY = p.box.y;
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
    if (near && best < 300 && std::fmod(botT, 0.5f) < dt) {         // spells, by priority
        int close = 0;
        for (const auto& e : enemies) if (Dist(Center(e.box), pc) < 100) close++;
        auto Ok = [&](int s) { return pl.spellRank[s] > 0 && pl.spellCd[s] <= 0 && pl.mana >= SPELLS[s].cost; };
        if (close >= 2 && Ok(SP_FROST)) in.spell = SP_FROST;
        else if (best < 150 && close >= 2 && Ok(SP_ROOT)) in.spell = SP_ROOT;
        else if (enemies.size() >= 3 && best < 250 && Ok(SP_LIGHTNING)) in.spell = SP_LIGHTNING;
        else if (best > 80 && Ok(SP_FIRE)) in.spell = SP_FIRE;
        if (in.spell >= 0 && (Center(near->box).x < pc.x ? -1 : 1) != pl.facing) { in.left = Center(near->box).x < pc.x; in.right = !in.left; }
        if (in.spell >= 0) return in;
    }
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
        pitAhead = pitAhead || lvl.IsLava(col + 1) || lvl.IsLava(col + 2);      // jump lava flows like gaps
        bool wallAhead = lvl.IsSolid(col + 1, row - 1);
        in.jumpP = in.jumpH = pl.onGround && (pitAhead || wallAhead);
        if (!pl.onGround && pl.vel.y < 0) in.jumpH = true;
    }
    return in;
}

void Game::DamagePlayer(float dmg, float knockDir) {
    if (pl.invuln > 0) return;
    pl.hp -= dmg;
    if (pl.hp > 0) Sfx("hurt", Center(pl.box), 0.8f);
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
        SfxUi("levelup", 0.8f);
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
    while (col < lvl.w - 2 && lvl.IsLava(col)) ++col;
    float gy = lvl.GroundYNear(col, &found);
    if (gy < 0) return;
    Enemy e;
    e.kind = world::Region(depth) == 1 ? 2 : 0;               // caves: spiders instead of wolves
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
    e.dmg = d.dmg * m;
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
    while (col < lvl.w - 2 && lvl.IsLava(col)) ++col;
    float gy = lvl.GroundYNear(col, &found);
    if (gy < 0) return;
    Enemy e;
    e.kind = world::Region(depth) == 1 ? 3 : 1;               // caves: lizard men instead of goblins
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
    e.dmg = d.dmg * m;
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
    if (e.box.y > lvl.PixelH() + 64) { e.alive = false; statFalls++; }
    e.lastHitT += dt;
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
    e.maxHp = e.hp = 40 * m; e.dmg = 14 * m; e.speed = 300; e.scale = 1;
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
        if (e.box.y > lvl.PixelH() + 64) { e.alive = false; kills++; GainXp(e.xp); }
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
        e.freezeT = std::max(0.0f, e.freezeT - dt); e.slowT = std::max(0.0f, e.slowT - dt); e.rootT = std::max(0.0f, e.rootT - dt);
        e.stunT = std::max(0.0f, e.stunT - dt);
        e.voiceT -= dt;
        if (!e.flying && (e.kind == 0 || e.kind == 2) && e.ai == Enemy::Chase && e.voiceT <= 0 && rng.Chance(dt * 0.4f)) {   // the odd growl / hiss while hunting
            if (e.kind == 2) Sfx("wolf_snarl", Center(e.box), 0.35f, 1.9f - 0.15f * e.form);
            else Sfx("wolf_growl", Center(e.box), 0.45f, 1.05f - 0.12f * e.form);
            e.voiceT = 3.0f;
        }
        if (e.bleedT > 0) {                                   // thorned roots
            e.bleedT -= dt; e.burnTick -= e.burnT > 0 ? 0 : dt;
            if (e.burnT <= 0 && e.burnTick <= 0) { e.burnTick = 0.5f; DamageEnemy(e, e.bleedDps * 0.5f, false, 0, true); if (!e.alive) continue; }
        }
        if (e.burnT > 0) {
            e.burnT -= dt; e.burnTick -= dt;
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
                if (adx < 60 + e.box.w / 2 && sameLevel && e.onGround) {
                    e.ai = Enemy::Windup; e.aiT = 0.35f;
                    if (e.voiceT <= 0) { Sfx("wolf_snarl", ec, 0.75f, 1.1f - 0.12f * e.form); e.voiceT = 1.6f; }
                }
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
        const float slowK = e.slowT > 0 && e.onGround ? 0.45f : 1.0f;     // frost slow (never mid-jump: a slowed leap would fall short)
        e.vel.x *= slowK;
        world::MoveAndCollide(lvl, e.box, e.vel, dt, e.onGround, false);
        e.vel.x /= slowK;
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
    e.hp -= dmg;
    e.lastHitT = 0;
    if (dot) {
        Text({ Center(e.box).x, e.box.y - 6 }, std::to_string((int)std::lround(dmg)), { 255, 160, 70, 255 });
    } else {
        e.hurtT = 0.18f;
        if (e.rootT <= 0 && e.stunT <= 0) { e.vel.x = knockDir * 260.0f / e.scale; e.vel.y = -140.0f / e.scale; }
        if (e.form == 0 && !e.elite && e.ai == Enemy::Windup) { e.ai = Enemy::Recover; e.aiT = 0.3f; }   // base wolves get interrupted
        Text({ Center(e.box).x, e.box.y - 6 }, std::to_string((int)std::lround(dmg)) + (crit ? "!" : ""),
             crit ? Color{ 255, 210, 60, 255 } : Color{ 255, 255, 255, 255 });
        Burst(Center(e.box), { 150, 28, 28, 255 }, crit ? 6 : 3, 140);
        Event(crit ? EV_CRIT : EV_HIT, Center(e.box), knockDir, Form(e).body);
        Sfx(crit ? "hit_heavy" : "hit", Center(e.box), crit ? 0.9f : 0.7f);
        if (e.hp > 0 && e.voiceT <= 0) {
            if (e.flying) Sfx("hawk_screech", Center(e.box), 0.7f, 1.25f);
            else if (e.kind == 1) Sfx("goblin", Center(e.box), 0.7f, 1.3f);
            else if (e.kind == 3) Sfx("goblin", Center(e.box), 0.7f, 0.75f);
            else if (e.kind == 2) Sfx("wolf_hurt", Center(e.box), 0.45f, 1.9f);
            else Sfx("wolf_hurt", Center(e.box), 0.6f, 1.1f - 0.12f * e.form);
            e.voiceT = 0.8f;
        }
    }
    if (e.hp <= 0) {
        e.alive = false;
        kills++;
        if (e.flying) { Sfx("hawk_screech", Center(e.box), 1.0f, 0.8f); Sfx("wings", Center(e.box), 0.7f, 0.8f); }
        else if (e.kind == 1) Sfx("goblin", Center(e.box), 0.9f, 0.8f);
        else if (e.kind == 3) Sfx("goblin", Center(e.box), 0.9f, 0.55f);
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

// ---------------------------------------------------------------- projectiles & pickups

void Game::UpdateProjectiles(float dt) {
    UpdateRocks(dt);
    for (auto& a : arrows) {
        a.life -= dt;
        if (a.stuck) { if (a.life <= 0) a.alive = false; continue; }     // stuck in the ground / a cliff
        a.vel.y += ARROW_G * dt;
        a.pos.x += a.vel.x * dt; a.pos.y += a.vel.y * dt;
        if (a.life <= 0) { a.alive = false; continue; }
        if (lvl.IsSolid((int)(a.pos.x / TILE), (int)(a.pos.y / TILE)) || lvl.At((int)(a.pos.x / TILE), (int)(a.pos.y / TILE)) == world::Platform) {
            a.stuck = true; a.life = 6.0f;
            Sfx("arrow_wood", a.pos, 0.6f);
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
            if (o.heal) Sfx("heal", o.pos, 0.5f); else Sfx("orb", o.pos, 0.35f, 0.9f + 0.3f * rng.Float());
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

// ---------------------------------------------------------------- magic

void Game::CastSpell(int sp) {
    Player& p = pl;
    const int rank = p.spellRank[sp];
    const SpellDef& d = SPELLS[sp];
    if (rank <= 0) { if (noManaT <= 0) { Notice(TextFormat("%s not learned yet - find its scroll", d.name), { 200, 200, 200, 255 }); noManaT = 0.6f; } return; }
    if (p.spellCd[sp] > 0 || p.rollT > 0 || p.attackT > 0 || p.drawT > 0) return;
    if (p.mana < d.cost) {
        if (noManaT <= 0) { Text({ Center(p.box).x, p.box.y - 12 }, "No mana", { 110, 170, 255, 255 }); noManaT = 0.6f; }
        return;
    }
    const float mult = p.st.SpellMult() * (1.0f + 0.25f * (rank - 1));
    const Vec pc = Center(p.box), hand = { pc.x + p.facing * 16.0f, p.box.y + 14 };
    const float feetY = p.box.y + p.box.h;

    Enemy* tgt = FindTarget(560);
    if (tgt && sp != SP_FROST && std::fabs(Center(tgt->box).x - pc.x) > 4) p.facing = Center(tgt->box).x < pc.x ? -1 : 1;
    const Vec hand2 = { pc.x + p.facing * 16.0f, p.box.y + 14 };
    const float rp = 1.12f - 0.06f * rank, rv = 0.6f + 0.1f * rank;   // higher ranks sound heavier and louder
    if (sp == SP_FIRE) {
        Sfx("fire_cast", pc, rv, rp);
        const float spd = 420.0f + 20.0f * rank;              // higher ranks fly faster
        Bolt b; b.pos = hand2; b.vel = { p.facing * spd, 0 }; b.dmg = 14.0f * mult; b.rank = rank;
        if (tgt) {                                           // straight at the (predicted) target
            Vec tc = Center(tgt->box);
            float lead = std::sqrt((tc.x - hand2.x) * (tc.x - hand2.x) + (tc.y - hand2.y) * (tc.y - hand2.y)) / spd;
            tc.x += tgt->vel.x * lead * 0.8f; if (tgt->flying) tc.y += tgt->vel.y * lead * 0.8f;
            float dx = tc.x - hand2.x, dy = tc.y - hand2.y, d = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
            b.vel = { dx / d * spd, dy / d * spd };
        }
        bolts.push_back(b);
        Burst(hand, d.col, 5, 80);
    } else if (sp == SP_FROST) {
        Sfx("frost_cast", pc, rv * 0.8f, rp);
        p.novaT = 0.22f;                                      // gather frost overhead, then slam: ReleaseNova()
    } else if (sp == SP_LIGHTNING) {
        const Enemy* first = nullptr; float best = 1e9f;
        if (tgt && Dist(Center(tgt->box), pc) < 320) first = tgt;
        if (!first) for (const auto& e : enemies) {
            Vec c = Center(e.box); float dx = (c.x - pc.x) * p.facing;
            if (!e.alive || dx < -10 || dx > 290 || std::fabs(c.y - pc.y) > 130) continue;
            float dd = Dist(c, pc); if (dd < best) { best = dd; first = &e; }
        }
        if (!first) { if (noManaT <= 0) { Text({ pc.x, p.box.y - 12 }, "No target", d.col); noManaT = 0.6f; } return; }
        // rank: more jumps over longer gaps; rank 3+ forks a second chain at another enemy; rank 5 stuns everything it hits
        std::vector<const Enemy*> used;
        auto Chain = [&](const Enemy* start, int jumps, float dmg) {
            SpellFx f; f.id = ++fxIds; f.kind = SP_LIGHTNING; f.life = 0.22f + 0.04f * rank; f.rank = rank; f.pts.push_back(hand);
            std::vector<const Enemy*> chain{ start };
            used.push_back(start);
            const float reach = 105.0f + 15.0f * rank;
            while ((int)chain.size() <= jumps) {
                const Enemy* nxt = nullptr; float bd = 1e9f;
                for (const auto& e : enemies) {
                    if (!e.alive || std::find(used.begin(), used.end(), &e) != used.end()) continue;
                    float dd = Dist(Center(e.box), Center(chain.back()->box));
                    if (dd < reach && dd < bd) { bd = dd; nxt = &e; }
                }
                if (!nxt) break;
                chain.push_back(nxt); used.push_back(nxt);
            }
            for (const Enemy* ce : chain) {
                Enemy& e = const_cast<Enemy&>(*ce);
                f.pts.push_back(Center(e.box));
                DamageEnemy(e, dmg, false, (float)p.facing * 0.4f);
                if (rank >= 5 && e.alive) { e.stunT = std::max(e.stunT, e.elite ? 0.35f : 0.7f); e.vel.x = 0; }
                Burst(Center(e.box), d.col, 3 + rank / 2, 120 + 15 * rank);
                dmg *= 0.75f + 0.03f * rank;
            }
            fx.push_back(f);
        };
        Chain(first, rank, 13.0f * mult);
        Sfx("zap_small", pc, rv * 0.7f, rp);
        if (rank >= 2) Sfx("zap", Center(first->box), 0.3f + 0.14f * rank, rp);
        if (rank >= 3) {                                      // fork: a second bolt at the nearest enemy the first chain missed
            const Enemy* second = nullptr; float bd = 1e9f;
            for (const auto& e : enemies) {
                if (!e.alive || std::find(used.begin(), used.end(), &e) != used.end()) continue;
                float dd = Dist(Center(e.box), pc);
                if (dd < 300 && dd < bd) { bd = dd; second = &e; }
            }
            if (second) Chain(second, rank / 2, 10.0f * mult);
        }
        hitStop = std::max(hitStop, 0.02f + 0.008f * rank);
        if (rank >= 4) shake = std::max(shake, 0.04f * rank);
    } else if (sp == SP_ROOT) {
        Sfx("roots", pc, rv, rp);
        const float len = 120.0f + 30.0f * rank;
        float x0 = p.facing > 0 ? p.box.x + p.box.w : p.box.x - len, x1 = x0 + len;
        float feetY = p.box.y + p.box.h;
        if (tgt && !tgt->flying && std::fabs(Center(tgt->box).x - pc.x) < 360) {   // erupt under the target
            x0 = Center(tgt->box).x - len * 0.5f; x1 = x0 + len; feetY = tgt->box.y + tgt->box.h;
        }
        const float hold = 1.5f + 0.4f * rank;
        std::vector<Enemy*> caught;
        auto Snare = [&](Enemy& e) {
            e.rootT = hold; e.vel = { 0, 0 };
            if (rank >= 5) { e.bleedT = hold; e.bleedDps = 5.0f * mult; }   // thorns
            DamageEnemy(e, 7.0f * mult, false, 0, true);
            caught.push_back(&e);
        };
        for (auto& e : enemies) {
            if (!e.alive || e.flying || e.box.x + e.box.w < x0 || e.box.x > x1 || std::fabs(e.box.y + e.box.h - feetY) > 70) continue;
            Snare(e);
        }
        SpellFx f; f.id = ++fxIds; f.kind = SP_ROOT; f.a = { x0, feetY }; f.b = { x1, feetY }; f.life = 0.55f + 0.08f * rank; f.rank = rank;
        fx.push_back(f);
        if (rank >= 3) {                                      // the roots spread to enemies standing near the ones caught
            const size_t n0 = caught.size();
            for (size_t i = 0; i < n0; ++i) {
                Vec c0 = Center(caught[i]->box);
                for (auto& e : enemies) {
                    if (!e.alive || e.flying || e.rootT > 0 || Dist(Center(e.box), c0) > 110) continue;
                    Snare(e);
                    Vec ce = Center(e.box);
                    SpellFx g2; g2.id = ++fxIds; g2.kind = SP_ROOT; g2.a = { ce.x - 40, e.box.y + e.box.h }; g2.b = { ce.x + 40, e.box.y + e.box.h };
                    g2.life = f.life; g2.rank = std::max(1, rank - 2); fx.push_back(g2);
                }
            }
        }
        Burst({ (x0 + x1) / 2, feetY }, { 110, 85, 50, 255 }, 8 + 5 * rank, 110 + 20 * rank);
    }
    p.mana -= d.cost;
    p.spellCd[sp] = d.cooldown;
    p.castT = sp == SP_FROST ? 0.5f : 0.3f; p.castSpell = sp;
    statCasts[sp]++;
}

void Game::ReleaseNova() {
    Player& p = pl;
    const int rank = std::max(1, p.spellRank[SP_FROST]);
    const float mult = p.st.SpellMult() * (1.0f + 0.25f * (rank - 1));
    const Vec pc = Center(p.box);
    const float r = 80.0f + 16.0f * rank;                   // 96 .. 160 px
    for (auto& e : enemies) {
        if (!e.alive || Dist(Center(e.box), pc) > r + e.box.w / 2) continue;
        DamageEnemy(e, 8.0f * mult, false, Center(e.box).x < pc.x ? -0.3f : 0.3f);
        if (!e.alive) continue;
        float fr = (1.1f + 0.25f * rank) * (e.elite || e.form == 2 ? 0.6f : 1.0f);
        e.freezeT = fr; e.slowT = fr + 2.5f; e.vel = { 0, 0 };
    }
    const Vec feet = { pc.x, p.box.y + p.box.h };
    SpellFx f; f.id = ++fxIds; f.kind = SP_FROST; f.a = feet; f.b = { r, 0 }; f.life = 0.4f + 0.04f * rank; f.rank = rank;
    Sfx(rank >= 4 ? "nova_big" : "nova", feet, 0.6f + 0.1f * rank, 1.1f - 0.05f * rank);
    Sfx("shatter", feet, 0.3f + 0.08f * rank);
    fx.push_back(f);
    if (rank >= 3) {                                          // evolution: the ground stays frozen and slows anything crossing it
        SpellFx ice; ice.id = ++fxIds; ice.kind = FX_ICEFIELD; ice.a = feet; ice.b = { r * 0.9f, 0 }; ice.life = 3.0f + 0.6f * (rank - 3); ice.rank = rank;
        fx.push_back(ice);
    }
    if (rank >= 5) {                                          // evolution: a second, wider frost wave rolls out a moment later
        SpellFx w; w.id = ++fxIds; w.kind = FX_NOVA2; w.a = feet; w.b = { r * 1.45f, 8.0f * mult * 0.6f }; w.life = 0.42f; w.rank = rank;
        fx.push_back(w);
    }
    shake = std::max(shake, 0.06f + 0.035f * rank);
    hitStop = std::max(hitStop, 0.02f + 0.01f * rank);
}

void Game::DropScroll(Vec at, int force, bool allowUpgrade) {
    int pick = -1; bool upgrade = false;
    if (force >= 0 && pl.spellRank[force] == 0) pick = force;
    if (pick < 0) {
        std::vector<int> unknown, upgradable;
        for (int i = 0; i < NSPELL; ++i) (pl.spellRank[i] == 0 ? unknown : upgradable).push_back(i);
        for (const auto& s2 : scrolls)                     // don't drop a second copy of one already lying around
            unknown.erase(std::remove(unknown.begin(), unknown.end(), s2.spell), unknown.end());
        upgradable.erase(std::remove_if(upgradable.begin(), upgradable.end(), [&](int i) {
            return !allowUpgrade || pl.spellRank[i] >= SPELL_MAX_RANK || pl.level < SpellRankLevel(pl.spellRank[i] + 1); }), upgradable.end());
        if (!unknown.empty()) pick = unknown[rng.Int(0, (int)unknown.size() - 1)];
        else if (!upgradable.empty()) { pick = upgradable[rng.Int(0, (int)upgradable.size() - 1)]; upgrade = true; }
    }
    if (pick < 0) return;
    Scroll sc; sc.pos = at; sc.vel = { rng.Float(-60, 60), -260 }; sc.spell = pick; sc.upgrade = upgrade;
    scrolls.push_back(sc);
}

void Game::UpdateSpells(float dt) {
    std::vector<Bolt> spawned;
    auto Explode = [&](Bolt& b, Enemy* direct) {
        b.alive = false;
        const float radius = b.shard ? 28.0f : 36.0f + 12.0f * b.rank, burn = b.shard ? 1.0f : 1.6f + 0.4f * b.rank;
        for (auto& e : enemies) {
            if (!e.alive) continue;
            bool isDirect = &e == direct;
            if (!isDirect && Dist(Center(e.box), b.pos) > radius + e.box.w / 2) continue;
            DamageEnemy(e, b.dmg * (isDirect ? 1.0f : 0.5f), false, b.vel.x < 0 ? -0.6f : 0.6f);
            if (!e.alive) continue;
            e.burnT = isDirect ? burn : burn * 0.5f; e.burnDps = b.dmg * 0.25f; e.burnTick = 0.5f;
        }
        SpellFx f; f.id = ++fxIds; f.kind = FX_EXPLODE; f.a = b.pos; f.life = 0.3f + 0.03f * b.rank; f.rank = b.shard ? 0 : b.rank; fx.push_back(f);
        if (b.shard) Sfx("explode", b.pos, 0.3f, 1.4f);
        else { Sfx(b.rank >= 4 ? "explode_big" : "explode", b.pos, 0.55f + 0.09f * b.rank, 1.15f - 0.06f * b.rank); }
        Burst(b.pos, SPELLS[SP_FIRE].col, b.shard ? 5 : 6 + 4 * b.rank, 140 + 25 * b.rank);
        Burst(b.pos, { 255, 230, 120, 255 }, b.shard ? 2 : 3 + 2 * b.rank, 120);
        shake = std::max(shake, b.shard ? 0.02f : 0.02f + 0.025f * b.rank);
        if (!b.shard && b.rank >= 3) {                       // evolution: the bolt bursts into burning embers that arc out
            const int n = b.rank >= 5 ? 5 : 3;
            for (int i = 0; i < n; ++i) {
                float a = -PI / 2 + (i - (n - 1) / 2.0f) * 0.55f;
                Bolt s; s.shard = true; s.rank = b.rank; s.dmg = b.dmg * 0.3f; s.life = 0.9f;
                s.pos = { b.pos.x - b.vel.x * 0.01f, b.pos.y - 6 }; s.vel = { std::cos(a) * 230.0f, std::sin(a) * 260.0f };
                spawned.push_back(s);
            }
        }
        if (!b.shard && b.rank >= 5) {                       // evolution: the ground where it lands keeps burning
            int col = (int)(b.pos.x / TILE);
            float gy = lvl.GroundYNear(col);
            if (gy - b.pos.y < 3 * TILE) {
                SpellFx fl; fl.id = ++fxIds; fl.kind = FX_FIREFIELD; fl.a = { b.pos.x, gy }; fl.b = { 60.0f, b.dmg * 0.35f }; fl.life = 3.5f; fl.rank = b.rank;
                fx.push_back(fl);
            }
        }
    };
    for (auto& b : bolts) {
        b.life -= dt;
        if (b.shard) b.vel.y += 700.0f * dt;                 // split embers arc down
        b.pos.x += b.vel.x * dt; b.pos.y += b.vel.y * dt;
        if (rng.Chance(b.shard ? 0.3f : 0.3f + 0.1f * b.rank)) {   // ember trail
            Particle q; q.pos = { b.pos.x + rng.Float(-4, 4), b.pos.y + rng.Float(-4, 4) };
            q.vel = { -b.vel.x * 0.1f + rng.Float(-30, 30), rng.Float(-70, -20) }; q.maxLife = q.life = rng.Float(0.15f, 0.35f); q.size = 1.5f;
            q.col = rng.Chance(0.5f) ? Color{ 255, 120, 30, 255 } : Color{ 255, 210, 80, 255 }; parts.push_back(q);
        }
        if (b.life <= 0) { Explode(b, nullptr); continue; }
        int tx = (int)(b.pos.x / TILE), ty = (int)(b.pos.y / TILE);
        if (lvl.IsSolid(tx, ty)) { Explode(b, nullptr); continue; }
        for (auto& e : enemies)
            if (e.alive && b.pos.x >= e.box.x - 4 && b.pos.x <= e.box.x + e.box.w + 4 && b.pos.y >= e.box.y - 6 && b.pos.y <= e.box.y + e.box.h + 4) { Explode(b, &e); break; }
    }
    bolts.erase(std::remove_if(bolts.begin(), bolts.end(), [](const Bolt& b) { return !b.alive; }), bolts.end());
    for (const auto& s : spawned) bolts.push_back(s);

    const Vec pc = Center(pl.box);
    for (auto& sc : scrolls) {
        sc.age += dt;
        float dd = Dist(sc.pos, pc);
        if (sc.age > 0.7f && dd < 170) {                        // drifts to the player, so it can't be missed
            float k = std::min(1.0f, 7 * dt);
            sc.vel.x += ((pc.x - sc.pos.x) / std::max(dd, 1.0f) * 420 - sc.vel.x) * k;
            sc.vel.y += ((pc.y - sc.pos.y) / std::max(dd, 1.0f) * 420 - sc.vel.y) * k;
        } else {
            int tx = (int)(sc.pos.x / TILE), ty = (int)((sc.pos.y + 10 + sc.vel.y * dt) / TILE);
            if (lvl.At(tx, ty) != world::Empty && sc.vel.y > 0) sc.vel = {};
            else sc.vel.y = std::min(sc.vel.y + 700 * dt, 500.0f);
            if (sc.vel.y == 0) sc.vel.x = 0;
        }
        sc.pos.x += sc.vel.x * dt; sc.pos.y += sc.vel.y * dt;
        if (sc.pos.y > lvl.PixelH() + 32) { sc.pos = { pl.lastSafe.x + pl.box.w / 2, pl.lastSafe.y - 60 }; sc.vel = {}; }   // fell into a pit: bring it back
        if (sc.age > 0.4f && Dist(sc.pos, pc) < 26) {
            sc.alive = false;
            const SpellDef& d = SPELLS[sc.spell];
            int& r = pl.spellRank[sc.spell];
            SfxUi("learn", 0.8f);
            if (r == 0) { r = 1; Notice(TextFormat("Learned %s  -  press %d", d.name, sc.spell + 1), d.col); }
            else { r = std::min(SPELL_MAX_RANK, r + 1); Notice(TextFormat("%s rank %d", d.name, r), d.col); }
            pl.mana = pl.st.MaxMana();
            Burst(pc, d.col, 30, 220);
        }
    }
    scrolls.erase(std::remove_if(scrolls.begin(), scrolls.end(), [](const Scroll& s2) { return !s2.alive; }), scrolls.end());

    std::vector<SpellFx> addFx;                               // spawned while iterating
    for (auto& f : fx) {
        f.t += dt;
        if (f.kind == FX_FIREFIELD) {                         // burning ground: sets anything standing in it alight
            for (auto& e : enemies)
                if (e.alive && !e.flying && std::fabs(Center(e.box).x - f.a.x) < f.b.x && std::fabs(e.box.y + e.box.h - f.a.y) < 24 && e.burnT < 0.6f) {
                    e.burnT = 1.2f; e.burnDps = std::max(e.burnDps, f.b.y); e.burnTick = std::min(e.burnTick, 0.25f);
                }
        } else if (f.kind == FX_ICEFIELD) {                   // frozen ground: slows
            for (auto& e : enemies)
                if (e.alive && !e.flying && std::fabs(Center(e.box).x - f.a.x) < f.b.x && std::fabs(e.box.y + e.box.h - f.a.y) < 30) e.slowT = std::max(e.slowT, 0.5f);
        } else if (f.kind == FX_NOVA2 && !f.done && f.t >= 0.35f) {   // the second frost wave
            f.done = true;
            for (auto& e : enemies) {
                if (!e.alive || Dist(Center(e.box), f.a) > f.b.x + e.box.w / 2) continue;
                DamageEnemy(e, f.b.y, false, Center(e.box).x < f.a.x ? -0.3f : 0.3f);
                if (!e.alive) continue;
                e.freezeT = std::max(e.freezeT, 0.8f); e.slowT = std::max(e.slowT, 2.5f); e.vel = { 0, 0 };
            }
            SpellFx w; w.id = ++fxIds; w.kind = SP_FROST; w.a = f.a; w.b = { f.b.x, 0 }; w.life = 0.55f; w.rank = 6;   // rank 6 = the wide second wave (visuals)
            addFx.push_back(w);
            Sfx("nova_big", f.a, 0.9f, 0.85f);
            shake = std::max(shake, 0.2f);
        }
    }
    for (auto& w : addFx) fx.push_back(w);
    fx.erase(std::remove_if(fx.begin(), fx.end(), [](const SpellFx& f) { return f.t >= f.life; }), fx.end());
}

// ---------------------------------------------------------------- climbing trees

void Game::UpdateClimbs(float dt) {
    const int footRow = (int)((pl.box.y + pl.box.h + 1) / TILE);
    for (size_t i = 0; i < lvl.crumbles.size(); ++i) {
        const world::Crumble& c = lvl.crumbles[i];
        auto Set = [&](uint8_t t) { for (int x = c.x0; x <= c.x1; ++x) lvl.tiles[(size_t)c.row * lvl.w + x] = t; };
        if (crumbleGone[i] > 0) {
            crumbleGone[i] -= dt;
            if (crumbleGone[i] <= 0) {                           // grows back, but never inside the player
                Box zone{ c.x0 * (float)TILE, c.row * (float)TILE, (c.x1 - c.x0 + 1) * (float)TILE, (float)TILE };
                if (Overlap(zone, pl.box)) crumbleGone[i] = 0.2f; else Set(world::Platform);
            }
            continue;
        }
        bool on = pl.onGround && footRow == c.row && pl.box.x + pl.box.w > c.x0 * TILE && pl.box.x < (c.x1 + 1) * TILE;
        if (on) {
            if (crumbleT[i] == 0) Burst({ (c.x0 + c.x1 + 1) * 0.5f * TILE, c.row * (float)TILE }, { 120, 92, 60, 255 }, 5, 50);
            crumbleT[i] += dt;
        } else crumbleT[i] = std::max(0.0f, crumbleT[i] - dt * 0.4f);
        if (crumbleT[i] > 0.55f) {                              // snap!
            Set(world::Empty);
            crumbleT[i] = 0; crumbleGone[i] = 4.0f;
            Sfx("crumble", { (c.x0 + c.x1 + 1) * 0.5f * TILE, c.row * (float)TILE }, 1.0f);
            for (int x = c.x0; x <= c.x1; ++x) Event(EV_BREAK, { (x + 0.5f) * TILE, c.row * (float)TILE + 4 });
            Text({ (c.x0 + c.x1 + 1) * 0.5f * TILE, c.row * (float)TILE - 10 }, "crack!", { 220, 190, 140, 255 });
            shake = std::max(shake, 0.08f);
        }
    }
    const Vec pc = Center(pl.box);
    for (size_t i = 0; i < lvl.climbs.size(); ++i) {           // treetop treasure
        if (cacheOpen[i]) continue;
        Vec cp = lvl.climbs[i].cache;
        if (std::fabs(pc.x - cp.x) > 30 || std::fabs(pl.box.y + pl.box.h - cp.y) > 24) continue;
        cacheOpen[i] = true;
        SfxUi("coins", 0.9f); SfxUi("learn", 0.5f, 1.2f);
        int xp = 60 + 45 * depth;
        for (int k = 0; k < 5; ++k) { Orb o; o.pos = { cp.x, cp.y - 16 }; o.vel = { rng.Float(-140, 140), rng.Float(-320, -160) }; o.xp = xp / 5; orbs.push_back(o); }
        Orb h; h.pos = { cp.x, cp.y - 16 }; h.vel = { 0, -260 }; h.heal = true; orbs.push_back(h);
        DropScroll({ cp.x, cp.y - 20 }, -1, true);
        pl.attrPoints += 1;
        pl.mana = pl.st.MaxMana();
        Notice("Treetop treasure!  Golden acorn: +1 attribute point", { 255, 215, 90, 255 });
        Burst({ cp.x, cp.y - 10 }, { 255, 215, 90, 255 }, 40, 260);
    }
}

// ---------------------------------------------------------------- rendering

void Game::DrawHud() {
    float maxHp = pl.st.MaxHp();
    DrawRectangle(8, 8, 124, 12, { 0, 0, 0, 160 });
    DrawRectangle(10, 10, (int)(120 * std::max(0.0f, pl.hp) / maxHp), 8, { 200, 50, 60, 255 });
    DrawText(TextFormat("%d/%d", (int)std::ceil(std::max(0.0f, pl.hp)), (int)maxHp), 14, 9, 10, WHITE);
    DrawRectangle(8, 22, 124, 6, { 0, 0, 0, 160 });
    bool exh = pl.exhaustT > 0 && std::fmod(time, 0.25f) < 0.13f;
    DrawRectangle(10, 23, (int)(120 * pl.stamina / pl.st.MaxStamina()), 4, exh ? Color{ 230, 70, 60, 255 } : pl.sprinting ? Color{ 160, 240, 140, 255 } : Color{ 90, 200, 110, 255 });
    DrawRectangle(8, 29, 124, 7, { 0, 0, 0, 160 });
    DrawRectangle(10, 30, (int)(120 * pl.mana / pl.st.MaxMana()), 5, { 70, 130, 255, 255 });
    DrawText(TextFormat("Lv %d", pl.level), 138, 9, 10, { 255, 230, 140, 255 });

    // spell bar: keys 1-4
    const int SZ = 24, GAP = 4, bx0 = 8, by = 40;
    for (int slotK = 0; slotK < NSPELL; ++slotK) {
        const int i = pl.slot[slotK];
        const SpellDef& d = SPELLS[i];
        int x = bx0 + slotK * (SZ + GAP), cx = x + SZ / 2, cy = by + SZ / 2;
        bool known = pl.spellRank[i] > 0, ready = known && pl.spellCd[i] <= 0 && pl.mana >= d.cost;
        DrawRectangle(x, by, SZ, SZ, { 10, 10, 16, 190 });
        Color c = known ? d.col : Color{ 80, 80, 90, 255 };
        if (known && !ready) c = { (unsigned char)(c.r / 2), (unsigned char)(c.g / 2), (unsigned char)(c.b / 2), 255 };
        DrawSpellIcon(i, (float)cx, (float)cy, c, known);
        if (known && pl.spellCd[i] > 0) {
            float k = pl.spellCd[i] / d.cooldown;
            DrawRectangle(x, by + (int)(SZ * (1 - k)), SZ, (int)(SZ * k) + 1, { 0, 0, 0, 140 });
        }
        if (!known) DrawText("?", cx - 3, cy - 5, 10, { 150, 150, 160, 255 });
        DrawRectangleLines(x, by, SZ, SZ, ready ? d.col : Color{ 90, 90, 100, 255 });
        DrawText(TextFormat("%d", slotK + 1), x + 2, by + 1, 10, WHITE);
        if (known) {
            for (int k = 0; k < pl.spellRank[i]; ++k) DrawRectangle(x + 3 + k * 4, by + SZ - 4, 3, 2, d.col);
            DrawText(TextFormat("%d", (int)d.cost), x + SZ - MeasureText(TextFormat("%d", (int)d.cost), 10) - 2, by + 1, 10, { 140, 180, 255, 255 });
        }
    }
    if (msgT > 0) {
        // place the notice where it hides the least: score the top / middle / bottom bands against the hero and enemies
        // (flying ones weigh more: the hawk fight happens up high), keep the current band unless another is clearly better
        const int fs = 16, w = MeasureText(msg.c_str(), fs);
        const float k = 1.33f;                                   // world px -> HUD px at the gameplay plane (camera fov / distance)
        auto ToHud = [&](float wx, float wy) { return Vector2{ VW / 2.0f + (wx - cam.x) * k, VH / 2.0f + (wy - cam.y + 29) * k }; };
        auto Cost = [&](float y) {
            Rectangle band = { VW / 2.0f - w / 2.0f - 30, y - 18, (float)w + 60, 58 };
            auto Hit = [&](const Box& b, float wgt) {
                Vector2 a = ToHud(b.x, b.y), c = ToHud(b.x + b.w, b.y + b.h);
                Rectangle r = { a.x - 10, a.y - 10, c.x - a.x + 20, c.y - a.y + 20 };
                if (!CheckCollisionRecs(band, r)) return 0.0f;
                Rectangle o = GetCollisionRec(band, r);
                return o.width * o.height * wgt;
            };
            float cst = Hit(pl.box, 3.0f);
            for (const auto& e : enemies) if (e.alive) cst += Hit(e.box, e.flying ? 4.0f : 1.5f);
            if (banner > 0 && y < 120) cst += 1e6f;                // the depth title owns the top while it shows
            return cst;
        };
        const float bands[3] = { 86.0f, 132.0f, (float)VH - 66 };
        int cur = 1; float best = 1e30f, curCost = 0;
        for (int i = 0; i < 3; ++i) { float c = Cost(bands[i]); if (std::fabs(bands[i] - msgTargetY) < 1) curCost = c; if (c < best) { best = c; cur = i; } }
        if (msgTargetY < 0 || best < curCost * 0.6f - 50) msgTargetY = bands[cur];
        msgY += (msgTargetY - msgY) * std::min(1.0f, GetFrameTime() * 10);
        const float fade = std::min(1.0f, msgT);
        Color c = msgCol; c.a = (unsigned char)(255 * fade);
        DrawRectangle(VW / 2 - w / 2 - 8, (int)msgY - 3, w + 16, fs + 7, { 0, 0, 0, (unsigned char)(110 * fade) });
        DrawText(msg.c_str(), VW / 2 - w / 2, (int)msgY, fs, c);
    } else msgTargetY = -1;
    if (NearCampfire() || NearRemains()) {                       // campfire / remains prompt
        const char* t = NearRemains() ? "[F]  Search the remains" : "[F]  Rest & save";
        float a = 0.75f + 0.25f * std::sin(time * 4);
        DrawText(t, VW / 2 - MeasureText(t, 10) / 2, VH - 34, 10, { 255, 210, 140, (unsigned char)(255 * a) });
    }

    const char* right = TextFormat("Depth %d   Threat %.1f   Kills %d", depth, threat, kills);
    DrawRectangle(VW - MeasureText(right, 10) - 14, 6, MeasureText(right, 10) + 10, 15, { 0, 0, 0, 120 });
    DrawText(right, VW - MeasureText(right, 10) - 8, 9, 10, WHITE);
    const char* fps = TextFormat("%d FPS", GetFPS());                          // small debug counter
    DrawText(fps, VW - MeasureText(fps, 10) - 8, 24, 10, { 160, 255, 160, 170 });

    int need = rpg::XpToNext(pl.level);
    DrawRectangle(0, VH - 5, VW, 5, { 0, 0, 0, 170 });
    DrawRectangle(0, VH - 4, (int)(VW * (float)pl.xp / need), 3, { 170, 110, 255, 255 });
    DrawText(TextFormat("XP %d / %d", pl.xp, need), 8, VH - 16, 10, { 210, 190, 255, 255 });

    if (pl.attrPoints > 0 && std::fmod(time, 1.0f) < 0.7f) {
        const char* t = TextFormat("+%d attribute points  [C]", pl.attrPoints);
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
    const Color gold = { 214, 176, 104, 255 }, goldDim = { 120, 96, 60, 255 }, ink = { 18, 16, 24, 246 }, text = { 226, 222, 210, 255 }, mute = { 150, 146, 150, 255 };
    const float pulse = 0.5f + 0.5f * std::sin(time * 5);
    DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 150 });
    // ---- ornate frame
    Rectangle P = { (float)CP_X, (float)CP_Y, (float)CP_W, (float)CP_H };
    DrawRectangleRec(P, ink);
    DrawRectangleGradientV(CP_X, CP_Y, CP_W, 44, { 70, 52, 30, 110 }, { 0, 0, 0, 0 });
    DrawRectangleLinesEx(P, 1.5f, gold);
    DrawRectangleLinesEx({ P.x + 4, P.y + 4, P.width - 8, P.height - 8 }, 1, goldDim);
    for (int k = 0; k < 4; ++k) {                                 // corner gems
        Vector2 c = { P.x + (k % 2 ? P.width : 0), P.y + (k / 2 ? P.height : 0) };
        DrawPoly(c, 4, 6, 0, gold); DrawPoly(c, 4, 3, 0, { 170, 40, 40, 255 });
    }
    auto Section = [&](const char* t, float x, float y, float w) {
        DrawText(t, (int)x, (int)y, 10, gold);
        float tx = x + MeasureText(t, 10) + 6;
        DrawLineEx({ tx, y + 5 }, { x + w, y + 5 }, 1, goldDim);
    };
    // ---- header
    DrawText("CHARACTER", CP_X + 14, CP_Y + 10, 20, { 255, 228, 160, 255 });
    DrawLineEx({ (float)CP_X + 10, (float)CP_Y + 34 }, { (float)CP_X + CP_W - 10, (float)CP_Y + 34 }, 1, goldDim);
    DrawPoly({ CP_X + CP_W / 2.0f, (float)CP_Y + 34 }, 4, 3.5f, 0, gold);
    {
        float x = (float)CP_X + CP_W - 14;
        auto Badge = [&](const char* t, int n, Color c, bool glow) {
            const char* s2 = TextFormat("%d %s", n, t);
            float w = (float)MeasureText(s2, 10) + 14;
            x -= w;
            Color bg = glow ? Color{ (unsigned char)(70 + 40 * pulse), (unsigned char)(54 + 30 * pulse), 20, 255 } : Color{ 36, 34, 42, 255 };
            DrawRectangleRounded({ x, (float)CP_Y + 10, w, 16 }, 0.5f, 6, bg);
            DrawRectangleRoundedLinesEx({ x, (float)CP_Y + 10, w, 16 }, 0.5f, 6, 1, glow ? c : Color{ 80, 78, 90, 255 });
            DrawText(s2, (int)x + 7, CP_Y + 13, 10, glow ? c : mute);
            x -= 6;
        };
        Badge(pl.skillPoints == 1 ? "SKILL POINT" : "SKILL POINTS", pl.skillPoints, { 140, 200, 255, 255 }, pl.skillPoints > 0);
        Badge(pl.attrPoints == 1 ? "ATTRIBUTE POINT" : "ATTRIBUTE POINTS", pl.attrPoints, { 255, 220, 110, 255 }, pl.attrPoints > 0);
    }
    const rpg::Stats& st = pl.st;
    // ---- hero card (left column)
    const float LX = CP_X + 12, LW = 168;
    {
        Vector2 b = { LX + 18, (float)CP_Y + 58 };                // level badge
        DrawCircleV(b, 17, gold); DrawCircleV(b, 15, { 40, 32, 24, 255 }); DrawCircleLinesV(b, 12.5f, goldDim);
        const char* lv = TextFormat("%d", pl.level);
        DrawText(lv, (int)(b.x - MeasureText(lv, 20) / 2.0f), (int)b.y - 9, 20, { 255, 230, 150, 255 });
        DrawText("LEVEL", (int)LX + 42, CP_Y + 44, 10, gold);
        int need = rpg::XpToNext(pl.level);
        DrawRectangle((int)LX + 42, CP_Y + 57, 120, 6, { 30, 26, 40, 255 });
        DrawRectangleGradientH((int)LX + 42, CP_Y + 57, (int)(120.0f * pl.xp / need), 6, { 120, 70, 220, 255 }, { 200, 150, 255, 255 });
        DrawRectangleLines((int)LX + 42, CP_Y + 57, 120, 6, { 80, 70, 110, 255 });
        DrawText(TextFormat("%d / %d XP", pl.xp, need), (int)LX + 42, CP_Y + 66, 10, mute);
    }
    auto Bar = [&](float y, const char* name, float v, float mx, Color c0, Color c1) {
        DrawText(name, (int)LX, (int)y, 10, text);
        const char* val = TextFormat("%d / %d", (int)std::ceil(std::max(0.0f, v)), (int)mx);
        DrawText(val, (int)(LX + LW - MeasureText(val, 10)), (int)y, 10, mute);
        DrawRectangle((int)LX, (int)y + 12, (int)LW, 5, { 30, 26, 36, 255 });
        DrawRectangleGradientH((int)LX, (int)y + 12, (int)(LW * std::clamp(v / mx, 0.0f, 1.0f)), 5, c0, c1);
    };
    Bar(CP_Y + 86.0f, "Health", pl.hp, st.MaxHp(), { 170, 30, 40, 255 }, { 240, 80, 80, 255 });
    Bar(CP_Y + 108.0f, "Mana", pl.mana, st.MaxMana(), { 40, 80, 200, 255 }, { 100, 170, 255, 255 });
    Bar(CP_Y + 130.0f, "Stamina", pl.stamina, st.MaxStamina(), { 40, 140, 70, 255 }, { 120, 220, 120, 255 });
    Section("COMBAT", LX, CP_Y + 156.0f, LW);
    struct Line { const char* k; std::string v; };
    const Line combat[6] = {
        { "Sword hit", TextFormat("%d  (3rd hit %d)", (int)std::lround(12 * st.MeleeMult()), (int)std::lround(18 * st.MeleeMult())) },
        { "Arrow", TextFormat("%d  (full draw %d)", (int)std::lround(9 * st.RangedMult()), (int)std::lround(22.5f * st.RangedMult())) },
        { "Spell power", TextFormat("x%.2f", st.SpellMult()) },
        { "Crit chance", TextFormat("%.1f%%  (x1.75)", st.CritChance() * 100) },
        { "Run speed", TextFormat("%d", (int)st.MoveSpeed()) },
        { "Roll cooldown", TextFormat("%.2f s", st.RollCooldown()) },
    };
    for (int i = 0; i < 6; ++i) {
        float y = CP_Y + 170.0f + i * 13;
        DrawText(combat[i].k, (int)LX, (int)y, 10, mute);
        DrawText(combat[i].v.c_str(), (int)(LX + LW - MeasureText(combat[i].v.c_str(), 10)), (int)y, 10, text);
    }
    Section("JOURNEY", LX, CP_Y + 254.0f, LW);
    const char* jv[3] = { TextFormat("%d", depth), TextFormat("%d", kills), BiomeName(depth) };
    const char* jk[3] = { "Depth", "Kills", "Region" };
    for (int i = 0; i < 3; ++i) {
        std::string v = jv[i];
        DrawText(jk[i], (int)LX, CP_Y + 268 + i * 13, 10, mute);
        DrawText(v.c_str(), (int)(LX + LW - MeasureText(v.c_str(), 10)), CP_Y + 268 + i * 13, 10, text);
    }
    DrawLineEx({ LX + LW + 10, (float)CP_Y + 42 }, { LX + LW + 10, (float)CP_Y + CP_H - 26 }, 1, { 60, 52, 44, 255 });
    // ---- attribute cards
    struct Attr { const char* name; int val; std::string now, plus; Color col; };
    const Attr at[5] = {
        { "STRENGTH",  st.str,  TextFormat("Sword damage x%.2f", st.MeleeMult()), "+2% sword damage", { 235, 110, 90, 255 } },
        { "DEXTERITY", st.dex,  TextFormat("Bow x%.2f   Crit %.1f%%", st.RangedMult(), st.CritChance() * 100), "+2% bow  +0.5% crit", { 120, 220, 120, 255 } },
        { "INTELLECT", st.intl, TextFormat("Mana %d  Regen %.2f/s  Spells x%.2f", (int)st.MaxMana(), st.ManaRegen(), st.SpellMult()), "+3 mana  +0.25/s  +3% spells", { 120, 170, 255, 255 } },
        { "VITALITY",  st.vit,  TextFormat("Max HP %d   Regen %.1f/s", (int)st.MaxHp(), st.HpRegen()), "+10 max HP  +0.2 HP/s", { 255, 140, 160, 255 } },
        { "AGILITY",   st.agi,  TextFormat("Speed %d   Stamina %d   Regen %.1f/s", (int)st.MoveSpeed(), (int)st.MaxStamina(), st.StaminaRegen()), "+1% speed  +2 stamina  +0.6/s", { 255, 205, 100, 255 } },
    };
    const bool canA = pl.attrPoints > 0;
    for (int i = 0; i < 5; ++i) {
        Rectangle r = AttrRect(i);
        bool hov = panelHover == i;
        Color c = at[i].col;
        DrawRectangleRec(r, { 30, 28, 38, 255 });
        DrawRectangleGradientH((int)r.x, (int)r.y, (int)(r.width * 0.6f), (int)r.height, { c.r, c.g, c.b, (unsigned char)(hov ? 46 : 26) }, { c.r, c.g, c.b, 0 });
        DrawRectangle((int)r.x, (int)r.y, 3, (int)r.height, c);
        if (hov || panelFlash[i] > 0) DrawRectangleLinesEx(r, 1, { c.r, c.g, c.b, (unsigned char)(hov ? 200 : 255) });
        if (panelFlash[i] > 0) DrawRectangleRec(r, { 255, 255, 255, (unsigned char)(160 * panelFlash[i] / 0.35f) });
        KeyCap(r.x + 8, r.y + 4, TextFormat("%d", i + 1), canA);
        DrawAttrIcon(i, r.x + 14, r.y + 26, c);
        DrawText(at[i].name, (int)r.x + 28, (int)r.y + 4, 10, c);
        DrawText(TextFormat("%d", at[i].val), (int)r.x + 28, (int)r.y + 16, 20, text);
        DrawRectangle((int)r.x + 52, (int)r.y + 29, 40, 3, { 20, 18, 26, 255 });
        DrawRectangle((int)r.x + 52, (int)r.y + 29, (int)(40 * std::min(1.0f, at[i].val / 30.0f)), 3, c);
        DrawText(at[i].now.c_str(), (int)r.x + 112, (int)r.y + 7, 10, text);
        DrawText(TextFormat("next:  %s", at[i].plus.c_str()), (int)r.x + 112, (int)r.y + 22, 10, canA ? Color{ 130, 235, 140, 255 } : Color{ 100, 130, 105, 255 });
        if (canA) {                                               // pulsing "+" to spend
            Vector2 pc = { r.x + r.width - 13, r.y + r.height / 2 };
            DrawCircleV(pc, 7 + (hov ? 1.5f : pulse), { 60, 150, 70, (unsigned char)(hov ? 255 : 200) });
            DrawRectangle((int)pc.x - 4, (int)pc.y - 1, 8, 2, WHITE); DrawRectangle((int)pc.x - 1, (int)pc.y - 4, 2, 8, WHITE);
        }
    }
    // ---- spell cards
    Section("SPELLS", (float)CP_AX, CP_Y + 250.0f, (float)CP_AW);
    const char* shortName[NSPELL] = { "Firebolt", "Frost Nova", "Lightning", "Root Snare" };
    const bool canS = pl.skillPoints > 0;
    for (int k = 0; k < NSPELL; ++k) {
        const int i = pl.slot[k];                                  // card k shows the spell on key k+1
        Rectangle r = SpellRect(k);
        if (panelDrag == k) { Vector2 mm = VMouse(); r.x += mm.x - panelDragFrom.x; r.y += mm.y - panelDragFrom.y; }   // dragged card follows the mouse
        const SpellDef& d = SPELLS[i];
        const int nextLv = pl.spellRank[i] < SPELL_MAX_RANK ? SpellRankLevel(pl.spellRank[i] + 1) : 0;
        bool known = pl.spellRank[i] > 0, hov = panelHover == 5 + k, capped = known && pl.spellRank[i] < SPELL_MAX_RANK && pl.level < nextLv;
        bool up = known && canS && pl.spellRank[i] < SPELL_MAX_RANK && !capped;
        if (panelDrag >= 0 && panelDrag != k && hov) DrawRectangleLinesEx({ r.x - 3, r.y - 3, r.width + 6, r.height + 6 }, 2, { 255, 220, 120, 255 });   // drop target
        DrawRectangleRec(r, known ? Color{ 32, 30, 40, 255 } : Color{ 24, 22, 28, 255 });
        if (known) DrawRectangleGradientV((int)r.x, (int)r.y, (int)r.width, (int)r.height, { d.col.r, d.col.g, d.col.b, (unsigned char)(hov ? 50 : 28) }, { 0, 0, 0, 0 });
        DrawRectangleLinesEx(r, 1, known ? (hov ? d.col : Color{ (unsigned char)(d.col.r / 2), (unsigned char)(d.col.g / 2), (unsigned char)(d.col.b / 2), 255 }) : Color{ 60, 58, 66, 255 });
        if (panelFlash[5 + k] > 0) DrawRectangleRec(r, { 255, 255, 255, (unsigned char)(160 * panelFlash[5 + k] / 0.35f) });
        KeyCap(r.x + 3, r.y + 3, TextFormat("%d", k + 1), true);       // the key that casts it
        if (known) {
            DrawSpellIcon(i, r.x + 12, r.y + 26, d.col, true);
            DrawText(shortName[i], (int)r.x + 25, (int)r.y + 4, 10, d.col);
            for (int k = 0; k < SPELL_MAX_RANK; ++k)
                DrawRectangle((int)r.x + 25 + k * 7, (int)r.y + 17, 5, 4, k < pl.spellRank[i] ? d.col : Color{ 60, 58, 66, 255 });
            if (capped && canS) DrawText(TextFormat("next: Lv %d", nextLv), (int)r.x + 25, (int)r.y + 25, 10, { 200, 140, 120, 255 });
            else DrawText(TextFormat("%d mana", (int)d.cost), (int)r.x + 25, (int)r.y + 25, 10, { 140, 180, 255, 255 });
            if (up) { Vector2 pc = { r.x + r.width - 8, r.y + 8 }; DrawCircleV(pc, 5 + pulse, { 60, 110, 170, 230 }); DrawRectangle((int)pc.x - 3, (int)pc.y - 1, 6, 2, WHITE); DrawRectangle((int)pc.x - 1, (int)pc.y - 3, 2, 6, WHITE); }
        } else {                                                  // locked: padlock + hint
            float lx = r.x + 12, ly = r.y + 26;
            DrawRing({ lx, ly - 3 }, 3, 4.5f, 180, 360, 8, { 110, 108, 118, 255 });
            DrawRectangle((int)lx - 5, (int)ly - 2, 10, 8, { 110, 108, 118, 255 });
            DrawText("???", (int)r.x + 25, (int)r.y + 6, 10, mute);
            DrawText("find scroll", (int)r.x + 25, (int)r.y + 21, 10, { 110, 108, 118, 255 });
        }
    }
    // ---- footer hints
    float fx = CP_X + 14, fy = CP_Y + CP_H - 19;
    auto Hint = [&](const char* k, const char* t) {
        float w = (float)MeasureText(k, 10) + 8;
        DrawRectangleRounded({ fx, fy - 1, w, 12 }, 0.3f, 4, { 40, 38, 46, 255 });
        DrawText(k, (int)fx + 4, (int)fy, 10, { 230, 200, 130, 255 });
        fx += w + 4;
        DrawText(t, (int)fx, (int)fy, 10, mute);
        fx += MeasureText(t, 10) + 14;
    };
    Hint("1-5", "spend attribute");
    Hint("6-9 / CLICK", "rank up spell");
    Hint("DRAG", "swap spell keys");
    Hint("C", "close");
}

void Game::DrawOverlay() {

    switch (state) {
    case State::Title: {
        DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 110 });
        DrawText("HOLLOWROOT", VW / 2 - MeasureText("HOLLOWROOT", 40) / 2, 70, 40, { 255, 230, 160, 255 });
        DrawText("prototype M0", VW / 2 - MeasureText("prototype M0", 10) / 2, 116, 10, LIGHTGRAY);
        const char* lines[] = { "A/D move    SPACE jump (grab ledges while falling, SPACE to pull up)", "Q / Left mouse  sword combo    W / Right mouse  bow (hold to charge)",
                                "1-4 spells   E/SHIFT roll (hold SHIFT: sprint)   TAB target   C character   F11 full screen", "", "Press ENTER to descend      L  load game      O  sound",
                                "debug:  F9  start in the Crystal Caves  (in game: F9 skips to the next region)" };
        if (titleOpts) DrawVolumeMenu(170);
        else for (int i = 0; i < 6; ++i)
            DrawText(lines[i], VW / 2 - MeasureText(lines[i], 10) / 2, 170 + i * 18, 10, i == 4 ? Color{ 255, 220, 80, 255 } : i == 5 ? Color{ 150, 150, 160, 255 } : WHITE);
        {
            const char* c0 = "Cave spider: \"Alien Bug Animated\" by CDmir (CC0)";
            DrawText(c0, VW / 2 - MeasureText(c0, 10) / 2, VH - 43, 10, { 200, 200, 200, 200 });
        }
        {   // third-party art credits (CC-BY requires attribution; CC0 credited as thanks)
            const char* c1 = "Hero & wolf models: Quaternius (CC0)";
            const char* c2 = "Hawk model: \"Hawk Lp Rigged\" by Sherkiz, via Poly Pizza (CC BY 4.0)";
            DrawText(c1, VW / 2 - MeasureText(c1, 10) / 2, VH - 30, 10, { 200, 200, 200, 200 });
            DrawText(c2, VW / 2 - MeasureText(c2, 10) / 2, VH - 17, 10, { 200, 200, 200, 200 });
        }
        break;
    }
    case State::Playing:   DrawHud(); break;
    case State::CharPanel: DrawHud(); DrawCharPanel(); break;
    case State::Slots:
        if (slotReturn == State::Playing) DrawHud();
        DrawSlots();
        break;
    case State::Paused:
        DrawHud();
        DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 140 });
        DrawText("PAUSED", VW / 2 - MeasureText("PAUSED", 30) / 2, 140, 30, WHITE);
        DrawText("ESC resume    Q quit to title", VW / 2 - MeasureText("ESC resume    Q quit to title", 10) / 2, 180, 10, LIGHTGRAY);
        DrawVolumeMenu(204);
        break;
    case State::Dead:
        DrawRectangle(0, 0, VW, VH, { 40, 0, 0, 170 });
        DrawText("YOU DIED", VW / 2 - MeasureText("YOU DIED", 40) / 2, 110, 40, { 230, 60, 60, 255 });
        DrawText(TextFormat("Fell at depth %d with %d kills.  Lost %d XP (level kept).", depth, kills, lostXp),
                 VW / 2 - MeasureText(TextFormat("Fell at depth %d with %d kills.  Lost %d XP (level kept).", depth, kills, lostXp), 10) / 2, 165, 10, WHITE);
        DrawText("Press ENTER for a new run      L  load game", VW / 2 - MeasureText("Press ENTER for a new run      L  load game", 10) / 2, 195, 10, { 255, 220, 80, 255 });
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
    char line[300];
    std::snprintf(line, sizeof line, "SIM %.0fs: kills %d, enemy self-falls %d, climbs %d (failed %d), stuck-seconds %d, player deaths %d, max depth %d, level %d, spells known %d%d%d%d, casts fire %d frost %d chain %d root %d\n", seconds, kills, statFalls, statClimbs, statClimbFails, statStuck, deaths, maxDepth, pl.level,
                  pl.spellRank[0], pl.spellRank[1], pl.spellRank[2], pl.spellRank[3], statCasts[0], statCasts[1], statCasts[2], statCasts[3]);
    std::fputs(line, stdout);
    if (FILE* f = std::fopen("sim_result.txt", "w")) { std::fputs(line, f); std::fclose(f); }
}
