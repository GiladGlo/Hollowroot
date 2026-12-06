// Hollowroot - game flow: init, runs, depths, main update, debug warps, headless sim
#include "GameInternal.h"
#include <map>


//                               name              mana  cooldown  colour
const SpellDef SPELLS[NSPELL] = { { "Firebolt",       12, 0.6f,  { 255, 130,  40, 255 } },
                                  { "Frost Nova",     18, 6.0f,  { 120, 210, 255, 255 } },
                                  { "Chain Lightning",14, 2.5f,  { 255, 236, 110, 255 } },
                                  { "Root Snare",     14, 7.0f,  { 130, 205,  80, 255 } } };

// ---------------------------------------------------------------- flow

namespace {
constexpr double menuSpeed = 40.0;
constexpr double turnSeconds = 1.0;
}

void Game::UpdateMenuCamera(float dt) {
    // Keep the scrolling pace through the level and ease into each turnaround.
    const double left = VW * 0.5;
    const double width = std::max(1.0, lvl.PixelW() - VW - left);
    const double ramp = std::min(turnSeconds, width / menuSpeed);
    const double halfLoop = width / menuSpeed + ramp;
    menuPanSeconds = std::fmod(menuPanSeconds + dt, 2 * halfLoop);
    const double t = std::min(menuPanSeconds, 2 * halfLoop - menuPanSeconds);
    double distance = menuSpeed * (t - ramp * 0.5);
    if (t < ramp) distance = menuSpeed * t * t / (2 * ramp);
    else if (t > halfLoop - ramp) {
        double remaining = halfLoop - t;
        distance = width - menuSpeed * remaining * remaining / (2 * ramp);
    }
    cam.x = float(left + distance);

    // Sample the walking surface across the frame so individual ledges do not jerk the view.
    const float center = cam.x / TILE;
    constexpr float radius = 8.5f;
    float totalHeight = 0, totalWeight = 0;
    for (int c = std::max(0, int(center - radius)); c <= std::min(lvl.w - 1, int(center + radius)); ++c) {
        int row = lvl.surf[c];
        for (const auto& bridge : lvl.bridges) {
            if (c >= bridge.x0 && c <= bridge.x1) { row = bridge.row; break; }
        }
        if (row < 0) continue;
        float offset = (c + 0.5f - center) / radius;
        float weight = std::max(0.f, 1.f - offset * offset);
        weight *= weight;
        totalWeight += weight;
        const float height = TILE * row - pl.box.h * 0.5f - 20.f;
        totalHeight += weight * std::clamp(height, VH / 2.f - 260.f, lvl.PixelH() - VH / 2.f);
    }
    if (totalWeight > 0)
        cam.y = totalHeight / totalWeight;
}

void Game::Init() {
    state = State::Title;
    rng = rpg::Rng(fixedSeed ? fixedSeed : std::random_device{}());   // --seed N: repeatable levels for tests
    runSeed = (uint32_t)rng.Int(1, 1 << 30);
    lvl = world::Generate(runSeed, 1);   // background for title screen
    menuPanSeconds = (lvl.start.x + 200 - VW * 0.5) / menuSpeed + turnSeconds * 0.5;
    cam.y = lvl.start.y - pl.box.h * 0.5f - 20.f;
    UpdateMenuCamera(0);
}

void Game::NewGame() {                                           // a new game from the title: level 1, no spells, no skills, no campfire
    throne = {};
    pl = Player{};
    restDepth = 0; wakeDepth = 0; lostXp = 0; lockUid = -1;
    StartRun();
}

// self-test: a hero who got far, quit to the title and pressed ENTER starts over at level 1, depth 1
bool Game::TestNewGame() {
    StartRun();
    pl.level = 9; pl.xp = 50; pl.st.str = 14; pl.spellRank[SP_FIRE] = 3; pl.tree[skills::BL_EDGE] = 2; pl.skillPoints = 3; pl.attrPoints = 2;
    restDepth = 5; EnterDepth(5);
    state = State::Title;
    NewGame();
    return pl.level == 1 && pl.xp == 0 && pl.st.str == 5 && pl.spellRank[SP_FIRE] == 0 && pl.tree[skills::BL_EDGE] == 0 &&
           pl.skillPoints == 0 && pl.attrPoints == 0 && depth == 1 && restDepth == 0 && state == State::Playing && pl.hp == pl.st.MaxHp();
}

void Game::StartRun() {
    debugBoosted = false;
    runSeed = (uint32_t)rng.Int(1, 1 << 30);
    // Keep progression on death/restart, but discard all transient combat and movement state.
    const Player previous = pl;
    pl = Player{};
    pl.st = previous.st;
    pl.level = previous.level; pl.xp = previous.xp;
    pl.attrPoints = previous.attrPoints; pl.skillPoints = previous.skillPoints;
    for (int i = 0; i < NSPELL; ++i) {
        pl.spellRank[i] = previous.spellRank[i];
        pl.slot[i] = previous.slot[i];
    }
    for (int i = 0; i < skills::NSKILL; ++i) pl.tree[i] = previous.tree[i];   // the skill tree stays; gear was this run's
    RecalcBonus();
    pl.hp = pl.st.MaxHp();
    pl.stamina = pl.st.MaxStamina(); pl.exhaustT = 0; pl.hanging = false;
    pl.mana = pl.st.MaxMana();
    if (allSpells) for (int i = 0; i < NSPELL; ++i) pl.spellRank[i] = std::max(pl.spellRank[i], 1);
    for (float& c : pl.spellCd) c = 0;
    kills = 0; msgT = 0;
    const int wakeAt = wakeDepth > 0 ? std::min(wakeDepth, std::max(1, restDepth)) : std::max(1, restDepth);   // the last campfire, or easier ground
    wakeDepth = 0;
    EnterDepth(wakeAt);
    if (throne.checkpoint && wakeAt==9) EnterThroneTerrace();
    if (restDepth > 0 && wakeAt == restDepth) Notice(TextFormat("You wake by the campfire at depth %d", wakeAt), { 255, 200, 120, 255 });
    else if (restDepth > 0) Notice(TextFormat("Back to depth %d to grow stronger.  Your campfire waits at depth %d", wakeAt, restDepth), { 255, 200, 120, 255 });
    state = State::Playing;
}


