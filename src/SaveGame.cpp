// Hollowroot - campfire saves (3 slots) and the save / load menus.
// A campfire burns at the start of every depth: stand at it and press F to rest (full HP / mana / stamina) and save.
// A save stores the run (seed + depth, so the level regenerates identically) and the hero's progression; loading
// puts the hero back at that depth's campfire. Files: <exe dir>/saves/slotN.sav (plain key=value text).
#include "Game.h"
#include "Controls.h"
#include "Rpg.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <algorithm>
#include <cmath>


namespace {
Vector2 VMouse() {                                           // mouse in virtual HUD coordinates
    const bool view = gViewRect.width > 0;                         // the picture may be a centred / stretched part of the screen
    const float ox = view ? gViewRect.x : 0, oy = view ? gViewRect.y : 0;
    float sw = view ? gViewRect.width : (float)GetScreenWidth(), sh = view ? gViewRect.height : (float)GetScreenHeight(), s = std::min(sw / VW, sh / VH);
    Vector2 m = GetMousePosition(); m.x -= ox; m.y -= oy;
    return { (m.x - (sw - VW * s) / 2) / s, (m.y - (sh - VH * s) / 2) / s };
}
constexpr int SAVE_VERSION = 1;
std::string SaveDir() { return std::string(GetApplicationDirectory()) + "saves/"; }
std::string SlotPath(int s) { return SaveDir() + "slot" + std::to_string(s + 1) + ".sav"; }
Rectangle SlotRect(int i) { return { VW / 2.0f - 150, 112.0f + i * 50, 300, 42 }; }
}

void Game::PlaceCampfire() {
    const float T = (float)world::TILE;
    int col = std::clamp((int)(lvl.start.x / T) + 2, 0, lvl.w - 1);
    while (col > 0 && lvl.surf[col] < 0) --col;
    campfire = { col * T + 16, lvl.surf[col] * T };
}

bool Game::NearCampfire() const {
    const float cx = pl.box.x + pl.box.w / 2;
    if (lvl.throneTerrace && throne.active) return false;
    return std::fabs(cx - campfire.x) < 46 && std::fabs(pl.box.y + pl.box.h - campfire.y) < 24 && pl.onGround;
}

void Game::RefreshSlots() {
    for (int s = 0; s < NSLOT; ++s) {
        SlotInfo& si = slots[s];
        si = SlotInfo{};
        std::ifstream f(SlotPath(s));
        if (!f) continue;
        std::string line;
        while (std::getline(f, line)) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq), v = line.substr(eq + 1);
            if (k == "level") si.level = std::atoi(v.c_str());
            else if (k == "depth") si.depth = std::atoi(v.c_str());
            else if (k == "kills") si.kills = std::atoi(v.c_str());
            else if (k == "saved") si.when = v;
            else if (k == "version") si.used = std::atoi(v.c_str()) == SAVE_VERSION;
        }
    }
}

bool Game::SaveSlot(int s) {
    MakeDirectory(SaveDir().c_str());
    std::ofstream f(SlotPath(s), std::ios::trunc);
    if (!f) return false;
    char when[32] = "?";
    std::time_t now = std::time(nullptr);
    if (std::tm* t = std::localtime(&now)) std::strftime(when, sizeof when, "%Y-%m-%d %H:%M", t);
    f << "version=" << SAVE_VERSION << "\n" << "saved=" << when << "\n"
      << "seed=" << runSeed << "\n" << "depth=" << depth << "\n" << "kills=" << kills << "\n"
      << "level=" << pl.level << "\n" << "xp=" << pl.xp << "\n" << "attrPoints=" << pl.attrPoints << "\n" << "skillPoints=" << pl.skillPoints << "\n"
      << "str=" << pl.st.str << "\n" << "dex=" << pl.st.dex << "\n" << "int=" << pl.st.intl << "\n" << "vit=" << pl.st.vit << "\n" << "agi=" << pl.st.agi << "\n";
    for (int i = 0; i < NSPELL; ++i) f << "spell" << i << "=" << pl.spellRank[i] << "\n";
    f << "throne=" << (lvl.throneTerrace?1:0) << "\n";
    f << "rest=" << restDepth << "\n";
    f << "blade=" << pl.swordTier << "\nwrank=" << pl.weaponRank << "\nshards=" << pl.emberShards << "\nfarrows=" << pl.fireArrows << "\nfcap=" << pl.fireArrowCap << "\n";
    f << "keys=";
    for (int i = 0; i < NSPELL; ++i) f << pl.slot[i];
    f << "\n";
    for (int i = 0; i < items::NGEAR; ++i) f << "gear" << i << "=" << items::Serialize(pl.gear[i]) << "\n";
    for (int i = 0; i < items::NBAG; ++i) f << "bag" << i << "=" << items::Serialize(pl.bag[i]) << "\n";
    f << "tree=";
    for (int i = 0; i < skills::NSKILL; ++i) f << (int)pl.tree[i];
    f << "\n";
    f.flush();
    const bool ok = (bool)f;
    RefreshSlots();
    return ok;
}

