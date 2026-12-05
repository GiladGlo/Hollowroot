#include "R3DInternal.h"
#include <cstdio>

int Renderer::CheckPursuit(Game& g, int depth) {
    g.DebugStartAtWave(depth);
    g.gfxQuality = 0;
    if (depth == 0) return 2;
    // Exhaust the wave markers after the usual first encounter to reproduce the quiet-road case.
    if (depth == 7) {
        auto feet = g.lvl.spawns.front();
        g.pl.box.x = feet.x - 128 - g.pl.box.w * .5f;
        g.pl.box.y = feet.y - g.pl.box.h;
        g.cam = { g.pl.box.x, g.pl.box.y };
    }
    g.UpdateWaves();
    std::printf("first wave: %zu enemies, marker %.0f hero %.0f\n", g.enemies.size(), g.lvl.spawns.front().x, g.pl.box.x);
    g.waveDone.assign(g.waveDone.size(), true);
    g.pl.st.b.stamina = 500;
    g.pl.stamina = g.pl.st.MaxStamina();
    g.pl.st.vit += 200;
    g.pl.hp = g.pl.st.MaxHp();
    g.pl.facing = 1;
    Game::Input input{};
    g.forcedInput = &input;
    int dir = 1, moves = 0, visibleChanges = 0, contacts[2]{}, reverse = -1, lastMove = -1, frames = 0;
    float turnX = 0, initial = g.pl.box.x;
    bool visibleReturn = false;
    std::unordered_map<int, bool> recycled;
    std::unordered_map<int, world::Box> prior;
    auto onScreen = [&](float x, float y) {
        Vector2 p = GetWorldToScreenEx(W(x, y), cam, curW, curH);
        return p.x >= -30 && p.x <= curW + 30 && p.y >= -30 && p.y <= curH + 30;
    };
    Draw(g);
    for (; frames < 3200 && g.state == State::Playing && g.depth == depth; ++frames) {
        if (dir == 1 && ((moves && contacts[0] > 10) || g.pl.box.x > g.lvl.exit.x - 380)) {
            dir = -1;
            reverse = frames;
            turnX = g.pl.box.x;
            shotPath = "turn.png";
        }
        int c = int((g.pl.box.x + g.pl.box.w * .5f) / world::TILE);
        int next = std::clamp(c + dir, 0, g.lvl.w - 1);
        int row = int((g.pl.box.y + g.pl.box.h + 2) / world::TILE);
        bool jump = g.pl.hanging || (g.pl.onGround && (g.lvl.IsSolid(next, row - 1) || g.lvl.At(next, row) == world::Empty ||
                                                       g.lvl.IsLava(next) || std::fabs(g.pl.vel.x) < 10));
        input.right = dir > 0;
        input.left = dir < 0;
        input.sprint = true;
        input.jumpP = jump;
        input.jumpH = jump || g.pl.vel.y < 0;
        for (const auto& e : g.enemies) prior[e.uid] = e.box;
        g.Update(1.f / 60);
        bool near = false;
        for (const auto& e : g.enemies) {
            if (e.flying || !e.alive || (e.kind >= 4 && e.kind != SkeletonWizard)) continue;
            if (e.pursuitArrival && prior.count(e.uid) && std::fabs(prior[e.uid].x - e.box.x) > 400) {
                if (onScreen(prior[e.uid].x, prior[e.uid].y) || onScreen(e.box.x, e.box.y)) ++visibleChanges;
                if (lastMove >= 0 && frames - lastMove < 239) ++visibleChanges;
                lastMove = frames;
                ++moves;
                recycled[e.uid] = true;
            }
            if (recycled.count(e.uid) && std::fabs(e.box.x - g.pl.box.x) < 165 && std::fabs(e.box.y - g.pl.box.y) < 75) near = true;
        }
        if (near) {
            ++contacts[dir < 0];
            if (dir < 0 && g.pl.box.x < turnX - 128 && !visibleReturn) {
                visibleReturn = true;
                shotPath = "return.png";
            }
        }
        if (frames % 4 == 0 || shotPath) Draw(g);
        if (visibleReturn && contacts[1] > 20 && turnX - g.pl.box.x > 320) break;
    }
    for (const auto& e : g.enemies)
        if (!e.flying) std::printf("kind %d x %.0f behind %.2f\n", e.kind, e.box.x, e.unseenBehind);
    g.forcedInput = nullptr;
    std::printf(
        "depth %d ticks %d relocations %d visible or early changes %d outbound contact ticks %d return contact ticks %d turn tick %d outward distance %.0f return distance %.0f\n",
        depth, frames, moves, visibleChanges, contacts[0], contacts[1], reverse, turnX - initial, turnX - g.pl.box.x);
    return moves > 0 && !visibleChanges && visibleReturn && turnX - g.pl.box.x > 320 ? 0 : 3;
}
int Renderer::CheckGearLayout(Game& g) {
    g.DebugStartAtWave(9);
    g.DebugGear(9);
    g.DebugPanel(1);
    int most = 0;
    items::Item longest;
    for (int s = 0; s < items::NGEAR; ++s) {
        g.pl.gear[s] = items::Roll(g.rng, 9, s, items::R_LEGEND);
        for (int roll = 0; roll < 16; ++roll) {
            auto item = items::Roll(g.rng, 9, s, items::R_LEGEND);
            int length = (int)items::Name(item).size();
            for (const auto& line : items::Lines(item)) length += (int)line.size();
            if (length > most) {
                most = length;
                longest = item;
            }
        }
    }
    g.pl.bag[0] = longest;
    g.gearSel = items::NGEAR;
    shotPath = "equipment.png";
    Draw(g);
    std::printf("long item %s, %d characters, %d pages\n", items::Name(longest).c_str(), most, g.gearDetailPages);
    if (g.gearDetailPages > 1) {
        g.gearDetailPage = 1;
        shotPath = "equipment-page2.png";
        Draw(g);
    }
    return 0;
}