bool Game::TestRestart() {
    StartRun();
    pl.level = 7; pl.xp = 123; pl.attrPoints = 4; pl.skillPoints = 2;
    pl.st.str = 9; pl.spellRank[SP_FROST] = 2;
    std::swap(pl.slot[0], pl.slot[2]);
    pl.burnT = 5; pl.burnTick = 0.4f; pl.attackT = 0.2f; pl.rollT = 0.2f;
    pl.novaT = 0.2f; pl.drawing = true; pl.drawHold = 1; pl.charge = 1;
    pl.hanging = true; pl.hangUnder = true; pl.pullT = 0.2f; pl.dropT = 0.2f;
    pl.invuln = 2; pl.spellCd[SP_FROST] = 4; pl.staminaDelay = 2;
    state = State::Dead;
    StartRun();
    const bool fresh = pl.burnT == 0 && pl.burnTick == 0 && pl.attackT == 0 && pl.rollT == 0 &&
        pl.novaT == 0 && !pl.drawing && pl.drawHold == 0 && pl.charge == 0 &&
        !pl.hanging && !pl.hangUnder && pl.pullT == 0 && pl.dropT == 0 &&
        pl.invuln == 0 && pl.spellCd[SP_FROST] == 0 && pl.staminaDelay == 0;
    const bool retained = pl.level == 7 && pl.xp == 123 && pl.attrPoints == 4 && pl.skillPoints == 2 &&
        pl.st.str == 9 && pl.spellRank[SP_FROST] == 2 && pl.slot[0] == 2 && pl.slot[2] == 0;
    return fresh && retained && pl.hp == pl.st.MaxHp() && pl.mana == pl.st.MaxMana() &&
        pl.stamina == pl.st.MaxStamina() && depth == 1 && state == State::Playing;
}

void Game::DebugStartAtWave(int d) {
    StartRun();
    if (d > 1) EnterDepth(d);
    int c = std::max(2, (int)((lvl.spawns[0].x - 200) / TILE));
    while (c > 2 && lvl.surf[c] < 0) --c;                         // stand on ground, not over a pit
    pl.box.x = c * (float)TILE + 7;
    pl.box.y = lvl.surf[c] * (float)TILE - pl.box.h;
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
    throne.active=false; throne.ward=false; throne.won=false; throne.marks.clear();
    depth = d;
    lvl = world::Generate(runSeed + (uint32_t)d * 101u, d);
    threat = rpg::Threat(depth, pl.level);
    enemies.clear(); arrows.clear(); rocks.clear(); orbs.clear(); parts.clear(); texts.clear(); bolts.clear(); scrolls.clear(); fx.clear(); loot.clear(); pl.heartUsed = false;
    pursuitWidth=0; pursuitCooldown=0; wizardIntroComplete=false;
    PlaceWizardEncounter();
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
    shocks.clear(); lairHint = false; lairStir = false; heavyHint[0] = heavyHint[1] = false; flashT = 0; thunderT = 4;
    if (lvl.lair.on) SpawnGolem();
}