bool Game::LoadSlot(int s) {
    std::ifstream f(SlotPath(s));
    if (!f) return false;
    std::string line;
    int ver = 0, d = 1, savedKills = 0, rest = 0;
    bool terrace=false;
    uint32_t seed = 1;
    Player np;                                                   // fresh hero, then apply the saved progression
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        long v = std::strtol(line.c_str() + eq + 1, nullptr, 10);
        if (k == "version") ver = (int)v;
        else if (k == "seed") seed = (uint32_t)std::strtoul(line.c_str() + eq + 1, nullptr, 10);
        else if (k == "depth") d = std::max(1, (int)v);
        else if (k == "kills") savedKills = (int)v;
        else if (k == "level") np.level = std::max(1, (int)v);
        else if (k == "xp") np.xp = std::max(0, (int)v);
        else if (k == "attrPoints") np.attrPoints = std::max(0, (int)v);
        else if (k == "skillPoints") np.skillPoints = std::max(0, (int)v);
        else if (k == "str") np.st.str = (int)v;
        else if (k == "dex") np.st.dex = (int)v;
        else if (k == "int") np.st.intl = (int)v;
        else if (k == "vit") np.st.vit = (int)v;
        else if (k == "agi") np.st.agi = (int)v;
        else if (k == "throne") terrace=v==1;
        else if (k == "rest") rest = std::max(0, (int)v);
        else if (k == "blade") np.swordTier = std::clamp((int)v, 0, 1);
        else if (k == "wrank") np.weaponRank = std::clamp((int)v, 0, 3);
        else if (k == "shards") np.emberShards = std::clamp((int)v, 0, 2);
        else if (k == "fcap") np.fireArrowCap = std::clamp((int)v, 0, 30);
        else if (k == "farrows") np.fireArrows = std::clamp((int)v, 0, 30);
        else if (k == "keys") {                                   // spell order on keys 1-4 (must be a permutation)
            std::string v = line.substr(eq + 1);
            int sl[NSPELL]; bool seen[NSPELL] = {}, ok = v.size() >= (size_t)NSPELL;
            for (int i = 0; ok && i < NSPELL; ++i) { sl[i] = v[i] - '0'; ok = sl[i] >= 0 && sl[i] < NSPELL && !seen[sl[i]]; if (ok) seen[sl[i]] = true; }
            if (ok) for (int i = 0; i < NSPELL; ++i) np.slot[i] = sl[i];
        }
        else if (k.rfind("gear", 0) == 0 && k.size() == 5) { int i = k[4] - '0'; items::Item it; if (i >= 0 && i < items::NGEAR && items::Parse(line.substr(eq + 1), it) && (it.Empty() || it.slot == i)) np.gear[i] = it; }
        else if (k.rfind("bag", 0) == 0 && k.size() == 4) { int i = k[3] - '0'; items::Item it; if (i >= 0 && i < items::NBAG && items::Parse(line.substr(eq + 1), it)) np.bag[i] = it; }
        else if (k == "tree") { std::string v = line.substr(eq + 1); for (int i = 0; i < skills::NSKILL && i < (int)v.size(); ++i) np.tree[i] = (uint8_t)std::clamp(v[i] - '0', 0, skills::NODES[i].maxRank); }
        else if (k.rfind("spell", 0) == 0 && k.size() == 6) { int i = k[5] - '0'; if (i >= 0 && i < NSPELL) np.spellRank[i] = std::clamp((int)v, 0, SPELL_MAX_RANK); }
    }
    if (f.bad() || ver != SAVE_VERSION) return false;
    // Commit only after validation so rejected files cannot alter the current run.
    kills = savedKills;
    pl = np;
    RecalcBonus();
    pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana(); pl.stamina = pl.st.MaxStamina();
    runSeed = seed; lostXp = 0; msgT = 0; restDepth = std::min(rest, d);
    throne={};
    EnterDepth(d);
    if (terrace && d==9) EnterThroneTerrace();
    state = State::Playing;
    Notice(TextFormat("Loaded slot %d", s + 1), { 255, 200, 120, 255 });
    return true;
}

void Game::OpenSlots(bool saving) {
    RefreshSlots();
    slotSaving = saving; slotConfirm = -1; slotDelete = -1; slotFlash = 0;
    if (slotSel < 0 || slotSel >= NSLOT) slotSel = 0;
    if (!saving && !slots[slotSel].used) for (int s = 0; s < NSLOT; ++s) if (slots[s].used) { slotSel = s; break; }
    slotReturn = state;
    state = State::Slots;
}

