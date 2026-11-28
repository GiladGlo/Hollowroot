#include "World.h"
#include "Rpg.h"
#include <algorithm>
#include <cmath>

namespace world {

float Level::GroundYNear(int col, int* outCol) const {
    for (int c = std::clamp(col, 0, w - 1); c < w; ++c)
        if (surf[c] >= 0) { if (outCol) *outCol = c; return (float)surf[c] * TILE; }
    for (int c = std::clamp(col, 0, w - 1); c >= 0; --c)
        if (surf[c] >= 0) { if (outCol) *outCol = c; return (float)surf[c] * TILE; }
    return -1;
}

static Level TryGenerate(uint32_t seed, int depth) {
    rpg::Rng r(seed ^ (uint32_t)(depth * 2654435761u));
    Level L;
    L.depth = depth;
    L.seed  = seed;
    const int chunks = 8 + std::min(depth, 6);
    L.w = chunks * CHUNK_W;
    L.h = CHUNK_H;
    L.tiles.assign((size_t)L.w * L.h, Empty);
    L.surf.assign(L.w, -1);

    // 1) Ground profile: random walk of segments, with occasional jumpable pits
    int hgt = 12, x = 0;
    bool afterGap = false;
    while (x < L.w) {
        const bool middle = x > 12 && x < L.w - 14;
        if (middle && !afterGap && r.Chance(0.18f)) {
            int gw = r.Int(2, 3);
            for (int i = 0; i < gw && x < L.w; ++i) L.surf[x++] = -1;
            hgt = std::clamp(hgt + r.Int(-1, 2), 8, 15);          // landing rises at most 1
            afterGap = true;
            continue;
        }
        if (middle && !afterGap) hgt = std::clamp(hgt + r.Int(-2, 2), 8, 15);  // steps of at most 2
        afterGap = false;
        int seg = r.Int(3, 7);
        for (int i = 0; i < seg && x < L.w; ++i) L.surf[x++] = hgt;
    }
    for (int c = 0; c < L.w; ++c)
        if (L.surf[c] >= 0)
            for (int y = L.surf[c]; y < L.h; ++y) L.tiles[(size_t)y * L.w + c] = Solid;

    // 2) One-way platforms (one chance per chunk)
    for (int c = 1; c < chunks; ++c) {
        if (!r.Chance(0.7f)) continue;
        int px = c * CHUNK_W + r.Int(4, 22), len = r.Int(3, 6);
        int base = 99;
        for (int i = 0; i < len; ++i) if (L.surf[px + i] >= 0) base = std::min(base, L.surf[px + i]);
        if (base == 99) base = 12;
        int py = base - 3;                                     // reachable by jumping up beside it
        if (py < 3) continue;
        for (int i = 0; i < len; ++i)
            if (L.At(px + i, py) == Empty) L.tiles[(size_t)py * L.w + px + i] = Platform;
    }

    // 3) Wave markers: one per middle chunk
    for (int c = 1; c < chunks - 1; ++c) {
        int col = c * CHUNK_W + r.Int(8, 24), found = col;
        float gy = L.GroundYNear(col, &found);
        L.spawns.push_back({ found * (float)TILE + TILE / 2.0f, gy });
    }

    // 4) Decoration
    for (int c = 0; c < L.w; ++c) {
        if (L.surf[c] < 0) continue;
        float roll = r.Float();
        if (roll < 0.10f)      L.decor.push_back({ c * (float)TILE + 16, L.surf[c] * (float)TILE, r.Float(0.8f, 1.4f), 0 });
        else if (roll < 0.22f) L.decor.push_back({ c * (float)TILE + 16, L.surf[c] * (float)TILE, r.Float(0.7f, 1.2f), 1 });
        else if (roll < 0.26f) L.decor.push_back({ c * (float)TILE + 16, L.surf[c] * (float)TILE, r.Float(0.6f, 1.0f), 2 });
    }

    L.start = { 3 * (float)TILE + 16, L.surf[3] * (float)TILE };
    L.exit  = { (L.w - 4) * (float)TILE + 16, L.surf[L.w - 4] * (float)TILE };
    return L;
}

bool Validate(const Level& L, const char** why) {
    auto fail = [&](const char* m) { if (why) *why = m; return false; };
    if (L.surf.empty() || L.surf[3] < 0 || L.surf[L.w - 4] < 0) return fail("start/exit not on ground");
    int lastX = 0, lastS = L.surf[0];
    if (lastS < 0) return fail("first column is a pit");
    for (int x = 1; x < L.w; ++x) {
        if (L.surf[x] < 0) continue;
        int gap = x - lastX - 1, rise = lastS - L.surf[x];
        if (gap == 0 && rise > 3) return fail("step too high");
        if (gap > 0 && (gap > 4 || rise > 1)) return fail("pit not jumpable");
        lastX = x; lastS = L.surf[x];
    }
    if (L.spawns.empty()) return fail("no spawns");
    return true;
}

Level Generate(uint32_t seed, int depth) {
    Level L;
    for (uint32_t attempt = 0; attempt < 50; ++attempt) {
        L = TryGenerate(seed + attempt * 7919u, depth);
        if (Validate(L)) return L;
    }
    return L;
}

// Wooden platforms are solid planks: you land on them, bump your head on their underside and
// cannot pass through their thickness (PLANK px at the top of the tile). The rest of the tile is open.
constexpr float PLANK = 9.0f;

void MoveAndCollide(const Level& L, Box& b, Vec& v, float dt, bool& onGround, bool /*dropThrough*/) {
    const float T = (float)TILE;
    auto Blocks = [&](int tx, int ty, float top, float bottom) {         // does tile block the vertical span [top, bottom)?
        uint8_t t = L.At(tx, ty);
        if (t == Solid) return true;
        if (t == Platform) return top < ty * T + PLANK && bottom > ty * T;
        return false;
    };
    // X axis
    b.x += v.x * dt;
    if (v.x != 0) {
        int ty0 = (int)std::floor(b.y / T), ty1 = (int)std::floor((b.y + b.h - 0.01f) / T);
        int tx  = v.x > 0 ? (int)std::floor((b.x + b.w - 0.01f) / T) : (int)std::floor(b.x / T);
        for (int ty = ty0; ty <= ty1; ++ty)
            if (Blocks(tx, ty, b.y, b.y + b.h)) { b.x = v.x > 0 ? tx * T - b.w : (tx + 1) * T; v.x = 0; break; }
    }
    // Y axis
    b.y += v.y * dt;
    onGround = false;
    int tx0 = (int)std::floor(b.x / T), tx1 = (int)std::floor((b.x + b.w - 0.01f) / T);
    if (v.y > 0) {
        int ty = (int)std::floor((b.y + b.h - 0.01f) / T);
        for (int tx = tx0; tx <= tx1; ++tx) {
            uint8_t t = L.At(tx, ty);
            if (t == Solid || (t == Platform && b.y + b.h - v.y * dt <= ty * T + PLANK)) {
                b.y = ty * T - b.h; v.y = 0; onGround = true; break;
            }
        }
    } else if (v.y < 0) {
        int ty = (int)std::floor(b.y / T);
        for (int tx = tx0; tx <= tx1; ++tx) {
            uint8_t t = L.At(tx, ty);
            if (t == Solid) { b.y = (ty + 1) * T; v.y = 0; break; }
            if (t == Platform && b.y < ty * T + PLANK) { b.y = ty * T + PLANK; v.y = 0; break; }   // head hits the planks
        }
    }
}

} // namespace world