void Game::Update(float dt) {
    time += dt;
    if (releaseT >= 0) {                                           // the released soul's scene runs alongside play
        const float before = releaseT;
        releaseT += dt;
        if (before < 0.35f && releaseT >= 0.35f) Sfx("soul_voice", remains, 1.0f);
        if (before < 2.3f && releaseT >= 2.3f) Sfx("soul_rise", remains, 0.7f);
        if (before < 6.6f && releaseT >= 6.6f) Sfx("soul_chime", { remains.x, remains.y - 200 }, 0.6f, 1.25f);
        if (before < 7.0f && releaseT >= 7.0f && Blessed()) Notice("Soul's Blessing: +10% XP for the rest of this depth", { 170, 215, 255, 255 });
        if (releaseT > RELEASE_LEN) releaseT = -2;
    }
    if (IsKeyPressed(KEY_GRAVE) && !ctlOpen) {                    // ~ opens / closes the debug console
        consoleOpen = !consoleOpen; conHistIdx = -1;
        while (GetCharPressed()) {}                                // don't type the ~ itself
        if (consoleOpen && conLog.empty()) ConLog("Debug console - type /? and press Enter for the list of commands", { 255, 220, 140, 255 });
        SfxUi(consoleOpen ? "ui_open" : "ui_back", 0.5f);
    }
    if (consoleOpen) { UpdateConsole(); return; }                 // the game waits while the console is open
    switch (state) {
    case State::Title:
        UpdateMenuCamera(dt);
        if (ctlOpen) { UpdateControls(dt); return; }
        if (quitAsk) {                                             // "Quit Hollowroot?": ENTER / Y quits, ESC / N stays; or click a button
            const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) || IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) || IsKeyPressed(KEY_TAB)) { quitSel = 1 - quitSel; SfxUi("ui_move", 0.5f); }
            for (int i = 0; i < 2; ++i) if (CheckCollisionPointRec(VMouse(), QuitBtn(i)) && (click || GetMouseDelta().x != 0 || GetMouseDelta().y != 0)) quitSel = i;
            const bool enter = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE);
            if (IsKeyPressed(KEY_Y) || (click && CheckCollisionPointRec(VMouse(), QuitBtn(0))) || (enter && quitSel == 0)) { wantQuit = true; return; }
            if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_N) || (click && CheckCollisionPointRec(VMouse(), QuitBtn(1))) || (enter && quitSel == 1)) { quitAsk = false; SfxUi("ui_back", 0.6f); }
            return;
        }
        if (!titleOpts && !titleCredits && IsKeyPressed(KEY_C)) { OpenControls(); return; }
        if (IsKeyPressed(KEY_O)) { titleOpts = !titleOpts; SfxUi(titleOpts ? "ui_open" : "ui_back", 0.6f); }
        if (!titleOpts && IsKeyPressed(KEY_K)) { titleCredits = !titleCredits; SfxUi(titleCredits ? "ui_open" : "ui_back", 0.6f); }
        if (titleCredits) { if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER)) { titleCredits = false; SfxUi("ui_back", 0.6f); } return; }
        if (titleOpts) { UpdateVolumeMenu(); if (IsKeyPressed(KEY_ESCAPE) || (IsKeyPressed(KEY_ENTER) && !IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT))) { titleOpts = false; SfxUi("ui_back", 0.6f); } return; }
        if (IsKeyPressed(KEY_ENTER) && !IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) NewGame();
        else if (IsKeyPressed(KEY_L)) OpenSlots(false);
        else if (IsKeyPressed(KEY_ESCAPE)) { quitAsk = true; quitSel = 1; SfxUi("ui_open", 0.6f); }   // STAY is the default
        return;
    case State::Victory:
        if (IsKeyPressed(KEY_ENTER) || ctl::Pressed(ctl::A_INTERACT)) { throne={}; state=State::Title; }
        return;
    case State::Slots:
        UpdateSlots(dt);
        return;
    case State::Paused:
        if (ctlOpen) { UpdateControls(dt); return; }
        if (IsKeyPressed(KEY_C)) { OpenControls(); return; }
        if (IsKeyPressed(KEY_ESCAPE) || ctl::Pressed(ctl::A_PAUSE)) { state = State::Playing; SfxUi("ui_back", 0.6f); }
        if (IsKeyPressed(KEY_Q)) { state = State::Title; }
        UpdateVolumeMenu();
        return;
    case State::CharPanel: {
        {                                                          // tabs: C / I / K pick (or close when already there), Tab cycles, Esc closes
            int want = -1;
            for (int i = 0; i < 3; ++i) if (ctl::Pressed(ctl::A_CHAR + i)) want = i;
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) for (int i = 0; i < 3; ++i) if (CheckCollisionPointRec(VMouse(), TabRect(i))) want = i;
            if (IsKeyPressed(KEY_TAB)) want = (panelTab + 1) % 3;
            if (IsKeyPressed(KEY_ESCAPE) || (want >= 0 && want == panelTab && !IsKeyPressed(KEY_TAB) && !IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) { state = State::Playing; SfxUi("ui_back", 0.5f); panelDrag = -1; return; }
            if (want >= 0 && want != panelTab) { panelTab = want; SfxUi("ui_move", 0.6f); if (want == 1) newGearT = 0; return; }
        }
        if (panelTab == 1) { UpdateGearTab(); return; }
        if (panelTab == 2) { UpdateSkillTab(); return; }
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
    case State::Dead:                                                      // LEFT / RIGHT: wake at the campfire depth or an easier one
        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) { wakeDepth = std::max(1, wakeDepth - 1); SfxUi("ui_move", 0.5f); }
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) { wakeDepth = std::min(std::max(1, restDepth), wakeDepth + 1); SfxUi("ui_move", 0.5f); }
        if (IsKeyPressed(KEY_ENTER) && !IsKeyDown(KEY_LEFT_ALT) && !IsKeyDown(KEY_RIGHT_ALT)) StartRun();
        else if (IsKeyPressed(KEY_L)) OpenSlots(false);
        return;
    case State::Playing:
        break;
    }

    if (IsKeyPressed(KEY_ESCAPE) || ctl::Pressed(ctl::A_PAUSE)) { state = State::Paused; SfxUi("ui_open", 0.5f); return; }
    if (ctl::Pressed(ctl::A_CHAR) || ctl::Pressed(ctl::A_GEAR) || ctl::Pressed(ctl::A_SKILLS)) {
        panelTab = ctl::Pressed(ctl::A_GEAR) ? 1 : ctl::Pressed(ctl::A_SKILLS) ? 2 : 0;
        if (panelTab == 1) newGearT = 0;
        state = State::CharPanel; SfxUi("ui_open", 0.7f); return;
    }
    if (ctl::Pressed(ctl::A_TARGET)) CycleTarget();
    if (const float lk = LowHp(); lk > 0) {                              // heartbeat: faster and louder as HP falls
        heartPeriod = 60.0f / (70.0f + 70.0f * lk);
        heartT += dt;
        if (heartT >= heartPeriod) { heartT = std::fmod(heartT, heartPeriod); SfxUi("heartbeat", 0.3f + 0.5f * lk); }
    } else heartT = heartPeriod = 0;
    if (ctl::Pressed(ctl::A_FIRE) && pl.fireArrowCap > 0) {                   // fire arrows on / off
        pl.fireOn = !pl.fireOn; SfxUi("ui_open", 0.5f);
        Text({ Center(pl.box).x, pl.box.y - 14 }, pl.fireOn ? "fire arrows" : "plain arrows", pl.fireOn ? Color{ 255, 140, 50, 255 } : Color{ 220, 220, 220, 255 });
    }
    if (ctl::Pressed(ctl::A_INTERACT) && NearRemains()) { SearchRemains(); }
    else if (ctl::Pressed(ctl::A_INTERACT) && NearCampfire()) {                 // rest at the campfire: full recovery, then pick a save slot
        pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana(); pl.stamina = pl.st.MaxStamina(); pl.exhaustT = 0;
        pl.fireArrows = pl.fireArrowCap;                                  // the quiver is refilled by the fire
        restDepth = depth;                                                // a death now resumes here
        SfxUi("heal", 0.6f);
        OpenSlots(true);
        return;
    }

    if (hitStop > 0) { hitStop -= dt; return; }
    msgT = std::max(0.0f, msgT - dt); noManaT = std::max(0.0f, noManaT - dt);
    banner = std::max(0.0f, banner - dt);
    shake  = std::max(0.0f, shake - dt);

    UpdatePlayer(dt);
    if (!lvl.throneTerrace) { UpdateWaves(); UpdatePursuit(dt); }
    UpdateThrone(dt);
    UpdateEnemies(dt);
    if (state==State::Victory) return;
    UpdateProjectiles(dt);
    UpdateSpells(dt);
    UpdateClimbs(dt);
    UpdateLoot(dt);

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
    // up in a treetop only: look a little higher (more when the nest's hawk is around) so the sky above stays in view,
    // while the hero stays near the middle of the screen. On the ground the camera never lifts.
    float wantLift = 0;
    if (pl.box.y < (world::SKY_ROWS + 4) * (float)TILE) {
        for (const auto& e : enemies) if (e.alive && e.flying && std::fabs(Center(e.box).x - pc.x) < 420) wantLift = 25;
    }
    camLift += (wantLift - camLift) * std::min(1.0f, 2.5f * dt);
    float tx = pc.x + pl.facing * 40, ty = pc.y - 20 - camLift;
    if(lvl.throneTerrace) {
        ty=20*TILE-60.f; // Jumps must not push the boss's feet behind the HUD.
        if(throne.active)for(const auto& e:enemies)if(e.kind==HollowKing)
            tx=(pc.x+Center(e.box).x)*.5f;
    }
    float k = std::min(1.0f, 6.0f * dt);
    cam.x += (tx - cam.x) * k;
    cam.y += (ty - cam.y) * k;
    cam.x = std::clamp(cam.x, VW / 2.0f, lvl.PixelW() - VW / 2.0f);
    cam.y = std::clamp(cam.y, VH / 2.0f - 260.0f, lvl.PixelH() - VH / 2.0f);   // may rise above the level top (open sky) so a hero at a treetop stays centred

    if (world::Ruins(depth) && world::RegionStep(depth) == 2) {          // the summit storm: lightning and thunder
        flashT = std::max(0.0f, flashT - dt);
        thunderT -= dt;
        if (thunderT <= 0) {
            flashT = 0.45f; thunderT = rng.Float(5.0f, 12.0f);
            Sfx("explode_big", { cam.x + rng.Float(-300, 300), cam.y - 300 }, 0.55f, 0.32f + 0.08f * rng.Float());
        }
    }
    // Exit portal
    Vec feet = { pc.x, pl.box.y + pl.box.h };
    if (!lvl.throneTerrace && std::fabs(feet.x - lvl.exit.x) < 22 && std::fabs(feet.y - lvl.exit.y) < 40) {
        pl.hp = std::min(pl.st.MaxHp(), pl.hp + pl.st.MaxHp() * 0.3f);
        if (depth==9 && !lvl.throneTerrace) EnterThroneTerrace();
        else if (!lvl.throneTerrace) EnterDepth(depth + 1);
        SfxUi("portal", 0.9f);
    }

    if (pl.hp <= 0 && Has(items::L_OLDHEART) && !pl.heartUsed) {   // Heart of the Old Tree: once per depth
        pl.heartUsed = true; pl.hp = pl.st.MaxHp() * 0.3f; pl.invuln = 1.2f;
        Notice("The Heart of the Old Tree flares: you cling to life!", items::RarityColor(items::R_LEGEND));
        Burst(Center(pl.box), { 120, 230, 110, 255 }, 40, 240); SfxUi("levelup", 0.6f, 0.7f);
    }
    if (pl.hp <= 0) {
        lostXp = restDepth > 0 ? 0 : pl.xp / 3;   // rested at a campfire: keep all XP; otherwise lose a third of the progress to the next level
        wakeDepth = std::max(1, restDepth);
        pl.xp -= lostXp;
        state = State::Dead;
        SfxUi("die", 1.0f);
    }
}