void Game::UpdateSlots(float dt) {
    slotFlash = std::max(0.0f, slotFlash - dt);
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_BACKSPACE)) { state = slotReturn; SfxUi("ui_back", 0.6f); return; }
    const int prevSel = slotSel;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { slotSel = (slotSel + NSLOT - 1) % NSLOT; slotConfirm = -1; }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { slotSel = (slotSel + 1) % NSLOT; slotConfirm = -1; }
    for (int k = 0; k < NSLOT; ++k) if (IsKeyPressed(KEY_ONE + k)) { slotSel = k; slotConfirm = -1; }
    bool act = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_F) || IsKeyPressed(KEY_SPACE);
    Vector2 m = VMouse();
    for (int i = 0; i < NSLOT; ++i)
        if (CheckCollisionPointRec(m, SlotRect(i))) {
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) { if (slotSel != i) slotConfirm = -1; slotSel = i; act = true; }
        }
    if (slotSel != prevSel) { SfxUi("ui_move", 0.6f); slotDelete = -1; }
    // X / Delete / right-click: delete the selected save (press twice to confirm)
    bool del = IsKeyPressed(KEY_X) || IsKeyPressed(KEY_DELETE);
    for (int i = 0; i < NSLOT; ++i) if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && CheckCollisionPointRec(m, SlotRect(i))) { if (slotSel != i) slotDelete = -1; slotSel = i; del = true; }
    if (del) {
        if (!slots[slotSel].used) { slotFlash = 0.4f; SfxUi("ui_error", 0.6f); return; }
        if (slotDelete != slotSel) { slotDelete = slotSel; slotConfirm = -1; SfxUi("ui_error", 0.5f); return; }
        std::remove(SlotPath(slotSel).c_str());
        slotDelete = -1; RefreshSlots(); SfxUi("shatter", 0.5f, 1.3f);
        return;
    }
    if (act) slotDelete = -1;
    if (!act) return;
    if (slotSaving) {
        if (slots[slotSel].used && slotConfirm != slotSel) { slotConfirm = slotSel; SfxUi("ui_error", 0.5f); return; }   // overwrite needs a second press
        if (SaveSlot(slotSel)) { SfxUi("ui_ok", 0.8f); Notice(TextFormat("Saved to slot %d", slotSel + 1), { 255, 200, 120, 255 }); state = State::Playing; }
        else Notice("Could not write the save file", { 255, 90, 90, 255 });
        slotConfirm = -1;
    } else {
        if (!slots[slotSel].used) { slotFlash = 0.4f; SfxUi("ui_error", 0.6f); return; }
        if (!LoadSlot(slotSel)) { slotFlash = 0.4f; SfxUi("ui_error", 0.6f); } else SfxUi("ui_ok", 0.8f);
    }
}

void Game::DrawSlots() {
    const Color gold = { 214, 176, 104, 255 }, ink = { 18, 16, 24, 240 }, text = { 226, 222, 210, 255 }, mute = { 150, 146, 150, 255 };
    DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 150 });
    const char* title = slotSaving ? "REST & SAVE" : "LOAD GAME";
    DrawRectangle(VW / 2 - 166, 64, 332, 274, ink);
    DrawRectangleLines(VW / 2 - 166, 64, 332, 274, gold);
    ui::Text(title, VW / 2 - ui::Measure(title, 20) / 2, 76, 20, gold);
    if (slotSaving) {
        const char* sub = "The fire restores you. Choose a slot.";
        ui::Text(sub, VW / 2 - ui::Measure(sub, 10) / 2, 97, 10, mute);
    }
    for (int i = 0; i < NSLOT; ++i) {
        Rectangle r = SlotRect(i);
        const bool sel = i == slotSel;
        const SlotInfo& si = slots[i];
        DrawRectangleRec(r, sel ? Color{ 60, 46, 30, 255 } : Color{ 32, 28, 36, 255 });
        DrawRectangleLinesEx(r, 1, sel ? gold : Color{ 80, 72, 70, 255 });
        if (sel && slotFlash > 0) DrawRectangleRec(r, { 255, 60, 60, (unsigned char)(200 * slotFlash) });
        ui::Text(TextFormat("SLOT %d", i + 1), (int)r.x + 10, (int)r.y + 7, 10, sel ? gold : mute);
        if (si.used) {
            ui::Text(TextFormat("Level %d   Depth %d   %d kills", si.level, si.depth, si.kills), (int)r.x + 10, (int)r.y + 22, 10, text);
            ui::Text(si.when.c_str(), (int)(r.x + r.width) - ui::Measure(si.when.c_str(), 10) - 10, (int)r.y + 7, 10, mute);
        } else ui::Text("- empty -", (int)r.x + 10, (int)r.y + 22, 10, mute);
        if (sel && slotDelete == i)
            ui::Text("Delete this save? Press X again", (int)(r.x + r.width) - ui::Measure("Delete this save? Press X again", 10) - 10, (int)r.y + 22, 10, { 255, 90, 80, 255 });
        else if (sel && slotSaving && slotConfirm == i)
            ui::Text("Overwrite? Press again", (int)(r.x + r.width) - ui::Measure("Overwrite? Press again", 10) - 10, (int)r.y + 22, 10, { 255, 140, 90, 255 });
    }
    const char* help1 = slotSaving ? "UP/DOWN or 1-3 choose      ENTER / F save" : "UP/DOWN or 1-3 choose      ENTER load";   // two lines: fits inside the panel
    const char* help2 = "X delete      ESC back";
    ui::Text(help1, VW / 2 - ui::Measure(help1, 10) / 2, 306, 10, mute);
    ui::Text(help2, VW / 2 - ui::Measure(help2, 10) / 2, 320, 10, mute);
}

