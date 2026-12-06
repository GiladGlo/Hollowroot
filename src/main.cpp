#include <cstdarg>
// Hollowroot - entry point. `Hollowroot --selftest` runs headless checks (no window).
#include "Game.h"
#include "Audio.h"
#include "Render3D.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#ifdef _WIN32
void ApplyWindowIcon(void* handle);
#endif

// Startup loading screen: drawn between the slow init steps so the window never shows a blank white box.
static bool gLoadShot = false;                                      // test: --loadshot saves the loading screen as loading.png
static void LoadingFrame(const char* step, float k) {
    if (WindowShouldClose()) return;
    const float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight(), s = std::min(sw / VW, sh / VH);
    const float ox = (sw - VW * s) / 2, oy = (sh - VH * s) / 2;
    BeginDrawing();
    ClearBackground({ 10, 9, 14, 255 });
    Camera2D c{}; c.offset = { ox, oy }; c.zoom = s;
    BeginMode2D(c);
    DrawRectangleGradientV(0, 0, VW, VH, { 16, 22, 18, 255 }, { 8, 8, 12, 255 });
    ui::Text("HOLLOWROOT", VW / 2 - ui::Measure("HOLLOWROOT", 40) / 2, 120, 40, { 255, 230, 160, 255 });
    const int bw = 240, bx = VW / 2 - bw / 2, by = 190;
    DrawRectangle(bx, by, bw, 6, { 36, 34, 42, 255 });
    DrawRectangleGradientH(bx, by, (int)(bw * std::clamp(k, 0.0f, 1.0f)), 6, { 120, 90, 40, 255 }, { 255, 210, 110, 255 });
    DrawRectangleLines(bx - 1, by - 1, bw + 2, 8, { 120, 96, 60, 255 });
    ui::Text(step, VW / 2 - ui::Measure(step, 10) / 2, by + 14, 10, { 170, 166, 160, 255 });
    EndMode2D();
    if (gLoadShot && k > 0.7f) {
        rlDrawRenderBatchActive();
        Image im = { rlReadScreenPixels(GetRenderWidth(), GetRenderHeight()), GetRenderWidth(), GetRenderHeight(), 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        ExportImage(im, "loading.png"); UnloadImage(im); gLoadShot = false;
    }
    EndDrawing();
}

static int SelfTest() {
    int fails = 0;
    auto check = [&](bool ok, const char* what) { std::printf("[%s] %s\n", ok ? " OK " : "FAIL", what); if (!ok) ++fails; };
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

// Ask hybrid-graphics laptops/PCs (NVIDIA Optimus, AMD PowerXpress) to run the game on the dedicated GPU
#ifdef _WIN32
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

// Record which GPU / driver OpenGL picked (gpu.txt next to the exe)
static void GpuLog(int level, const char* text, va_list args) {
    char buf[512];
    vsnprintf(buf, sizeof buf, text, args);
    if (std::strstr(buf, "> Vendor") || std::strstr(buf, "> Renderer") || std::strstr(buf, "> Version") || std::strstr(buf, "> GLSL")) {
        static bool first = true;
        if (FILE* f = std::fopen("gpu.txt", first ? "w" : "a")) { std::fprintf(f, "%s\n", buf); std::fclose(f); }
        first = false;
    }
    if (level >= LOG_WARNING) std::fprintf(stderr, "%s\n", buf);
}

int main(int argc, char** argv) {
    bool kingDemo=false;
    for(int i=1;i<argc;++i) {
        if(!std::strcmp(argv[i],"--king-demo-test")) { Game g; return g.TestKingDemo()?0:1; }
        if(!std::strcmp(argv[i],"--king-demo")) kingDemo=true;
    }
    bool shot = false;
    int shotFrame = 150, startDepth = 1;
    bool cavesStart = false;
    bool botMode = false, bake = false, shotBow = false;
    int platK = -1, climbK = -1;
    int bowShots = 0, seqStart = 0, seqStep = 0, seqN = 0, seqFrame = 0;
    int perfFrames = 0, castK = -1, castLead = -1;
    bool levelHash = false;
    bool panelShot = false; int holdBow = -1;
    bool spells = false;
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--spells") == 0) spells = true;   // start with all spells learned
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--selftest") == 0) return SelfTest();
        if (std::strcmp(argv[i], "--balance") == 0) { Game bg; bg.BalanceReport(); return 0; }
        if (std::strcmp(argv[i], "--sim") == 0) {
            int d = 1;
            for (int k = 1; k < argc; ++k) if (std::strcmp(argv[k], "--depth") == 0 && k + 1 < argc) d = std::max(1, std::atoi(argv[k + 1]));
            Game g; g.Init(); g.allSpells = spells; g.Sim(i + 1 < argc ? (float)std::atof(argv[i + 1]) : 120.0f, d); return 0;
        }
        if (std::strcmp(argv[i], "--exittest") == 0 && i + 1 < argc) {   // headless: can the bot leave depth N through its exit?
            int bad = 0;
            for (uint32_t s = 1; s <= 300; ++s) {               // level validity over many seeds
                const char* why = "";
                world::Level L = world::Generate(s * 7919u, std::atoi(argv[i + 1]));
                if (!world::Validate(L, &why)) { ++bad; std::printf("seed %u invalid: %s\n", s, why); }
            }
            for (uint32_t s = 1; s <= 6; ++s) { Game g; g.fixedSeed = s; g.Init(); bad += g.TestExit(std::atoi(argv[i + 1])); }
            return bad;
        }
        if (std::strcmp(argv[i], "--benchdmg") == 0) { Game g; g.fixedSeed = 3; g.Init(); g.BenchWeapons(); return 0; }
        if (std::strcmp(argv[i], "--heavyledge") == 0 && i + 1 < argc) { int bad = 0; for (int k : { 0, 1, 2, 3, 9 }) { Game g; g.fixedSeed = 11; g.Init(); bad += g.TestHeavyLedge(std::atoi(argv[i + 1]), k); } return bad; }
        if (std::strcmp(argv[i], "--heavytest") == 0 && i + 1 < argc) { Game g; g.fixedSeed = 11; g.Init(); g.TestHeavy(std::atoi(argv[i + 1])); return 0; }   // headless: spawn a heavy ahead and trace it
        if (std::strcmp(argv[i], "--bot") == 0) botMode = true;
        if (std::strcmp(argv[i], "--seq") == 0 && i + 2 < argc) { seqStart = std::atoi(argv[i + 1]); seqStep = std::atoi(argv[i + 2]); botMode = true; }   // seq_NNN.png every step frames
        if (std::strcmp(argv[i], "--plat") == 0 && i + 1 < argc) platK = std::atoi(argv[i + 1]);   // with --shot: stand on platform k
        if (std::strcmp(argv[i], "--shot-bow") == 0) { shotBow = true; botMode = true; }   // capture bow_draw.png + bow_flight.png
        if (std::strcmp(argv[i], "--bake") == 0) bake = true;
        if (std::strcmp(argv[i], "--panel") == 0) panelShot = true;
        if (std::strcmp(argv[i], "--holdbow") == 0 && i + 1 < argc) holdBow = std::atoi(argv[i + 1]);   // with --shot: hold the bow for N frames before the capture   // with --shot: open the character page
        if (std::strcmp(argv[i], "--climb") == 0 && i + 1 < argc) climbK = std::atoi(argv[i + 1]);   // with --shot: stand at a climbing tree (0 foot, 1 middle, 2 top)
        if (std::strcmp(argv[i], "--cast") == 0 && i + 1 < argc) castK = std::atoi(argv[i + 1]);
        if (std::strcmp(argv[i], "--lead") == 0 && i + 1 < argc) castLead = std::atoi(argv[i + 1]);   // frames between the cast and the capture; --cast 5 = ground explosion   // with --shot: cast spell N (0-3) just before the capture
        if (std::strcmp(argv[i], "--perf") == 0 && i + 1 < argc) perfFrames = std::atoi(argv[i + 1]);   // bot play N frames, write perf.txt   // write pose-reference sprite sheets to assets/pose_refs
        if (std::strcmp(argv[i], "--caves") == 0) cavesStart = true;     // debug: begin play in the Crystal Caves
        if (std::strcmp(argv[i], "--depth") == 0 && i + 1 < argc) startDepth = std::max(1, std::atoi(argv[i + 1]));
        if (std::strcmp(argv[i], "--shot") == 0) { shot = true; if (i + 1 < argc) shotFrame = std::atoi(argv[i + 1]); if (shotFrame <= 0) shotFrame = 150; }   // play 2.5 s next to a wave, save shot.png, quit
    }

    SetTraceLogCallback(GpuLog);
    bool fullscreen = false, customSize = false;
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--fullscreen") == 0) fullscreen = true;
    bool noVsync = false; int winW = 1280, winH = 720;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--levelhash") == 0) levelHash = true;   // hash level geometry per Build
        if (std::strcmp(argv[i], "--novsync") == 0) noVsync = true;                     // uncapped fps (benchmarking)
        if (std::strcmp(argv[i], "--res") == 0 && i + 2 < argc) { winW = std::max(1,std::atoi(argv[i + 1])); winH = std::max(1,std::atoi(argv[i + 2])); customSize=true; }
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | (noVsync ? 0 : FLAG_VSYNC_HINT) | FLAG_MSAA_4X_HINT);
    InitWindow(winW, winH, "Hollowroot");
    SetExitKey(KEY_NULL);
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--loadshot") == 0) gLoadShot = true;
    ui::Load();                                                     // fonts first: the loading screen uses them
    LoadingFrame("Waking the forest...", 0.05f);
#ifdef _WIN32
    ApplyWindowIcon(GetWindowHandle());
#endif
    SetTargetFPS(noVsync ? 0 : 144);

    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--listmodes") == 0) { void DumpVideoModes(); DumpVideoModes(); CloseWindow(); return 0; }   // test: monitor video modes -> modes.txt
    Game game;
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--seed") == 0) game.fixedSeed = (uint32_t)std::atoi(argv[i + 1]);
    game.Init();
    game.LoadSettings();
    if (argc > 1 && !fullscreen) {                                   // debugging / testing: always a 1280x720 window (or --res), ignoring the saved display mode
        game.debugDisplay = true; game.userDisplayMode = game.displayMode; game.userWinW = game.windowWidth; game.userWinH = game.windowHeight;
        game.userFullW = game.fullWidth; game.userFullH = game.fullHeight;
        game.displayMode = DisplayMode::Windowed; game.windowWidth = winW; game.windowHeight = winH;
        game.ApplyDisplay(DisplayMode::Windowed);
        SetWindowSize(winW, winH);
        for (int i = 1; i + 3 < argc; ++i) if (std::strcmp(argv[i], "--display") == 0) {   // test: --display 1|2 W H  (1 fullscreen, 2 borderless) at game resolution W x H
            game.forceDisplay = true; game.fullWidth = std::atoi(argv[i + 2]); game.fullHeight = std::atoi(argv[i + 3]);
            game.ApplyDisplay(std::atoi(argv[i + 1]) == 1 ? DisplayMode::Fullscreen : DisplayMode::Borderless);
        }
    }
    else {
        if(customSize) { game.windowWidth=winW; game.windowHeight=winH; }
        if(customSize && !fullscreen) game.displayMode=DisplayMode::Windowed;
        else game.ApplyDisplay(fullscreen ? DisplayMode::Borderless : game.displayMode);
    }
    game.allSpells = spells;
    Renderer renderer;
    if (levelHash) renderer.levelHashPath = "levelhash.txt";
    Audio audio;
    LoadingFrame("Growing trees and carving stone...", 0.25f);
    renderer.Init();
    LoadingFrame("Tuning the sounds...", 0.75f);
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--creature-closeup") == 0) renderer.creatureCloseup = true;
    for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--cypress-closeup")==0)renderer.cypressCloseup=true;
    for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--guardian-turn-preview")==0){renderer.guardianTurnPreview=true;renderer.creatureCloseup=true;}
    for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--anatomy-check")==0){bool ok=renderer.CheckRuinsAnatomy();renderer.Unload();CloseWindow();return ok?0:1;}
    for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--golem-check")==0){bool ok=renderer.CheckGolemModels();renderer.Unload();CloseWindow();return ok?0:1;}
    for(int i=1;i<argc;++i)if(std::strcmp(argv[i],"--hawk-check")==0){bool ok=renderer.CheckHawkModels();renderer.Unload();CloseWindow();return ok?0:1;}
    audio.Init();
    LoadingFrame("Building the path...", 0.9f);
    renderer.Warm(game);
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--nort") == 0) renderer.rtFx = false;   // ray-traced-style effects off
    extern bool gWizLevitShot;
    for(int i=1;i+1<argc;++i) if(!std::strcmp(argv[i],"--wizard-check") && std::atoi(argv[i+1])==2) gWizLevitShot=true;
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--heroyaw") == 0) renderer.heroYawOff = (float)std::atof(argv[i + 1]);   // debug: hero model yaw offset
    for(int i=1;i+1<argc;++i) if(!std::strcmp(argv[i],"--wizard-check")) {
        int result=renderer.CheckWizard(game,startDepth,std::atoi(argv[i+1])!=0);
        renderer.Unload(); audio.Unload(); CloseWindow(); return result;
    }
    for(int i=1;i<argc;++i) if(!std::strcmp(argv[i],"--pursuit-check")){
        int result=renderer.CheckPursuit(game,startDepth);
        renderer.Unload(); audio.Unload(); CloseWindow(); return result;
    }
    for(int i=1;i<argc;++i) if(!std::strcmp(argv[i],"--gear-layout-check")){
        int result=renderer.CheckGearLayout(game);
        renderer.Unload(); audio.Unload(); CloseWindow(); return result;
    }
    if (bake) { renderer.BakePoseRefs(game, "assets/pose_refs"); renderer.Unload(); CloseWindow(); return 0; }
    game.bot = botMode;
    if (perfFrames > 0) botMode = true;
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--nobot") == 0) botMode = false;   // e.g. --seq without the bot playing
    game.bot = botMode;
    if (shot || botMode || seqStep > 0) game.DebugStartAtWave(startDepth);
    if (cavesStart) game.DebugJumpRegion();
    for(int i=1;i+1<argc;++i) if(!std::strcmp(argv[i],"--king")) game.DebugKing(std::atoi(argv[i+1]));
    if (platK >= 0) game.DebugWarpToPlatform(platK);
    if (climbK >= 0) game.DebugWarpToClimb(climbK);
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--hang") == 0) game.DebugHang();
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--hangunder") == 0) game.DebugHangUnder();
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--calm") == 0) game.DebugCalm();
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--weapons") == 0) game.DebugWeapons();
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--hp") == 0) game.DebugHp((float)std::atof(argv[i + 1]));   // start at N% health   // Flame Blade + 30 fire arrows
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--wolves") == 0) game.DebugWolves(std::atoi(argv[i + 1]));     // spawn N wolves / spiders ahead
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--atexit") == 0) game.DebugAtExit(std::atoi(argv[i + 1]));   // stand N columns before the exit feature
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--heavy") == 0) game.DebugHeavy(std::atoi(argv[i + 1]));     // spawn a Ruins Deep heavy ahead (5 sentinel, 6 troll)
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--goblins") == 0) game.DebugGoblins(std::atoi(argv[i + 1]));   // spawn N goblins ahead
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--remains") == 0) game.DebugAtRemains(std::atoi(argv[i + 1]));   // stand by the fallen adventurer (1 = search)
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--bowwalk") == 0) { game.debugHoldBow = true; game.debugWalk = true; }   // walk right with the bow drawn
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--pause") == 0) game.DebugPause(std::atoi(argv[i + 1]));   // 0 pause menu, 1 title sound options
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--swapkeys") == 0) game.DebugSwapKeys();
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--console") == 0) { game.consoleOpen = true; game.RunCommand(argv[i + 1]); game.consoleOpen = true; }   // test: open the console and run a command
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--atstart") == 0) game.DebugAtStart();   // stand at the depth's start (left edge)
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--gear") == 0) game.DebugGear(std::atoi(argv[i + 1]));     // fill the gear + N bag items (9+: rare + a legendary)
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--loot") == 0) game.DebugLoot(std::atoi(argv[i + 1]));     // N gear drops ahead
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--panel") == 0) game.DebugPanel(std::atoi(argv[i + 1]));   // open the character screen on tab 0/1/2
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--rank") == 0) game.DebugRanks(std::atoi(argv[i + 1]));     // all spells at rank N (with --spells)
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--fire") == 0) game.DebugAtFire(std::atoi(argv[i + 1]));     // stand at the campfire (1 save menu, 2 load menu)
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--notice") == 0) game.DebugNotice(argv[i + 1]);
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--lava") == 0) game.DebugAtSpan(false, std::atoi(argv[i + 1]));   // stand before the k-th lava flow
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--bridge") == 0) game.DebugAtSpan(true, std::atoi(argv[i + 1]));  // stand before the k-th bridge
    for(int i=1;i+1<argc;++i)if(std::strcmp(argv[i],"--hawk")==0)renderer.DebugHawk(game,std::atoi(argv[i+1]));
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--lair") == 0) game.DebugAtLair(std::atoi(argv[i + 1]));   // 0 bridge, 1 lair floor, 2 + core exposed
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--pit") == 0) game.DebugPit(std::atoi(argv[i + 1]));     // stand at the lip of the k-th pit
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--step") == 0) game.DebugStep(std::atoi(argv[i + 1]));   // stand next to the k-th 2+ row drop
    for(int i=1;i+1<argc;++i)if(std::strcmp(argv[i],"--bridge-center")==0)renderer.DebugBridgeCenter(game,std::atoi(argv[i+1]));
    if(kingDemo) game.BeginKingDemo();
    float demoEnd=0;
    int demoPhase=0;
    bool demoWard=false;
    double perfStart = 0, worst = 0;
    std::string spikes;
    int frame = 0;
    // Watchdog for runs started by ClaudeRunner (working dir ...\claude_run): never sit open waiting for a person.
    // Quits after --maxtime seconds (default 120, 0 = off) or 3 s after the hero dies, and writes exit.txt with the reason.
    const std::string wd = GetWorkingDirectory();
    const bool underRunner = wd.size() >= 10 && wd.compare(wd.size() - 10, 10, "claude_run") == 0;
    float maxTime = underRunner ? 120.0f : 0.0f;
    for (int i = 1; i + 1 < argc; ++i) if (std::strcmp(argv[i], "--maxtime") == 0) maxTime = (float)std::atof(argv[i + 1]);
    const double runStart = GetTime();
    double deadSince = -1;
    const char* exitWhy = "finished";
    while (!WindowShouldClose() && !game.wantQuit) {
        if (maxTime > 0 && GetTime() - runStart > maxTime) { exitWhy = "timeout"; break; }
        if (underRunner) {
            if (game.HeroDead()) { if (deadSince < 0) deadSince = GetTime(); else if (GetTime() - deadSince > 3.0) { exitWhy = "hero died"; break; } }
            else deadSince = -1;
        }
        if (IsKeyPressed(KEY_F11) || ((IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) && IsKeyPressed(KEY_ENTER)))
            game.ChangeDisplayMode(game.displayMode==DisplayMode::Windowed ? DisplayMode::Borderless : DisplayMode::Windowed);
        float dt = std::min(GetFrameTime(), 1.0f / 30.0f);
        game.Update(dt);
        if(kingDemo) {
            if(demoPhase!=game.throne.phase || demoWard!=game.throne.ward) {
                demoPhase=game.throne.phase;demoWard=game.throne.ward;
                if(FILE* f=std::fopen("king_demo_live.txt",demoPhase==1?"w":"a")) {
                    std::fprintf(f,"%.1fs phase %d, ward %d\n",game.throne.clock,demoPhase,demoWard);std::fclose(f);
                }
            }
            if(game.throne.won || game.HeroDead()) {
                if(demoEnd==0) if(FILE* f=std::fopen("king_demo_live.txt","a")) {
                    std::fprintf(f,"%s\n",game.throne.won?"VICTORY":"DEFEAT");std::fclose(f);
                }
                demoEnd+=dt;
                if(demoEnd>8) {game.BeginKingDemo();demoEnd=0;demoPhase=0;}
            }
        }
        audio.Update(game, dt);
        if (shot && castK >= 0 && frame + (castLead >= 0 ? castLead : castK == 0 ? 14 : castK == 3 ? 10 : castK == 4 ? 26 : 4) == shotFrame) {
            if (castK == 5) game.DebugBoom(); else game.DebugCast(castK == 4 ? 0 : castK);   // 4 = firebolt, captured later (impact)
        }
        if (panelShot && frame == shotFrame - 3) game.DebugPanel();
        if (holdBow > 0 && frame == shotFrame - holdBow) game.debugHoldBow = true;
        if (shot && ++frame == shotFrame) renderer.shotPath = "shot.png";
        if (shotBow && bowShots == 0 && game.BowFullyDrawn()) { renderer.shotPath = "bow_draw.png"; bowShots = 1; }
        else if (shotBow && bowShots == 1 && game.ArrowJustFlying()) { renderer.shotPath = "bow_flight.png"; bowShots = 2; }
        std::string seqName;
        if (seqStep > 0 && ++seqFrame >= seqStart && (seqFrame - seqStart) % seqStep == 0) { seqName = TextFormat("seq_%03d.png", seqN++); renderer.shotPath = seqName.c_str(); }
        static std::string userShot;                      // console /shot: full-resolution screenshot (screenshot_NNN.png next to the exe)
        if (game.reqShot) {
            game.reqShot = false;
            for (int k = 0; k < 1000; ++k) { userShot = TextFormat("screenshot_%03d.png", k); if (!FileExists(userShot.c_str())) break; }
            renderer.shotPath = userShot.c_str();
        }
        renderer.Draw(game);
        if (shotBow && bowShots == 2) break;
        static int bowFrames = 0;
        if (shotBow && ++bowFrames > 2400) break;                       // give up after ~40 s (no target to shoot at)
        if (seqStep > 0 && seqN >= 36) break;
        if (perfFrames > 0) {
            ++frame;
            if (frame == 30) perfStart = GetTime();               // skip warm-up frames
            if (frame > 30) {
                worst = std::max(worst, (double)GetFrameTime());
                if (GetFrameTime() > 0.05f) spikes += TextFormat(" f%d:%.0fms", frame, GetFrameTime() * 1000);
            }
            if (frame == perfFrames + 29) renderer.shotPath = "perf_shot.png";
            if (frame == perfFrames + 30) {
                double secs = GetTime() - perfStart;
                FILE* f = std::fopen("perf.txt", "w");
                if (f) {
                    std::fprintf(f, "frames %d  seconds %.2f  avg fps %.1f  avg ms %.2f  worst ms %.1f  resolution %dx%d  depth %d\n", perfFrames, secs, perfFrames / secs,
                                 secs * 1000.0 / perfFrames, worst * 1000.0, GetRenderWidth(), GetRenderHeight(), startDepth);
                    std::fprintf(f, "spikes >50ms:%s\n", spikes.c_str());
                    std::fclose(f);
                }
                break;
            }
        }
        if (shot && frame > shotFrame) break;
    }
    if (underRunner) if (FILE* xf = std::fopen("exit.txt", "w")) { std::fprintf(xf, "%s after %.1f s\n", exitWhy, GetTime() - runStart); std::fclose(xf); }
    renderer.Unload();
    audio.Unload();
    CloseWindow();
    return 0;
}