void Game::Sim(float seconds, int startDepth) {
    // Headless balance run: the bot plays from startDepth, spends attribute points on a balanced build, and restarts at
    // depth 1 (keeping its level) when it dies. Writes overall stats plus a per-depth table to sim_result.txt.
    bot = true;
    int deaths = 0, maxDepth = 1;
    std::string lastCause = "?", stalls;
    int streak = 0, streakDepth = -1, retreats = 0;
    int stallCol = -100, stallDepth = -1;
    float timeIn[16] = {}, stateT[8] = {};
    std::map<std::string, int> deathLog[16]; std::map<std::string, float> hurtLog[16];
    struct DepthStat { int entries = 0, clears = 0, deaths = 0; double clearTime = 0, entryLevel = 0, exitHp = 0; };
    DepthStat ds[16];
    const int build[7] = { 3, 0, 1, 3, 4, 0, 2 };                // vit str dex vit agi str int, repeating
    int buildK = 0;
    DebugStartAtWave(startDepth);
    if (const char* lv = std::getenv("SIM_LEVEL")) {            // balance check at a later depth: start as a hero of that level
        const int L = std::clamp(std::atoi(lv), 1, rpg::kMaxLevel);
        pl.level = L; pl.attrPoints += 3 * (L - 1);
        for (int i = 0; i < NSPELL; ++i) pl.spellRank[i] = std::clamp(L / 5, 1, SPELL_MAX_RANK);
        pl.skillPoints = std::max(0, (L - 1) - NSPELL * (std::clamp(L / 5, 1, SPELL_MAX_RANK) - 1));
        while (pl.attrPoints > 0) { int* attr[5] = { &pl.st.str, &pl.st.dex, &pl.st.intl, &pl.st.vit, &pl.st.agi }; (*attr[build[buildK++ % 7]])++; pl.attrPoints--; }
        pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana();
        restDepth = startDepth;
        if (std::getenv("SIM_WEAPONS")) DebugWeapons();
    }
    const bool simGear = std::getenv("SIM_GEAR") != nullptr;        // keep typical gear for the depth (re-equipped after each death)
    if (simGear) SimGear(depth);
    int curDepth = depth; float enteredAt = 0; ds[std::min(curDepth, 15)].entries++; ds[std::min(curDepth, 15)].entryLevel += pl.level;
    for (int f = 0; f < (int)(seconds * 60); ++f) {
        while (pl.attrPoints > 0) {
            int* attr[5] = { &pl.st.str, &pl.st.dex, &pl.st.intl, &pl.st.vit, &pl.st.agi };
            (*attr[build[buildK++ % 7]])++; pl.attrPoints--;
        }
        if (pl.skillPoints > 0) BotSpendSkills();
        if (NearCampfire() && restDepth != depth) { restDepth = depth; pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana(); }   // bot rests at the campfire
        const float hpBefore = pl.hp;
        if (f % 3600 == 0) {                                     // stall check: under 3 columns of progress in a minute
            const int col = (int)(Center(pl.box).x / TILE);
            if (f > 0 && depth == stallDepth && col >= stallCol && col - stallCol < 3 && stalls.size() < 1200) {
                int alive = 0; float nd = 1e9f; int nk = -1;
                for (const auto& e : enemies) if (e.alive) { ++alive; float dd = Dist(Center(e.box), Center(pl.box)); if (dd < nd) { nd = dd; nk = e.kind; } }
                int pendingWaves = 0; for (bool w : waveDone) if (!w) ++pendingWaves;
                std::string terr; for (int k = -2; k <= 4; ++k) terr += TextFormat("%d ", (col + k >= 0 && col + k < lvl.w) ? lvl.surf[col + k] : -9);
                stalls += TextFormat("  t=%ds depth %d col %d (was %d) row %d ground %d hang %d alive %d nearest kind %d at %.0fpx, waves left %d, surf[-2..+4] %s, exit col %d\n",
                                     f / 60, depth, col, stallCol, (int)((pl.box.y + pl.box.h) / TILE), pl.onGround, pl.hanging, alive, nk, nd, pendingWaves, terr.c_str(), (int)(lvl.exit.x / TILE));
            }
            stallCol = col; stallDepth = depth;
        }
        timeIn[std::min(depth, 15)] += 1.0f / 60; stateT[std::clamp((int)state, 0, 7)] += 1.0f / 60;
        Update(1.0f / 60);
        const float now = f / 60.0f;
        if (pl.hp < hpBefore) {                                  // who hurt the hero (for the death table)
            int best = -1; float bd = 140;
            for (size_t i = 0; i < enemies.size(); ++i) if (enemies[i].alive) { float dd = Dist(Center(enemies[i].box), Center(pl.box)); if (dd < bd) { bd = dd; best = (int)i; } }
            static const char* kn[7] = { "wolf/spider", "goblin", "spider", "lizard", "golem", "sentinel", "troll" };
            if (pl.burnT > 0) lastCause = "fire/lava";
            else if (best >= 0) lastCause = enemies[best].flying ? "bird" : kn[std::clamp(enemies[best].kind, 0, 6)];
            else if (!rocks.empty() || !shocks.empty()) lastCause = "projectile";
            else lastCause = "fall/other";
            hurtLog[std::min(depth, 15)][lastCause] += hpBefore - pl.hp;
        }
        maxDepth = std::max(maxDepth, depth);
        if (state == State::Dead) {
            if (std::getenv("SIM_DEBUG")) {
                int c = (int)(Center(pl.box).x / TILE);
                std::printf("death: depth %d col %d row %d lair %d-%d inLair %d lava %d boss %d\n", depth, c, (int)((pl.box.y + pl.box.h) / TILE), lvl.lair.x0, lvl.lair.x1, lvl.InLair(c), lvl.IsLava(c), Boss() != nullptr);
            }
            ds[std::min(depth, 15)].deaths++;
            streak = depth == streakDepth ? streak + 1 : 1; streakDepth = depth;
            if (streak >= 3 && depth > 1) { wakeDepth = depth - 1; streak = 0; ++retreats; }
            deathLog[std::min(depth, 15)][lastCause]++;
            deaths++; StartRun();
            if (simGear) SimGear(depth);
        }
        if (depth != curDepth) {
            if (depth > curDepth) { auto& d = ds[std::min(curDepth, 15)]; d.clears++; d.clearTime += now - enteredAt; d.exitHp += pl.hp / pl.st.MaxHp(); }
            curDepth = depth; enteredAt = now;
            ds[std::min(depth, 15)].entries++; ds[std::min(depth, 15)].entryLevel += pl.level;
        }
    }
    std::string out = TextFormat("SIM %.0fs: kills %d, enemy self-falls %d, lava self-deaths %d, climbs %d (failed %d), stuck-seconds %d, player deaths %d, max depth %d, level %d, spells %d%d%d%d, casts fire %d frost %d chain %d root %d\n", seconds, kills, statFalls, statLava, statClimbs, statClimbFails, statStuck, deaths, maxDepth, pl.level,
                  pl.spellRank[0], pl.spellRank[1], pl.spellRank[2], pl.spellRank[3], statCasts[0], statCasts[1], statCasts[2], statCasts[3]);
    out += TextFormat("retreats to an easier depth after 3 deaths in a row: %d\n", retreats);
    out += TextFormat("final stats STR %d DEX %d INT %d VIT %d AGI %d  blade %d  fire arrows %d/%d\n", pl.st.str, pl.st.dex, pl.st.intl, pl.st.vit, pl.st.agi, pl.swordTier, pl.fireArrows, pl.fireArrowCap);
    { int ng = 0, tp = 0; for (const auto& it : pl.gear) ng += !it.Empty(); for (int k = 0; k < skills::NSKILL; ++k) tp += pl.tree[k];
      out += TextFormat("gear %d/8 equipped  armor %d (-%d%%)  melee x%.2f  ranged x%.2f  max HP %d  tree points %d  codex %d  drops %d taken %d most worn %d\n", ng, (int)pl.st.b.armor, (int)(100 * pl.st.Reduction(depth)), pl.st.MeleeMult(), pl.st.RangedMult(), (int)pl.st.MaxHp(), tp, codex, statDrops, statTaken, statMaxGear); }
    out += "depth  entries  clears  deaths  avg-clear-s  avg-entry-lvl  avg-exit-hp%\n";
    for (int d = 1; d < 16; ++d) {
        const auto& s = ds[d];
        if (!s.entries) continue;
        out += TextFormat("%5d  %7d  %6d  %6d  %11.0f  %13.1f  %12.0f\n", d, s.entries, s.clears, s.deaths, s.clears ? s.clearTime / s.clears : 0.0, s.entryLevel / s.entries, s.clears ? 100 * s.exitHp / s.clears : 0.0);
    }
    out += TextFormat("time per depth (s):"); for (int d = 1; d < 16; ++d) if (timeIn[d] > 0) out += TextFormat(" d%d %.0f", d, timeIn[d]);
    out += TextFormat("\ntime per screen (s): playing %.0f paused %.0f charpanel %.0f dead %.0f slots %.0f title %.0f\n", stateT[1], stateT[2], stateT[3], stateT[4], stateT[5], stateT[0]);
    if (!stalls.empty()) out += "stalls:\n" + stalls;
    if (!stuckSpots.empty()) {                                   // the 15 spots where chasing enemies stood still longest
        std::vector<std::pair<int, std::string>> v; for (auto& [k, n] : stuckSpots) v.push_back({ n, k });
        std::sort(v.rbegin(), v.rend());
        out += "enemy stuck (chasing, not moving), by situation:\n";
        for (size_t i = 0; i < v.size() && i < 15; ++i) out += TextFormat("  %4ds  %s   %s\n", v[i].first, v[i].second.c_str(), stuckWhere[v[i].second].c_str());
    }
    for (int d = 1; d < 16; ++d) {
        if (deathLog[d].empty() && hurtLog[d].empty()) continue;
        out += TextFormat("depth %d deaths:", d);
        for (auto& [k, v] : deathLog[d]) out += TextFormat(" %s %d", k.c_str(), v);
        out += "   damage taken:";
        for (auto& [k, v] : hurtLog[d]) out += TextFormat(" %s %.0f", k.c_str(), v);
        out += "\n";
    }
    std::fputs(out.c_str(), stdout);
    if (FILE* fo = std::fopen("sim_result.txt", "w")) { std::fputs(out.c_str(), fo); std::fclose(fo); }
}