bool Game::TestSaveLoad() {                                       // self-test: save a modified hero to a scratch slot, reload it
    StartRun();
    EnterDepth(3);
    pl.level = 7; pl.xp = 123; pl.st.str = 9; pl.st.agi = 8; pl.spellRank[SP_FROST] = 2; pl.attrPoints = 4; pl.slot[0] = 2; pl.slot[2] = 0;
    const uint32_t seed = runSeed;
    const int s = 9;                                               // slot10.sav: never one of the player's 3 slots
    if (!SaveSlot(s)) return false;
    pl = Player{}; runSeed = 77; EnterDepth(1);
    bool ok = LoadSlot(s) && runSeed == seed && depth == 3 && pl.level == 7 && pl.xp == 123 && pl.st.str == 9 && pl.st.agi == 8 &&
              pl.spellRank[SP_FROST] == 2 && pl.attrPoints == 4 && pl.slot[0] == 2 && pl.slot[2] == 0 && pl.hp == pl.st.MaxHp() && state == State::Playing;
    // A failed load must leave the active run intact, even after reading kills.
    kills = 42;
    const float oldX = pl.box.x;
    for (int version : { 0, SAVE_VERSION + 1 }) {
        { std::ofstream bad(SlotPath(s), std::ios::trunc);
          bad << "kills=999\nversion=" << version << "\nlevel=2\ndepth=1\nseed=77\n"; }
        const bool rejected = !LoadSlot(s);
        ok = rejected && kills == 42 && runSeed == seed && depth == 3 && pl.level == 7 &&
             pl.xp == 123 && pl.box.x == oldX && state == State::Playing && ok;
    }
    std::remove(SlotPath(s).c_str());
    return ok;
}

bool Game::TestLava() {                                           // self-test: stepping into a cave lava flow burns and throws the hero back out
    StartRun();
    for (int d = 4; d <= 6 && lvl.lava.empty(); ++d) for (uint32_t k = 0; k < 40 && lvl.lava.empty(); ++k) { runSeed = 1000 + k; EnterDepth(d); }
    if (lvl.lava.empty()) return false;
    const auto lv = lvl.lava[0];
    const float T = (float)world::TILE;
    enemies.clear();
    pl.box.x = (lv.x0 + 0.5f) * T; pl.box.y = (lv.row + 1) * T - pl.box.h - 1; pl.vel = {}; pl.invuln = 0;
    const float hp0 = pl.hp;
    Input none{}; forcedInput = &none;
    for (int i = 0; i < 3; ++i) UpdatePlayer(1.0f / 60);
    forcedInput = nullptr;
    const float cx = pl.box.x + pl.box.w / 2;
    const bool out = cx < lv.x0 * T || cx > (lv.x1 + 1) * T;
    return pl.hp < hp0 - pl.st.MaxHp() * 0.2f && out && pl.burnT > 0;
}

bool Game::TestLairClimb() {                                     // self-test: from the top sinkhole ledge (under the bridge) a jump reaches the bridge
    StartRun(); EnterDepth(4);
    if (!lvl.lair.on) return false;
    const float T = (float)world::TILE;
    enemies.clear();
    pl.box.x = (lvl.lair.x0 + 1) * T; pl.box.y = (lvl.lair.bankRow + 3) * T - pl.box.h - 1; pl.vel = {}; pl.onGround = true;
    Input in{}; forcedInput = &in;
    for (int i = 0; i < 90; ++i) { in.jumpP = i == 2; in.jumpH = i >= 2 && i < 40; UpdatePlayer(1.0f / 60); }
    forcedInput = nullptr;
    return pl.onGround && std::fabs(pl.box.y + pl.box.h - lvl.lair.bankRow * T) < 2;
}

