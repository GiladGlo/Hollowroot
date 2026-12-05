// Hollowroot - line of sight, target lock/cycling, ballistic arrow aim
#include "GameInternal.h"

bool Game::LineClear(Vec a, Vec b, float skip) const {
    const float dx = b.x - a.x, dy = b.y - a.y, L = std::sqrt(dx * dx + dy * dy);
    const int n = std::max(1, (int)std::ceil(L / 6.0f));
    for (int i = 1; i < n; ++i) {
        const float t = (float)i / n;
        if (t * L < skip) continue;
        const float x = a.x + dx * t, y = a.y + dy * t;
        if (lvl.At((int)std::floor(x / TILE), (int)std::floor(y / TILE)) != world::Empty) return false;
    }
    return true;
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
        if (!LineClear(pc, c)) score += 700;                      // prefer enemies in plain view (blocked ones only if nothing else)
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