// --exittest D: headless check that the bot can walk out of depth D through its exit (no enemies, can't die).
// Prints the frames it took, or where it got stuck.
int Game::TestExit(int d) {
    bot = true;
    StartRun();
    EnterDepth(d);
    DebugAtExit(14);
    for (int f = 0; f < 60 * 90; ++f) {
        enemies.clear(); rocks.clear(); shocks.clear(); pl.hp = pl.st.MaxHp(); pl.stamina = pl.st.MaxStamina();
        Update(1.0f / 60);
        if (depth != d || (d==9 && lvl.throneTerrace)) { std::printf("exit test depth %d: out in %.1f s -> depth %d%s\n", d, f / 60.0f, depth,lvl.throneTerrace?" Throne Terrace":""); return 0; }
        if (std::getenv("EXIT_DEBUG") && f % 15 == 0 && f < 60 * 20) std::printf("  f%d x %.0f y %.0f vx %.0f vy %.0f ground %d hang %d under %d\n", f, pl.box.x, pl.box.y + pl.box.h, pl.vel.x, pl.vel.y, pl.onGround, pl.hanging, pl.hangUnder);
        if (f == 0 && std::getenv("EXIT_DEBUG")) for (int y = lvl.featRow - 2; y < lvl.h; ++y) { std::string row; for (int x = lvl.featX - 4; x < lvl.w; ++x) row += lvl.At(x, y) == world::Solid ? '#' : lvl.At(x, y) == world::Platform ? '=' : '.'; std::printf("  %2d %s\n", y, row.c_str()); }
        if (f % 300 == 0) std::printf("  t=%ds col %d row %.1f ground %d hang %d (feature %d..%d, lip row %d, exit col %d)\n", f / 60, (int)(Center(pl.box).x / TILE),
                                     (pl.box.y + pl.box.h) / TILE, pl.onGround, pl.hanging, lvl.featX, lvl.featX1, lvl.featRow, (int)(lvl.exit.x / TILE));
    }
    std::printf("exit test depth %d: STUCK\n", d);
    return 1;
}