bool Game::TestFireWeapons() {                                  // self-test: the Flame Blade and fire arrows set enemies alight; X-less ammo use
    StartRun(); enemies.clear();
    pl.swordTier = 1; pl.fireArrowCap = pl.fireArrows = 30; pl.facing = 1;
    SpawnWolf(pl.box.x + pl.box.w + 12, threat);
    if (enemies.empty()) return false;
    Enemy& w = enemies.back();
    w.box.x = pl.box.x + pl.box.w + 6; w.box.y = pl.box.y + pl.box.h - w.box.h; w.hp = w.maxHp = 5000;
    Input in{}; forcedInput = &in;
    for (int i = 0; i < 30; ++i) { in.attack = i == 0; UpdatePlayer(1.0f / 60); }
    forcedInput = nullptr;
    const bool swordBurn = w.burnT > 0;
    w.burnT = 0;
    Arrow a; a.pos = { w.box.x + w.box.w / 2, w.box.y + w.box.h / 2 }; a.vel = { 300, 0 }; a.dmg = 5; a.fire = true; arrows.push_back(a);
    UpdateProjectiles(1.0f / 60);
    const bool arrowBurn = enemies.back().burnT > 0;
    pl.fireArrows = 3; GiveFireArrows(50, 10);                     // a bundle never overfills the quiver
    return swordBurn && arrowBurn && pl.fireArrows == 30;
}

bool Game::TestGolem() {                                          // self-test: the lair golem wakes, attacks, and is armoured until its core is exposed
    StartRun(); EnterDepth(4);
    if (!lvl.lair.on) return false;
    DebugAtLair(1);
    Enemy* gol = nullptr;
    for (auto& e : enemies) if (e.kind == 4) gol = &e;
    if (!gol) return false;
    const float hp0 = pl.hp;
    Input none{}; forcedInput = &none;
    bool sawShock = false, hurt = false;
    for (int i = 0; i < 60 * 8 && state == State::Playing; ++i) { const float before = pl.hp; Update(1.0f / 60); hurt = hurt || pl.hp < before; pl.hp = pl.st.MaxHp(); sawShock = sawShock || !shocks.empty(); }
    forcedInput = nullptr;
    gol = nullptr;
    for (auto& e : enemies) if (e.kind == 4) gol = &e;
    if (std::getenv("GOLEM_DEBUG")) std::printf("gol %d home %d hp %.0f/%.0f plhp %.0f->%.0f shock %d state %d\n", gol != nullptr, gol ? gol->home : -1, gol ? gol->hp : 0, gol ? gol->maxHp : 0, hp0, (float)hurt, sawShock, (int)state);
    if (!gol || gol->home != 1 || !hurt) return false;
    gol->bt = 0; float h = gol->hp; DamageEnemy(*gol, 100, false, 1, false); const float armoured = h - gol->hp;
    gol->bt = 1; h = gol->hp; DamageEnemy(*gol, 100, false, 1, false); const float open = h - gol->hp;
    if (std::getenv("GOLEM_DEBUG")) std::printf("armoured %.1f open %.1f\n", armoured, open);
    return armoured < 40 && open > 100 && sawShock;
}

bool Game::TestBranchDrop() {                                      // self-test: Down on a branch -> hang below it -> Down again -> fall through
    StartRun();
    const float T = (float)world::TILE;
    int bx = -1, by = -1;
    for (int x = 2; x < lvl.w - 2 && bx < 0; ++x) for (int y = 2; y < lvl.h - 3; ++y)
        if (lvl.At(x, y) == world::Platform && lvl.At(x, y + 1) == world::Empty && lvl.At(x, y + 2) != world::Solid && lvl.At(x, y - 1) == world::Empty && lvl.At(x, y - 2) == world::Empty) { bx = x; by = y; break; }
    if (bx < 0) return false;
    enemies.clear();
    pl.box.x = bx * T + T / 2 - pl.box.w / 2; pl.box.y = by * T - pl.box.h; pl.vel = {}; pl.onGround = true; pl.stamina = pl.st.MaxStamina();
    Input none{}; forcedInput = &none;
    UpdatePlayer(1.0f / 60);
    Input down{}; down.down = true; down.downP = true;
    forcedInput = &down; UpdatePlayer(1.0f / 60);
    bool hung = pl.hanging && pl.hangUnder;
    forcedInput = &none; for (int i = 0; i < 10; ++i) UpdatePlayer(1.0f / 60);
    bool stillHung = pl.hanging;
    forcedInput = &down; UpdatePlayer(1.0f / 60);
    forcedInput = &none; for (int i = 0; i < 40; ++i) UpdatePlayer(1.0f / 60);
    forcedInput = nullptr;
    return hung && stillHung && !pl.hanging && pl.box.y > by * T + 4;
}

