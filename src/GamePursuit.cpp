#include "GameInternal.h"

// Leave both positions out of sight. Keeping the live enemy also preserves wounds,
// rewards and identity if the player reverses direction before there is a safe route.
void Game::UpdatePursuit(float dt) {
    pursuitCooldown = std::max(0.f, pursuitCooldown - dt);
    if (pursuitWidth <= 0 || state != State::Playing || HeroInLair()) return;
    const Vec hero = Center(pl.box);
    const int dir = pl.vel.x < 0 ? -1 : 1;
    const bool moving = std::fabs(pl.vel.x) > 40;
    Enemy* candidate = nullptr;
    int engaged = 0;
    for (auto& e : enemies) {
        if (!e.alive) continue;
        const Vec ec = Center(e.box);
        const float gap = (hero.x - ec.x) * dir;
        if (e.pursuitArrival) {
            Vector2 screen = GetWorldToScreenEx({ ec.x / TILE, lvl.h - ec.y / TILE, 0 }, pursuitCamera, pursuitWidth, pursuitHeight);
            if (screen.x > pursuitWidth * .06f && screen.x < pursuitWidth * .94f && screen.y > 0 && screen.y < pursuitHeight) {
                e.pursuitArrival = false;
                e.throwCd = std::max(e.throwCd, .45f);
            }
        }
        if (std::fabs(ec.x - hero.x) < 195 && std::fabs(ec.y - hero.y) < 80) ++engaged;
        if (e.flying || (e.kind >= 4 && e.kind != SkeletonWizard)) continue;
        bool hidden = ec.x + e.box.w * .5f < pursuitLeft - 48 || ec.x - e.box.w * .5f > pursuitRight + 48;
        e.unseenBehind = (hidden && (!moving || gap > 0)) ? e.unseenBehind + dt : 0;
        if (moving && e.unseenBehind >= 3 && gap > 1.5f * (pursuitRight - pursuitLeft) && dir * (pl.vel.x - e.vel.x) > 10 && e.burnT <= 0 &&
            e.bleedT <= 0 && e.rootT <= 0 && e.stunT <= 0 && e.freezeT <= 0 && (!candidate || e.unseenBehind > candidate->unseenBehind))
            candidate = &e;
    }
    if (!candidate || engaged >= 2 || pursuitCooldown > 0) return;
    if (depth == 7 && !wizardIntroComplete && !lvl.spawns.empty() && std::fabs(hero.x - lvl.spawns[0].x) < 400) return;
    const int heroCol = int(hero.x / TILE);
    if (heroCol <= 0 || heroCol >= lvl.w - 1) return;
    // A bridge can have a pit or a lair floor far below it. Follow the actual
    // platform tiles across the span, and keep placement on solid banks.
    auto routeRow = [&](int col) {
        for (const auto& bridge : lvl.bridges) {
            if (col < bridge.x0 || col > bridge.x1) continue;
            return lvl.At(col, bridge.row) == world::Platform ? bridge.row : -1;
        }
        return lvl.InLair(col) ? -1 : lvl.surf[col];
    };
    int previous = routeRow(heroCol);
    if (previous < 2 || std::fabs(pl.box.y + pl.box.h - previous * TILE) > 110) return;
    float reach = 224.f;
    for (int c = heroCol + dir; c > lvl.apron + 2 && c < lvl.w - 3; c += dir) {
        int row = routeRow(c);
        if (row < 2 || std::abs(row - previous) > 1 || lvl.IsLava(c) || lvl.InFeature(c)) break;
        previous = row;
        float x = (c + .5f) * TILE;
        float pastEdge = dir > 0 ? x - pursuitRight : pursuitLeft - x;
        if (std::fabs(x - lvl.exit.x) < 160 || pastEdge > reach) break;
        if (lvl.IsBridge(c, row)) {
            if (pastEdge >= 64) reach += TILE;
            continue;
        }
        if (pastEdge < 64) continue;
        bool clear = true;
        for (int k = c - 1; k <= c + 1 && clear; ++k) {
            clear = lvl.surf[k] == row && lvl.IsSolid(k, row) && !lvl.IsLava(k) && !lvl.InLair(k);
            for (int j = 1; j <= int(std::ceil(candidate->box.h / TILE)); ++j) clear = clear && lvl.At(k, row - j) == world::Empty;
        }
        if (!clear) continue;
        for (const auto& other : enemies)
            if (other.alive && std::fabs(Center(other.box).x - x) < 48 && std::fabs(other.box.y + other.box.h - row * TILE) < 64) {
                clear = false;
                break;
            }
        if (!clear) continue;
        Enemy& e = *candidate;
        e.box.x = x - e.box.w * .5f;
        e.box.y = row * TILE - e.box.h;
        e.homeX = e.stuckX = e.box.x;
        e.vel = {};
        e.onGround = true;
        e.facing = -dir;
        e.ai = Enemy::Chase;
        e.aiT = 0;
        e.climbing = e.airPush = e.dealtHit = false;
        e.detour = e.jumpKind = e.bstate = 0;
        e.stuckT = e.dropT = e.unseenBehind = 0;
        e.jumpT = 1;
        e.throwCd = 1;
        e.pursuitArrival = true;
        pursuitCooldown = 4;
        break;
    }
}