void Game::TestHeavy(int d) {
    DebugStartAtWave(d);
    enemies.clear(); DebugHeavy(world::Underground(depth) ? 6 : 5);
    for (int f = 0; f < 300; ++f) {
        Update(1.0f / 60);
        if (f % 20 == 0) for (const auto& e : enemies) std::printf("f%d kind %d alive %d x %.0f y %.0f w %.0f h %.0f ai %d bstate %d hp %.0f  hero x %.0f y %.0f hp %.0f\n", f, e.kind, e.alive, e.box.x, e.box.y, e.box.w, e.box.h, (int)e.ai, e.bstate, e.hp, pl.box.x, pl.box.y, pl.hp);
    }
}

// --heavyledge D: the hero stands on the k-th platform (out of walking reach); a heavy spawns beside it below.
// The heavy must get to the hero (leap / hop) or hurt it (throw) within 10 s. Returns 0 on success.
int Game::TestHeavyLedge(int d, int k) {
    StartRun(); EnterDepth(d);
    enemies.clear(); waveDone.assign(waveDone.size(), true);
    if (k == 9) DebugAtExit(-9);                                  // k 9: the hero up on the shaft's lip, far out of reach
    else if (!DebugWarpToPlatform(k)) { std::printf("no platform %d\n", k); return 2; }
    pl.st.vit += 200; pl.hp = pl.st.MaxHp();
    const float hp0 = pl.hp;
    int col = k == 9 ? lvl.featX - 3 : (int)(Center(pl.box).x / TILE) + 5;
    while (col < lvl.w - 3 && lvl.surf[col] < 0) ++col;
    const int kind = world::Underground(d) ? 6 : 5;
    SpawnHeavy(col * (float)TILE, threat, kind);
    float bestRise = -1e9f; int clip = 0, leaps = 0, throws = 0, hops = 0; int lastB = -1; Enemy::AI lastAi = Enemy::Patrol;
    Input idle{}; forcedInput = &idle;
    float taken = 0;
    for (int f = 0; f < 600; ++f) {
        const float hb = pl.hp;
        Update(1.0f / 60);
        taken += std::max(0.0f, hb - pl.hp);
        if (std::getenv("HL_DEBUG") && f == 0) for (auto& e : enemies) if (e.kind == kind) { int c0 = (int)(Center(pl.box).x / TILE) - 2, c1 = (int)(Center(e.box).x / TILE) + 3; for (int y = (int)(pl.box.y / TILE) - 2; y < (int)(e.box.y / TILE) + 6; ++y) { std::string r; for (int x = c0; x <= c1; ++x) r += lvl.At(x, y) == world::Solid ? '#' : lvl.At(x, y) == world::Platform ? '=' : '.'; std::printf("  %2d %s\n", y, r.c_str()); } }
        if (std::getenv("HL_DEBUG") && (f % 30 == 0 || (std::getenv("HL_FINE") && f > 150 && f < 600))) for (auto& e : enemies) if (e.kind == kind) std::printf("  f%d e x %.0f feet %.0f ai %d b %d bcd %.1f jT %.1f clb %d vy %.0f | hero x %.0f feet %.0f ground %d\n", f, Center(e.box).x, e.box.y + e.box.h, (int)e.ai, e.bstate, e.bcd, e.jumpT, (int)e.climbing, e.vel.y, Center(pl.box).x, pl.box.y + pl.box.h, pl.onGround);
        for (auto& e : enemies) if (e.kind == kind) {
            if (e.ai == Enemy::Windup && (e.ai != lastAi || e.bstate != lastB)) { if (e.bstate == 6) leaps++; if (e.bstate == 7 || e.bstate == 3) throws++; if (e.bstate == 5) hops++; }
            lastAi = e.ai; lastB = e.bstate;
            bestRise = std::max(bestRise, -(e.box.y + e.box.h - (pl.box.y + pl.box.h)));
            for (int c = (int)(e.box.x / TILE); c <= (int)((e.box.x + e.box.w - 1) / TILE); ++c)       // body inside a plank?
                for (int r = (int)(e.box.y / TILE); r <= (int)((e.box.y + e.box.h - 1) / TILE); ++r)
                    if (e.ai != Enemy::Lunge && lvl.At(c, r) == world::Platform && !lvl.IsBridge(c, r) && e.box.y < r * TILE + 9 && e.box.y + e.box.h > r * TILE + 1) clip++;   // (rising through on a hop / leap is allowed)
        }
    }
    forcedInput = nullptr;
    std::printf("heavyledge depth %d plat %d: leaps %d hops %d throws %d, closest height gap %.0f px, damage taken %.0f, frames inside a plank %d\n", d, k, leaps, hops, throws, -bestRise, taken, clip);
    (void)hp0;
    return (leaps + throws > 0 && taken > 0) ? 0 : 1;
}

