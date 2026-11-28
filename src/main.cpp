// Hollowroot - entry point. `Hollowroot --selftest` runs headless checks (no window).
#include "Game.h"
#include "Render3D.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static int SelfTest() {
    int fails = 0;
    auto check = [&](bool ok, const char* what) { std::printf("[%s] %s\n", ok ? " OK " : "FAIL", what); if (!ok) ++fails; };
    check(rpg::XpToNext(1) == 100, "XP L1->2 = 100");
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

int main(int argc, char** argv) {
    bool shot = false;
    int shotFrame = 150, startDepth = 1;
    bool botMode = false, bake = false, shotBow = false;
    int platK = -1;
    int bowShots = 0, seqStart = 0, seqStep = 0, seqN = 0, seqFrame = 0;
    int perfFrames = 0;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--selftest") == 0) return SelfTest();
        if (std::strcmp(argv[i], "--sim") == 0) {
            int d = 1;
            for (int k = 1; k < argc; ++k) if (std::strcmp(argv[k], "--depth") == 0 && k + 1 < argc) d = std::max(1, std::atoi(argv[k + 1]));
            Game g; g.Init(); g.Sim(i + 1 < argc ? (float)std::atof(argv[i + 1]) : 120.0f, d); return 0;
        }
        if (std::strcmp(argv[i], "--bot") == 0) botMode = true;
        if (std::strcmp(argv[i], "--seq") == 0 && i + 2 < argc) { seqStart = std::atoi(argv[i + 1]); seqStep = std::atoi(argv[i + 2]); botMode = true; }   // seq_NNN.png every step frames
        if (std::strcmp(argv[i], "--plat") == 0 && i + 1 < argc) platK = std::atoi(argv[i + 1]);   // with --shot: stand on platform k
        if (std::strcmp(argv[i], "--shot-bow") == 0) { shotBow = true; botMode = true; }   // capture bow_draw.png + bow_flight.png
        if (std::strcmp(argv[i], "--bake") == 0) bake = true;
        if (std::strcmp(argv[i], "--perf") == 0 && i + 1 < argc) perfFrames = std::atoi(argv[i + 1]);   // bot play N frames, write perf.txt   // write pose-reference sprite sheets to assets/pose_refs
        if (std::strcmp(argv[i], "--depth") == 0 && i + 1 < argc) startDepth = std::max(1, std::atoi(argv[i + 1]));
        if (std::strcmp(argv[i], "--shot") == 0) { shot = true; if (i + 1 < argc) shotFrame = std::atoi(argv[i + 1]); if (shotFrame <= 0) shotFrame = 150; }   // play 2.5 s next to a wave, save shot.png, quit
    }

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "Hollowroot");
    SetExitKey(KEY_NULL);
    SetTargetFPS(144);

    Game game;
    game.Init();
    Renderer renderer;
    renderer.Init();
    if (bake) { renderer.BakePoseRefs(game, "assets/pose_refs"); renderer.Unload(); CloseWindow(); return 0; }
    game.bot = botMode;
    if (perfFrames > 0) botMode = true;
    game.bot = botMode;
    if (shot || botMode) game.DebugStartAtWave(startDepth);
    if (platK >= 0) game.DebugWarpToPlatform(platK);
    double perfStart = 0, worst = 0;
    std::string spikes;
    int frame = 0;
    while (!WindowShouldClose() && !game.wantQuit) {
        float dt = std::min(GetFrameTime(), 1.0f / 30.0f);
        game.Update(dt);
        if (shot && ++frame == shotFrame) renderer.shotPath = "shot.png";
        if (shotBow && bowShots == 0 && game.BowFullyDrawn()) { renderer.shotPath = "bow_draw.png"; bowShots = 1; }
        else if (shotBow && bowShots == 1 && game.ArrowJustFlying()) { renderer.shotPath = "bow_flight.png"; bowShots = 2; }
        std::string seqName;
        if (seqStep > 0 && ++seqFrame >= seqStart && (seqFrame - seqStart) % seqStep == 0) { seqName = TextFormat("seq_%03d.png", seqN++); renderer.shotPath = seqName.c_str(); }
        renderer.Draw(game);
        if (shotBow && bowShots == 2) break;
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
    renderer.Unload();
    CloseWindow();
    return 0;
}