// ---- the fallen adventurer: placed in the lowest walkable spot of the depth (a dip, the bottom of a slope), away from
//      the start, the exit, pits and climbing trees, half hidden in the undergrowth
void Game::PlaceRemains() {
    remainsOk = false; remainsFound = false; releaseT = -1;
    const float T = (float)world::TILE;
    int best = -1, bestRow = -1;
    rpg::Rng r(runSeed * 31u + (uint32_t)depth * 977u);
    for (int x = lvl.apron + 14; x < lvl.w - (world::Ruins(depth) ? 30 : 14); ++x) {
        bool ok = true;
        for (int k = -2; k <= 2 && ok; ++k) ok = lvl.surf[x + k] >= 0 && std::abs(lvl.surf[x + k] - lvl.surf[x]) <= 1 && !lvl.IsLava(x + k) && !lvl.InLair(x + k);   // flat-ish, no pit edge, no lava
        for (const auto& c : lvl.climbs) if (std::abs(c.cx - x) < 6) ok = false;
        if (!ok || std::fabs(x * T - campfire.x) < 10 * T || std::fabs(x * T - lvl.exit.x) < 8 * T) continue;
        bool platAbove = false;                                    // keep the spot open above (the player has to get there)
        for (int y = lvl.surf[x] - 3; y < lvl.surf[x]; ++y) if (lvl.At(x, y) != world::Empty) platAbove = true;
        if (platAbove) continue;
        int row = lvl.surf[x];
        if (row > bestRow || (row == bestRow && r.Chance(0.15f))) { bestRow = row; best = x; }
    }
    if (best < 0) return;
    remains = { best * T + 16, bestRow * T };
    remainsFacing = r.Chance(0.5f) ? 1.0f : -1.0f;
    remainsOk = true;
}

bool Game::NearRemains() const {
    if (!remainsOk || remainsFound) return false;
    const float cx = pl.box.x + pl.box.w / 2;
    return std::fabs(cx - remains.x) < 44 && std::fabs(pl.box.y + pl.box.h - remains.y) < 24 && pl.onGround;
}

void Game::SearchRemains() {
    remainsFound = true;
    const world::Vec at = { remains.x, remains.y - 14 };
    SfxUi("coins", 0.8f); SfxUi("ui_open", 0.5f);
    releaseT = 0;                                                  // the soul is released (scene: R3DSoul.cpp)
    Sfx("soul_chime", remains, 0.9f);
    if (!Blessed()) blessDepth = depth;                            // shown once the soul is gone (Update)
    const int xp = 50 + 35 * depth;
    for (int k = 0; k < 6; ++k) { Orb o; o.pos = at; o.vel = { rng.Float(-130, 130), rng.Float(-300, -160) }; o.xp = xp / 6; orbs.push_back(o); }
    // one keepsake: a spell scroll (new spell, or a rank the hero's level allows), else an attribute point, else restoration
    if (rng.Chance(unlockFire ? 0.4f : 0.25f)) {                  // the adventurer's quiver of fire arrows
        const bool had = pl.fireArrowCap >= 30;
        GiveFireArrows(30, 30);
        Notice(had ? "You search the fallen adventurer... fire arrows: your quiver is full again" : "You search the fallen adventurer... a quiver of FIRE ARROWS!  [X] on/off", Color{ 255, 140, 50, 255 });
        Burst(at, { 255, 140, 50, 255 }, 26, 170);
        return;
    }
    const size_t before = scrolls.size();
    if (rng.Chance(0.55f)) DropScroll({ at.x, at.y - 6 }, -1, true);
    if (scrolls.size() > before) Notice("You search the fallen adventurer... a spell scroll!", SPELLS[scrolls.back().spell].col);
    else if (rng.Chance(0.6f)) { pl.attrPoints += 1; Notice(TextFormat("You search the fallen adventurer... an old charm: +1 attribute point  [%s]", ctl::Key(ctl::A_CHAR).c_str()), { 255, 220, 120, 255 }); }
    else {
        pl.hp = pl.st.MaxHp(); pl.mana = pl.st.MaxMana();
        Orb h; h.pos = at; h.vel = { 0, -240 }; h.heal = true; orbs.push_back(h);
        DropItem({ at.x, at.y - 10 }, items::R_MAGIC, 2.0f);
        Notice("You search the fallen adventurer... a healing draught", { 140, 255, 160, 255 });
    }
    Burst(at, { 255, 214, 110, 255 }, 26, 170);
}

// ---- volume settings: kept in <exe dir>/settings.cfg; edited in the pause menu (and on the title screen)
void Game::LoadSettings() {
    std::ifstream f(std::string(GetApplicationDirectory()) + "settings.cfg");
    std::string line;
    const char* keys[4] = { "master", "music", "effects", "ambience" };
    while (std::getline(f, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq);
        float v = std::strtof(line.c_str() + eq + 1, nullptr);
        for (int i = 0; i < 4; ++i) if (k == keys[i]) vol[i] = std::clamp(v, 0.0f, 1.0f);
        if (k == "muted") muted = v > 0.5f;
        if (k == "displayMode" && (line.substr(eq+1)=="1" || line.substr(eq+1)=="2"))
            displayMode=line[eq+1]=='1' ? DisplayMode::Fullscreen : DisplayMode::Borderless;
        if (k == "windowSize" || k == "fullscreenSize") {
            int w=0,h=0; char extra;
            if (std::sscanf(line.c_str()+eq+1,"%5dx%5d%c",&w,&h,&extra)==2 && w>=320 && h>=200 && w<=16384 && h<=16384) {
                if(k=="windowSize"){ windowWidth=w; windowHeight=h; }
                else { fullWidth=w; fullHeight=h; }
            }
        }
        if (k == "quality") gfxQuality = std::clamp((int)v, 0, 2);
        if (k == "unlockBlade") unlockBlade = v > 0.5f;
        if (k == "codex") codex = (uint8_t)std::clamp((int)v, 0, 255);
        if (k == "unlockFire") unlockFire = v > 0.5f;
        if (k == "bind") ctl::Parse(line.substr(eq + 1));
    }
}