// self-test: draw the bow facing right, press left mid-draw: the hero turns, keeps the draw, and the arrow flies left
bool Game::TestBowTurn() {
    lvl = world::Level{};
    lvl.w = 40; lvl.h = 12; lvl.tiles.assign(480, world::Empty); lvl.surf.assign(40, 11);
    for (int x = 0; x < 40; ++x) lvl.tiles[11 * 40 + x] = world::Solid;
    pl = Player{}; enemies.clear(); arrows.clear();
    pl.box = { 20 * 32.0f, 11 * 32.0f - 38, 18, 38 }; pl.onGround = true; pl.facing = 1; pl.stamina = 100;
    Input draw{}; draw.bow = true; draw.bowHeld = true;
    forcedInput = &draw; UpdatePlayer(1.0f / 60);
    Input hold{}; hold.bowHeld = true;
    for (int i = 0; i < 20; ++i) UpdatePlayer(1.0f / 60), forcedInput = &hold;
    Input turn{}; turn.bowHeld = true; turn.left = true;
    forcedInput = &turn;
    for (int i = 0; i < 40; ++i) UpdatePlayer(1.0f / 60);
    const bool turned = pl.facing == -1 && pl.drawing;
    Input rel{}; forcedInput = &rel;
    UpdatePlayer(1.0f / 60);
    forcedInput = nullptr;
    return turned && !arrows.empty() && arrows.back().vel.x < 0;
}

