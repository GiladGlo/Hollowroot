// Hollowroot's headless regression checks. Invoked by --selftest.
#include "SelfTest.h"
#include "Game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

int SelfTest() {
    int fails = 0;
    auto check = [&](bool ok, const char* what) { std::printf("[%s] %s\n", ok ? " OK " : "FAIL", what); if (!ok) ++fails; };
    check(kinganim::TestAuthored(), "Authored King: shared sword grip, fixed limb lengths, and planted turn steps");
    check(kinganim::Test(), "Hollow King rig: connected ankles, fixed leg lengths, sword grip and blade floor clearance");
    { Game kg; check(kg.TestHollowKing(), "Hollow King: phase gates, ward, sentinels, attacks, terrace collapse, victory and checkpoint"); }
    check(rpg::XpToNext(1) == 100, "XP L1->2 = 100");
    { Game rg; check(rg.TestRestart(), "Restart: clears combat and movement state, preserves progression"); }
    { Game lg; check(lg.TestLineOfSight(), "Line of sight: spells and shots don't pass through branches / platforms"); }
    { Game ng; check(ng.TestNewGame(), "New game from the title: level 1, depth 1, no spells / skills / campfire"); }
    { Game pg; check(pg.TestPitDrops(), "Pit: an enemy knocked into a pit dies at the lip and its drops can be picked up"); }
    { Game sb; check(sb.TestStartBarrier(), "Start: the road carries on to the left, the barrier stops the hero"); }
    { Game lc; check(lc.TestLavaCross(), "Lava: a spider chasing the hero jumps across a lava flow"); }
    { Game ll; check(ll.TestLairLedge(), "Lair: the ledge over the golem crumbles under a hero who stays, regrows after the golem dies"); }
    { Game lq; check(lq.TestLairQuiet(), "Lair: going down to the golem clears other enemies and holds the waves"); }
    { Game rf; check(rf.TestRangeFalloff(), "Range: arrows weaken past half range (full draw reaches further); goblins walk into range"); }
    { Game wl; check(wl.TestWizardLevit(), "Wizard: levitates up to a hero on a higher lane; ward soaks spell damage"); }
    { Game ig; check(ig.TestItems(), "Gear + skill tree: rolls, save strings, equip / swap / salvage, tier gates, bonuses"); }
    { Game bg; check(bg.TestBranchDrop(), "Branch: Down hangs below it, Down again drops through"); }
    { Game gg; check(gg.TestGolem(), "Golem: wakes when the hero lands, slams shockwaves, armoured until its core is exposed"); }
    { Game lc; check(lc.TestLairClimb(), "Lair: a jump from the top ledge goes up through the bridge and lands on it"); }
    { Game fw; check(fw.TestFireWeapons(), "Weapons: Flame Blade and fire arrows set enemies alight"); }
    { Game lg; check(lg.TestLava(), "Lava: burns a quarter of max HP and throws the hero back onto the bank"); }
    { Game sg; check(sg.TestSaveLoad(), "Save game: round-trip progression and reject unsupported versions without changing the run"); }
    { Game bg; check(bg.TestBowTurn(), "Bow: turning while drawing swings the aim round; the arrow flies the new way"); }
    { Game lg; check(lg.TestLedgeGrab(), "Ledge grab: hang while falling past a branch, jump pulls up onto it"); }
    for (int st = 1; st <= 2; ++st) { Game gs; check(gs.TestGoblinStep(st), TextFormat("Archer goblin hops up a %d-tile step toward a hero on higher ground", st)); }
    check(rpg::XpToNext(10) == 3981, "XP L10->11 = 3981");
    check(rpg::XpToNext(30) == 23088, "XP L30->31 = 23088");
    check(rpg::Threat(1, 1) == 1 && rpg::Threat(6, 18) == 6 && rpg::Threat(12, 40) == 14, "Threat table");
    check(rpg::WaveSize(1) == 4 && rpg::WaveSize(6) == 12 && rpg::WaveSize(14) == 24, "Wave sizes");
    check(std::fabs(rpg::EvolvedChance(14) - 0.70f) < 1e-4f && std::fabs(rpg::EliteChance(14) - 0.25f) < 1e-4f, "Chance caps");
    check(rpg::Stats{}.MaxHp() == 100 && rpg::Stats{}.MaxMana() == 50, "Base HP 100 / mana 50");

    int levels = 0, bad = 0;
    for (int depth = 1; depth <= 12; ++depth)
        for (uint32_t seed = 1; seed <= 100; ++seed) {
            world::Level L = world::Generate(seed * 7777u, depth);
            const char* why = "";
            ++levels;
            if (!world::Validate(L, &why)) { ++bad; std::printf("  bad level depth %d seed %u: %s\n", depth, seed, why); }
        }
    {   // wooden platforms: solid from below, landable from above
        world::Level L;
        L.w = 10; L.h = 10; L.tiles.assign(100, world::Empty); L.surf.assign(10, 9);
        for (int x = 0; x < 10; ++x) L.tiles[9 * 10 + x] = world::Solid;
        for (int x = 3; x < 7; ++x) L.tiles[5 * 10 + x] = world::Platform;      // planks at row 5 (y 160..169 px)
        world::Box b{ 150, 9 * 32.0f - 38, 18, 38 };                             // standing on the floor under the planks
        world::Vec v{ 0, -635 };
        bool g = false;
        for (int i = 0; i < 40; ++i) { v.y = std::min(v.y + 1800 / 60.0f, 900.0f); world::MoveAndCollide(L, b, v, 1 / 60.0f, g, false); }
        check(b.y >= 5 * 32 + 9 - 0.01f, "Jumping under a platform bumps the head on the planks");
        world::Box c{ 150, 2 * 32.0f, 18, 38 };
        world::Vec w{ 0, 0 };
        for (int i = 0; i < 60; ++i) { w.y = std::min(w.y + 1800 / 60.0f, 900.0f); world::MoveAndCollide(L, c, w, 1 / 60.0f, g, false); }
        check(g && std::fabs(c.y + c.h - 5 * 32) < 0.01f, "Falling onto a platform lands on top of it");
    }
    char msg[96];
    std::snprintf(msg, sizeof msg, "Level generator: %d/%d levels valid", levels - bad, levels);
    check(bad == 0, msg);
    std::printf("%s (%d failures)\n", fails ? "SELFTEST FAILED" : "SELFTEST PASSED", fails);
    return fails ? 1 : 0;
}