void Game::SaveSettings() {
    std::ofstream f(std::string(GetApplicationDirectory()) + "settings.cfg", std::ios::trunc);
    f << "master=" << vol[0] << "\nmusic=" << vol[1] << "\neffects=" << vol[2] << "\nambience=" << vol[3] << "\nmuted=" << (muted ? 1 : 0) << "\nquality=" << gfxQuality << "\ndisplayMode=" << (int)(debugDisplay ? userDisplayMode : displayMode) << "\nwindowSize=" << (debugDisplay ? userWinW : windowWidth) << "x" << (debugDisplay ? userWinH : windowHeight) << "\nfullscreenSize=" << (debugDisplay ? userFullW : fullWidth) << "x" << (debugDisplay ? userFullH : fullHeight) << "\nunlockBlade=" << (unlockBlade ? 1 : 0) << "\nunlockFire=" << (unlockFire ? 1 : 0) << "\ncodex=" << (int)codex << "\nbind=" << ctl::Serialize() << "\n";
}

namespace { Rectangle VolBar(int i, float y) { return { VW / 2.0f - 10, y + 16.0f + i * 15, 120, 9 }; } }

void Game::UpdateVolumeMenu() {
    bool changed = false;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { volSel = (volSel + 6) % 7; SfxUi("ui_move", 0.6f); }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { volSel = (volSel + 1) % 7; SfxUi("ui_move", 0.6f); }
    const float menuY=state==State::Title ? 170.0f : 204.0f;
    const Vector2 mouse=VMouse();
    bool clicked=false;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        for(int i=0;i<7;++i) {
            const Rectangle row=VolBar(i,menuY);
            if(CheckCollisionPointRec(mouse,{row.x,row.y-3,row.width,row.height+6})) {
                volSel=i; clicked=true; break;
            }
        }
    }
    if(volSel>=5) {
        int step=(IsKeyPressed(KEY_LEFT)||IsKeyPressed(KEY_A)) ? -1 :
                 (IsKeyPressed(KEY_RIGHT)||IsKeyPressed(KEY_D)) ? 1 : 0;
        const Rectangle row=VolBar(volSel,menuY);
        if(clicked) step=mouse.x<row.x+row.width/2 ? -1 : 1;
        if(step && volSel==5) ChangeDisplayMode(static_cast<DisplayMode>(((int)displayMode+3+step)%3));
        if(step && volSel==6) StepResolution(step);
        if(IsKeyPressed(KEY_M)) { muted=!muted; SaveSettings(); }
        return;
    }
    if (volSel == 4) {                                            // graphics quality row
        int d = (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) ? -1 : (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) ? 1 : 0;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Vector2 m = VMouse(); const float y = state == State::Title ? 170.0f : 204.0f;
            Rectangle rr = VolBar(4, y);
            if (CheckCollisionPointRec(m, { rr.x, rr.y - 3, rr.width, rr.height + 6 })) gfxQuality = std::clamp((int)((m.x - rr.x) / (rr.width / 3)), 0, 2), d = 0, SaveSettings();
        }
        if (d) { gfxQuality = std::clamp(gfxQuality + d, 0, 2); SfxUi("ui_move", 0.7f); SaveSettings(); }
        if (IsKeyPressed(KEY_M)) { muted = !muted; SaveSettings(); }
        return;
    }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A) || IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)) { vol[volSel] = std::max(0.0f, std::round(vol[volSel] * 10 - 1) / 10); changed = true; }
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D) || IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)) { vol[volSel] = std::min(1.0f, std::round(vol[volSel] * 10 + 1) / 10); changed = true; }
    if (IsKeyPressed(KEY_M)) { muted = !muted; changed = true; }
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {                  // click / drag on a bar
        Vector2 m = VMouse();
        const float y = state == State::Title ? 170.0f : 204.0f;
        for (int i = 0; i < 4; ++i) {
            Rectangle r = VolBar(i, y);
            if (m.y >= r.y - 3 && m.y <= r.y + r.height + 3 && m.x >= r.x - 6 && m.x <= r.x + r.width + 6) {
                volSel = i; float v = std::clamp((m.x - r.x) / r.width, 0.0f, 1.0f);
                if (std::fabs(v - vol[i]) > 0.005f) { vol[i] = v; changed = true; }
            }
        }
    }
    if (changed) { if (volSel != 0 || !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) SfxUi("ui_move", 0.7f); SaveSettings(); }
}