// --benchdmg: headless damage benchmark. A balanced hero of level L fights pinned, unkillable dummies for 20 s with one
// weapon only: sword (combo spam), bow (full-charge shots), Firebolt (cast whenever off cooldown and mana allows).
// Prints damage per second against a single target and against a pack of 4 (splash / burn / embers count).
void Game::BenchWeapons() {
    const int build[5] = { 0, 1, 2, 3, 4 };
    std::printf("level rank | sword 1x  pack4 | bow 1x  pack4 | fire 1x  pack4 | fire/sword 1x  pack4\n");
    for (int L : { 5, 10, 20, 30 }) {
        const int rank = std::clamp(1 + L / 6, 1, SPELL_MAX_RANK);
        float res[3][2] = {}, burst[3][2] = {};
        for (int w = 0; w < 3; ++w)
            for (int pack = 0; pack < 2; ++pack) {
                lvl = world::Level{};
                lvl.w = 60; lvl.h = 12; lvl.tiles.assign(60 * 12, world::Empty); lvl.surf.assign(60, 11);
                for (int x = 0; x < 60; ++x) lvl.tiles[11 * 60 + x] = world::Solid;
                pl = Player{}; enemies.clear(); arrows.clear(); bolts.clear(); fx.clear(); rocks.clear();
                state = State::Playing; depth = 1;
                for (int k = 0; k < 3 * (L - 1); ++k) { int* a[5] = { &pl.st.str, &pl.st.dex, &pl.st.intl, &pl.st.vit, &pl.st.agi }; (*a[build[k % 5]])++; }
                pl.level = L; pl.spellRank[SP_FIRE] = rank;
                pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana(); pl.stamina = pl.st.MaxStamina();
                pl.box = { 10 * 32.0f, 11 * 32.0f - 38, 18, 38 }; pl.onGround = true; pl.facing = 1;
                const float dist = w == 0 ? 40.0f : 230.0f;
                for (int k = 0; k < (pack ? 4 : 1); ++k) {
                    Enemy e; e.kind = 0; e.maxHp = e.hp = 1e7f; e.dmg = 0; e.speed = 0; e.uid = ++uidNext;
                    e.box = { pl.box.x + pl.box.w + dist + 22.0f * k, 11 * 32.0f - 20, 30, 20 }; e.onGround = true; e.ai = Enemy::Recover; e.aiT = 99;
                    enemies.push_back(e);
                }
                std::vector<world::Box> home; for (auto& e : enemies) home.push_back(e.box);
                double total = 0; float t = 0;
                const float dt = 1.0f / 60;
                for (int f = 0; f < 60 * 20; ++f, t += dt) {
                    Input in{};
                    if (w == 0) in.attack = (f % 18) == 0;
                    else if (w == 1) { const int cyc = (int)((BOW_DRAW + 0.9f + 0.36f) * 60); const int ph = f % cyc; in.bow = ph == 0; in.bowHeld = ph < (int)((BOW_DRAW + 0.9f) * 60); }
                    else in.spell = SP_FIRE;
                    forcedInput = &in;
                    UpdatePlayer(dt); UpdateProjectiles(dt); UpdateSpells(dt);
                    for (size_t i = 0; i < enemies.size(); ++i) {
                        Enemy& e = enemies[i];
                        if (e.burnT > 0) { e.burnT -= dt; e.burnTick -= dt; if (e.burnTick <= 0) { e.burnTick = 0.5f; DamageEnemy(e, e.burnDps * 0.5f, false, 0, true); } }
                        if (e.bleedT > 0) e.bleedT -= dt;
                        total += e.maxHp - e.hp; e.hp = e.maxHp; e.alive = true; e.box = home[i]; e.vel = {}; e.ai = Enemy::Recover; e.aiT = 99;
                    }
                    pl.hp = pl.st.MaxHp(); pl.stamina = std::max(pl.stamina, 0.0f);
                    texts.clear(); parts.clear();
                    if (f == 60 * 4 - 1) burst[w][pack] = (float)(total / 4.0);
                }
                forcedInput = nullptr;
                res[w][pack] = (float)(total / 20.0);
            }
        std::printf("%5d %4d | %7.1f %6.1f | %6.1f %6.1f | %7.1f %6.1f | %13.2f %6.2f\n", L, rank, res[0][0], res[0][1], res[1][0], res[1][1], res[2][0], res[2][1],
                    res[2][0] / std::max(0.1f, res[0][0]), res[2][1] / std::max(0.1f, res[0][1]));
        std::printf("      first 4 s (full mana): sword %.1f / %.1f   fire %.1f / %.1f   -> fire/sword %.2f / %.2f\n", burst[0][0], burst[0][1], burst[2][0], burst[2][1],
                    burst[2][0] / std::max(0.1f, burst[0][0]), burst[2][1] / std::max(0.1f, burst[0][1]));
    }
}