void Game::DrawVolumeMenu(float y) {
    const char* names[4] = { "Master", "Music", "Effects", "Ambience" };
    const char* head = muted ? "SETTINGS  (sound muted)" : "SETTINGS";
    ui::Text(head, VW / 2 - ui::Measure(head, 10) / 2, (int)y, 10, { 214, 176, 104, 255 });
    for (int i = 0; i < 4; ++i) {
        Rectangle r = VolBar(i, y);
        const bool sel = i == volSel;
        ui::Text(names[i], (int)r.x - 12 - ui::Measure(names[i], 10), (int)r.y - 1, 10, sel ? Color{ 255, 230, 160, 255 } : Color{ 170, 170, 180, 255 });
        DrawRectangleRec(r, { 40, 40, 50, 220 });
        DrawRectangle((int)r.x, (int)r.y, (int)(r.width * vol[i]), (int)r.height, muted ? Color{ 90, 90, 100, 255 } : sel ? Color{ 150, 200, 255, 255 } : Color{ 100, 140, 200, 255 });
        if (sel) DrawRectangleLinesEx({ r.x - 2, r.y - 2, r.width + 4, r.height + 4 }, 1, { 255, 230, 160, 255 });
        ui::Text(TextFormat("%d%%", (int)std::lround(vol[i] * 100)), (int)(r.x + r.width + 8), (int)r.y - 1, 10, { 200, 200, 210, 255 });
    }
    {                                                             // graphics quality row: Low / High / Ultra
        Rectangle r = VolBar(4, y);
        const bool sel = volSel == 4;
        ui::Text("Graphics", (int)r.x - 12 - ui::Measure("Graphics", 10), (int)r.y - 1, 10, sel ? Color{ 255, 230, 160, 255 } : Color{ 170, 170, 180, 255 });
        const char* q[3] = { "Low", "High", "Ultra" };
        for (int i = 0; i < 3; ++i) {
            Rectangle c = { r.x + i * r.width / 3 + 1, r.y - 2, r.width / 3 - 2, r.height + 4 };
            DrawRectangleRec(c, i == gfxQuality ? (sel ? Color{ 150, 200, 255, 255 } : Color{ 100, 140, 200, 255 }) : Color{ 40, 40, 50, 220 });
            ui::Text(q[i], (int)(c.x + c.width / 2 - ui::Measure(q[i], 10) / 2.0f), (int)c.y + 1, 10, i == gfxQuality ? Color{ 20, 24, 34, 255 } : Color{ 170, 170, 180, 255 });
        }
        if (sel) DrawRectangleLinesEx({ r.x - 2, r.y - 4, r.width + 4, r.height + 8 }, 1, { 255, 230, 160, 255 });
        const char* qd[3] = { "fastest", "sharp", "sharpest" };
        ui::Text(qd[gfxQuality], (int)(r.x + r.width + 8), (int)r.y - 1, 10, { 200, 200, 210, 255 });
    }
    const char* modes[]={"Windowed","Fullscreen","Borderless"};
    for(int i=5;i<=6;++i) {
        const Rectangle r=VolBar(i,y);
        const bool desktop=false;
        const Color ink=i==volSel ? Color{255,230,160,255} : LIGHTGRAY;
        const char* label=i==5 ? "Window mode" : "Resolution";
        const bool full=displayMode!=DisplayMode::Windowed;
        const int rw=full && fullWidth>0 ? std::min(fullWidth,GetScreenWidth()) : GetScreenWidth(), rh=full && fullHeight>0 ? std::min(fullHeight,GetScreenHeight()) : GetScreenHeight();
        const char* value=i==5 ? modes[(int)displayMode] : TextFormat("%d x %d%s",rw,rh,full && rw==GetScreenWidth() && rh==GetScreenHeight() ? "  (native)" : "");
        ui::Text(label,(int)r.x-12-ui::Measure(label,10),(int)r.y-1,10,ink);
        DrawRectangleRec({r.x,r.y-2,r.width,r.height+4},{40,40,50,220});
        ui::Text(value,(int)(r.x+(r.width-ui::Measure(value,10))/2),(int)r.y-1,10,ink);
        if(desktop) ui::Text("Desktop",(int)(r.x+r.width+8),(int)r.y-1,10,GRAY);
        else {
            ui::Text("<",(int)r.x+4,(int)r.y-1,10,ink);
            ui::Text(">",(int)(r.x+r.width-12),(int)r.y-1,10,ink);
        }
        if(i==volSel) DrawRectangleLinesEx({r.x-2,r.y-4,r.width+4,r.height+8},1,ink);
    }
    const char* hint = "UP/DOWN choose    LEFT/RIGHT adjust    M mute    F11 toggle window";
    ui::Text(hint, VW / 2 - ui::Measure(hint, 10) / 2, (int)y + 123, 10, { 140, 140, 150, 255 });
}
