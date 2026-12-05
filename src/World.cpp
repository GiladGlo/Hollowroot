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

// Ruins Deep: the first and last stretches of each depth are built by hand so the exits are part of the world.
//  7: the street climbs to a cliff; a temple doorway opens into a passage that slopes down into the dark  -> depth 8
//  8: begins inside that passage; ends at a broken spiral stair shaft with daylight spilling down          -> depth 9
//  9: begins at the top of the stairwell, out in the open; ends at the citadel gate
static void ShapeRuinsEnds(Level& L, rpg::Rng& r) {
    const int step = RegionStep(L.depth), E = L.w - 28;
    int base = -1;
    for (int c = E - 1; c >= 0 && base < 0; --c) base = L.surf[c];
    auto Set = [&](int c, int row) { if (c >= 0 && c < L.w) L.surf[c] = row; };
    L.bridges.erase(std::remove_if(L.bridges.begin(), L.bridges.end(), [&](const Level::Span& b) { return b.x1 >= E || b.x0 < 12; }), L.bridges.end());
    if (step == 0) {                                             // street (8) -> stairs climbing to the cliff (8) -> passage into the mountain (12)
        const int top = std::max(base - 4, 8 + SKY_ROWS - 4);
        for (int c = E; c < E + 8; ++c) Set(c, base);
        for (int k = 0; k < 8; ++k) Set(E + 8 + k, base - std::min(4, (k + 2) / 2) < top ? top : base - std::min(4, (k + 2) / 2));
        L.featX = E + 16; L.featX1 = L.w - 1; L.featRow = 4;
        for (int c = L.featX; c < L.w; ++c) Set(c, top + std::min(5, (c - L.featX) / 2));
        L.exitKind = 1;
    } else if (step == 1) {                                      // approach (12) -> the shaft (7 wide) -> the lip at the top (9)
        for (int c = E; c < L.w; ++c) Set(c, base);
        L.featX = E + 12; L.featX1 = L.featX + 6;          // landings 3 wide on either side of a one-column gap
        const int K = std::max(4, (base - 6) / 3);              // landings 3 rows apart up to a lip ~6 rows below the top of the level
        L.featRow = base - 3 * K;
        for (int c = L.featX1 + 1; c < L.w; ++c) Set(c, L.featRow);
        L.exitKind = 2;
    } else {                                                     // the citadel: broad steps up to a plaza and the gate
        for (int c = E; c < E + 10; ++c) Set(c, base);
        for (int k = 0; k < 6; ++k) Set(E + 10 + k, base - 1 - k / 2);
        for (int c = E + 16; c < L.w; ++c) Set(c, base - 3);
        L.featX = L.w - 4; L.featX1 = L.w - 1;
        L.exitKind = 3;
    }
    if (step == 1) {                                             // depth 8 starts inside the passage, still sloping down from the doorway
        L.entryKind = 1;
        int b0 = L.surf[13] >= 0 ? L.surf[13] : base;
        for (int c = 0; c <= 12; ++c) Set(c, b0 - std::max(0, (12 - c) / 2 - 1));
    } else if (step == 2) {
        L.entryKind = 2;                                         // depth 9: up the last of the stairs, out into the open
        int b0 = L.surf[10] >= 0 ? L.surf[10] : base;
        for (int c = 0; c <= 10; ++c) Set(c, b0);
    }
    (void)r;
}

static Level TryGenerate(uint32_t seed, int depth) {
    rpg::Rng r(seed ^ (uint32_t)(depth * 2654435761u));
    Level L;
    L.depth = depth;
    L.seed  = seed;
    const int chunks = 8 + std::min(depth, 6);
    L.w = chunks * CHUNK_W;
    L.h = CHUNK_H + SKY_ROWS + (Region(depth) == 1 ? LAIR_DEPTH + 1 : 0);     // caves: extra rows below for the sinkhole lair
    L.tiles.assign((size_t)L.w * L.h, Empty);
    L.surf.assign(L.w, -1);

    // 1) Ground profile: random walk of segments, with occasional jumpable pits
    int hgt = 12 + SKY_ROWS, x = 0;
    bool afterGap = false;
    const bool cave = Region(depth) == 1;
    const bool ruins = Ruins(depth);
    const int endRoom = ruins ? 30 : 14;                             // Ruins Deep: keep the last stretch clear for the exit (doorway, shaft, gate)
    const int lairAt = cave ? r.Int(L.w * 2 / 5, L.w * 3 / 5) : -1;
    while (x < L.w) {
        const bool middle = x > 12 && x < L.w - endRoom;
        if (cave && !L.lair.on && x >= lairAt && !afterGap && x + LAIR_W + 16 < L.w) {
            // the sinkhole: a long rope bridge over a deep shaft; rock ledges zig-zag down the left wall to the arena floor
            L.lair = { true, x, x + LAIR_W - 1, hgt, hgt + LAIR_DEPTH };
            L.bridges.push_back({ x, x + LAIR_W - 1, hgt });
            for (int i = 0; i < LAIR_W; ++i) L.surf[x++] = hgt + LAIR_DEPTH;
            afterGap = true;
            continue;
        }
        if (middle && !afterGap && r.Chance(cave ? 0.42f : 0.18f)) {
            // caves: chasms are the signature hazard - wider gaps, and sometimes a broken run of
            // stone pillars rising out of the abyss to hop across
            if (cave && r.Chance(0.35f) && x + 12 < L.w - 14) {
                int hops = r.Int(2, 3);
                for (int h = 0; h < hops; ++h) {
                    int gw = r.Int(2, 4);
                    for (int i = 0; i < gw && x < L.w; ++i) L.surf[x++] = -1;
                    hgt = std::clamp(hgt + r.Int(-1, 1), 8 + SKY_ROWS, 15 + SKY_ROWS);
                    if (h == hops - 1) break;
                    int pw = 2;                                                   // the pillar top
                    for (int i = 0; i < pw && x < L.w; ++i) L.surf[x++] = hgt;
                }
                afterGap = true;
                continue;
            }
            // a wide chasm spanned by a plank bridge (caves often, the forest now and then)
            if (r.Chance(cave ? 0.28f : 0.12f) && x + 10 < L.w - 14) {
                int gw = r.Int(5, 8);
                L.bridges.push_back({ x, x + gw - 1, hgt });
                for (int i = 0; i < gw && x < L.w; ++i) L.surf[x++] = -1;
                afterGap = true;                                         // the far bank is level with the bridge
                continue;
            }
            int gw = cave ? r.Int(2, 4) : r.Int(2, 3);
            for (int i = 0; i < gw && x < L.w; ++i) L.surf[x++] = -1;
            hgt = std::clamp(hgt + r.Int(-1, 2), 8 + SKY_ROWS, 15 + SKY_ROWS);          // landing rises at most 1
            afterGap = true;
            continue;
        }
        if (cave && middle && !afterGap && hgt < 15 + SKY_ROWS && r.Chance(0.13f)) {   // a lava flow crossing the path, in a shallow trench
            int lw = r.Int(2, 3);
            L.lava.push_back({ x, x + lw - 1, hgt });
            for (int i = 0; i < lw && x < L.w; ++i) L.surf[x++] = hgt + 1;
            afterGap = true;
            continue;
        }
        if (middle && !afterGap) hgt = std::clamp(hgt + r.Int(-2, 2), 8 + SKY_ROWS, 15 + SKY_ROWS);  // steps of at most 2
        afterGap = false;
        int seg = r.Int(3, 7);
        for (int i = 0; i < seg && x < L.w; ++i) L.surf[x++] = hgt;
    }
    if (ruins) ShapeRuinsEnds(L, r);
    for (int c = 0; c < L.w; ++c)
        if (L.surf[c] >= 0)
            for (int y = L.surf[c]; y < L.h; ++y) L.tiles[(size_t)y * L.w + c] = Solid;
    if (L.exitKind == 1)                                         // the mountain over the temple passage: rock above the tunnel's ceiling
        for (int c = L.featX; c < L.w; ++c)
            for (int y = 0; y <= L.surf[c] - L.featRow - 1; ++y) L.tiles[(size_t)y * L.w + c] = Solid;
    if (L.exitKind == 2) {                                       // the shaft: broken stair landings zig-zag up to the daylight, 3 rows apart
        const int base = L.surf[L.featX], K = (base - L.featRow) / 3;
        for (int k = 1; k < K; ++k) {
            const bool right = (K - 1 - k) % 2 == 0;            // the last landing sits beside the lip
            const int a = right ? L.featX + 4 : L.featX, row = base - 3 * k;
            for (int xx = a; xx < a + 3; ++xx) L.tiles[(size_t)row * L.w + xx] = Platform;
        }
    }

    if (L.lair.on)                                               // ledges down the sinkhole wall, 3 rows apart, alternating
        for (int k = 1; k * 3 < LAIR_DEPTH; ++k) {
            int a = L.lair.x0 + (k % 2 ? 0 : 3);
            for (int xx = a; xx < a + 3; ++xx) L.tiles[(size_t)(L.lair.bankRow + 3 * k) * L.w + xx] = Platform;
            if ((k + 1) * 3 >= LAIR_DEPTH) { Crumble c; c.x0 = a; c.x1 = a + 2; c.row = L.lair.bankRow + 3 * k; c.hold = 1.6f; c.lair = true; L.crumbles.push_back(c); }   // the lowest ledge, right over the arena: no perch to shoot the golem from
        }

    // 2) One-way platforms (one chance per chunk)
    for (int c = 1; c < chunks; ++c) {
        if (!r.Chance(0.7f)) continue;
        int px = c * CHUNK_W + r.Int(4, 22), len = r.Int(3, 6);
        int base = 99;
        bool overLava = false;
        for (int i = -1; i <= len; ++i) if (L.IsLava(px + i) || L.InLair(px + i)) overLava = true;
        if (L.exitKind && px + len >= L.w - endRoom + 2) overLava = true;   // Ruins Deep: nothing floats over the exit stretch
        if (overLava) continue;                                  // nothing hangs over a lava flow (its stone pillar would stand in it)
        for (int i = 0; i < len; ++i) if (L.surf[px + i] >= 0) base = std::min(base, L.surf[px + i]);
        if (base == 99) base = 12 + SKY_ROWS;
        int py = base - 3;                                     // reachable by jumping up beside it
        if (py < 3 + SKY_ROWS) continue;
        for (int i = 0; i < len; ++i)
            if (L.At(px + i, py) == Empty) L.tiles[(size_t)py * L.w + px + i] = Platform;
    }

    // 2b) Climbing trees: a giant trunk with branches zig-zagging up 3 rows at a time (a max jump is ~3.5 rows).
    //     Lower branches are long; higher ones get short, set further out, and some are rotten (they break).
    const int nClimb = Region(depth) != 0 ? 0 : chunks >= 11 ? 2 : 1;   // giant climbing trees grow only in the forest
    for (int k = 0; k < nClimb; ++k) {
        int cLo = 2 + k * (chunks - 4) / nClimb, cHi = 2 + (k + 1) * (chunks - 4) / nClimb - 1;
        for (int attempt = 0; attempt < 30; ++attempt) {
            int cx = r.Int(cLo * CHUNK_W + 6, std::max(cLo * CHUNK_W + 6, cHi * CHUNK_W + 26));
            if (cx < 8 || cx > L.w - 10) continue;
            int lo = 999, hi = -1;
            for (int i = -5; i <= 5; ++i) { int sfc = L.surf[cx + i]; if (sfc < 0) { hi = 999; break; } lo = std::min(lo, sfc); hi = std::max(hi, sfc); }
            if (hi == 999 || hi - lo > 1) continue;
            bool clash = false;
            for (const auto& o : L.climbs) if (std::abs(o.cx - cx) < 24) clash = true;
            if (clash) continue;
            for (int y = 0; y < L.h; ++y) for (int i = -7; i <= 7; ++i)      // clear random platforms around the tree
                if (L.At(cx + i, y) == Platform) L.tiles[(size_t)y * L.w + cx + i] = Empty;
            ClimbTree t; t.cx = cx; t.groundRow = lo;
            int side = r.Chance(0.5f) ? 1 : -1, i = 0, row = lo - 3;
            while (row >= 2) {
                const bool top = row - 3 < 2;
                int len = top ? 3 : i < 3 ? 3 : 2, off = (!top && i >= 4 && r.Chance(0.5f)) ? 1 : 0;
                int x0 = side > 0 ? cx + 1 + off : cx - off - len, x1 = x0 + len - 1;
                for (int xx = x0; xx <= x1; ++xx) L.tiles[(size_t)row * L.w + xx] = Platform;
                if (!top && i >= 2 && r.Chance(0.3f)) L.crumbles.push_back({ x0, x1, row });
                if (top) { t.topRow = row; t.cache = { (x0 + x1 + 1) * 0.5f * TILE, (float)row * TILE }; }
                row -= 3; side = -side; ++i;
            }
            L.climbs.push_back(t);
            break;
        }
    }

    for (const auto& b : L.bridges)
        for (int xx = b.x0; xx <= b.x1; ++xx) L.tiles[(size_t)b.row * L.w + xx] = Platform;

    // 3) Wave markers: one per middle chunk
    for (int c = 1; c < chunks - 1; ++c) {
        int col = c * CHUNK_W + r.Int(8, 24), found = col;
        while (col < L.w - 5 && (L.surf[col] < 0 || L.IsLava(col) || L.InLair(col))) ++col;       // never on lava, a bridge or in the lair
        float gy = L.GroundYNear(col, &found);
        L.spawns.push_back({ found * (float)TILE + TILE / 2.0f, gy });
    }

    // 4) Decoration
    for (int c = 0; c < L.w; ++c) {
        if (L.surf[c] < 0) continue;
        float roll = r.Float();
        if (L.IsLava(c) || L.IsLava(c - 1) || L.IsLava(c + 1) || L.InLair(c + 1) || L.InLair(c - 1)) continue;
        if (roll < 0.10f)      L.decor.push_back({ c * (float)TILE + 16, L.surf[c] * (float)TILE, r.Float(0.8f, 1.4f), 0 });
        else if (roll < 0.22f) L.decor.push_back({ c * (float)TILE + 16, L.surf[c] * (float)TILE, r.Float(0.7f, 1.2f), 1 });
        else if (roll < 0.27f) {
            float sc = r.Chance(0.18f) ? r.Float(1.6f, 2.6f) : r.Float(0.5f, 1.4f);
            int reach = sc > 1.4f ? 3 : 1;                   // big boulders only on wide flat ground (never hanging over a pit or step)
            for (int k = -reach; k <= reach; ++k) {
                int cc = std::clamp(c + k, 0, L.w - 1);
                if (L.surf[cc] != L.surf[c]) { sc = std::min(sc, k == 0 ? sc : 0.7f); }
            }
            L.decor.push_back({ c * (float)TILE + 16, L.surf[c] * (float)TILE, sc, 2 });
        }
    }

    L.decor.erase(std::remove_if(L.decor.begin(), L.decor.end(), [&](const Decor& d) {      // keep the climbing trees clear
        for (const auto& t : L.climbs) if (std::fabs(d.x / TILE - t.cx) < 5 && d.kind != 2) return true;
        return false; }), L.decor.end());
    // Give the ranger's rear boot room against the uphill riser on the crypt landing.
    const float startOffset=L.entryKind==1 ? TILE*.875f : TILE*.5f;
    L.start = { 3 * (float)TILE + startOffset, L.surf[3] * (float)TILE };
    L.exit  = { (L.w - 4) * (float)TILE + 16, L.surf[L.w - 4] * (float)TILE };
    return L;
}

bool Validate(const Level& L, const char** why) {
    auto fail = [&](const char* m) { if (why) *why = m; return false; };
    if (L.surf.empty() || L.surf[3] < 0 || L.surf[L.w - 4] < 0) return fail("start/exit not on ground");
    int lastX = 0, lastS = L.surf[0];
    if (lastS < 0) return fail("first column is a pit");
    for (int x = 1; x < L.w; ++x) {
        if (L.surf[x] < 0 || L.InLair(x)) continue;               // the lair is spanned by its bridge
        if (L.InFeature(x) || (L.exitKind == 2 && x > L.featX1)) { lastX = x; lastS = L.surf[x]; continue; }   // the shaft is climbed on its landings
        int gap = x - lastX - 1, rise = lastS - L.surf[x];
        if (gap == 0 && rise > 3) return fail("step too high");
        bool bridged = false;
        for (const auto& b : L.bridges) if (b.x0 == lastX + 1 && b.x1 == x - 1 && b.row == L.surf[x] && b.row == lastS) bridged = true;
        if (gap > 0 && !bridged && (gap > 4 || rise > 1)) return fail("pit not jumpable");
        lastX = x; lastS = L.surf[x];
    }
    for (const auto& l : L.lava) {
        if (L.surf[l.x0 - 1] < 0 || L.surf[l.x1 + 1] < 0 || L.surf[l.x0 - 1] != L.surf[l.x1 + 1]) return fail("lava banks uneven");
        for (int xx = l.x0; xx <= l.x1; ++xx) if (L.surf[xx] != l.row + 1) return fail("lava trench broken");
    }
    for (const auto& b : L.bridges)
        for (int xx = b.x0; xx <= b.x1; ++xx) if (L.At(xx, b.row) != Platform) return fail("bridge missing planks");
    if (L.lair.on) {
        if (L.lair.floorRow >= L.h - 1) return fail("lair below the level");
        for (int k = 1; k * 3 < LAIR_DEPTH; ++k) if (L.At(L.lair.x0 + (k % 2 ? 0 : 3), L.lair.bankRow + 3 * k) != Platform) return fail("lair ledge missing");
    }
    if (L.spawns.empty()) return fail("no spawns");
    for (const auto& t : L.climbs) if (t.topRow <= 0) return fail("climbing tree without a top");
    return true;
}

// The road carries on to the left of the start: N columns of plain ground at the start's height are added in front of
// the map (scenery only - MoveAndCollide walls off x < apron; the renderer puts a barrier there). Everything shifts right.
static void AddApron(Level& L, int N) {
    int row = -1;
    for (int c = 0; c < L.w && row < 0; ++c) row = L.surf[c];
    const int W = L.w + N;
    std::vector<uint8_t> t((size_t)W * L.h, Empty);
    for (int y = 0; y < L.h; ++y) {
        for (int x = 0; x < N; ++x) t[(size_t)y * W + x] = y >= row ? Solid : Empty;
        for (int x = 0; x < L.w; ++x) t[(size_t)y * W + N + x] = L.tiles[(size_t)y * L.w + x];
    }
    L.tiles.swap(t);
    std::vector<int> s(N, row); s.insert(s.end(), L.surf.begin(), L.surf.end()); L.surf.swap(s);
    const float dx = N * (float)TILE;
    for (auto& p : L.spawns) p.x += dx;
    for (auto& d : L.decor) d.x += dx;
    for (auto& c : L.climbs) { c.cx += N; c.cache.x += dx; }
    for (auto& c : L.crumbles) { c.x0 += N; c.x1 += N; }
    for (auto& v : L.lava) { v.x0 += N; v.x1 += N; }
    for (auto& b : L.bridges) { b.x0 += N; b.x1 += N; }
    if (L.lair.on) { L.lair.x0 += N; L.lair.x1 += N; }
    L.start.x += dx; L.exit.x += dx;
    if (L.exitKind) { L.featX += N; L.featX1 += N; }
    L.w = W; L.apron = N;
}

Level Generate(uint32_t seed, int depth) {
    Level L;
    for (uint32_t attempt = 0; attempt < 50; ++attempt) {
        L = TryGenerate(seed + attempt * 7919u, depth);
        if (Validate(L)) { AddApron(L, APRON); return L; }
    }
    AddApron(L, APRON);
    return L;
}

// Wooden platforms are solid planks: you land on them, bump your head on their underside and
// cannot pass through their thickness (PLANK px at the top of the tile). The rest of the tile is open.
constexpr float PLANK = 9.0f;

void MoveAndCollide(const Level& L, Box& b, Vec& v, float dt, bool& onGround, bool dropThrough, bool shoulderPlanks) {
    const float T = (float)TILE;
    auto At = [&](int tx, int ty) -> uint8_t { return tx < L.apron ? (uint8_t)Solid : L.At(tx, ty); };   // the start barrier walls off the scenery apron
    auto Blocks = [&](int tx, int ty, float top, float bottom) {         // does tile block the vertical span [top, bottom)?
        uint8_t t = At(tx, ty);
        if (t == Solid) return true;
        if (t == Platform) return !dropThrough && !shoulderPlanks && !L.IsBridge(tx, ty) && top < ty * T + PLANK && bottom > ty * T;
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
            uint8_t t = At(tx, ty);
            if (t == Solid || (t == Platform && !dropThrough && b.y + b.h - v.y * dt <= ty * T + PLANK)) {
                b.y = ty * T - b.h; v.y = 0; onGround = true; break;
            }
        }
    } else if (v.y < 0) {
        int ty = (int)std::floor(b.y / T);
        for (int tx = tx0; tx <= tx1; ++tx) {
            uint8_t t = At(tx, ty);
            if (t == Solid) { b.y = (ty + 1) * T; v.y = 0; break; }
            if (t == Platform && !dropThrough && !L.IsBridge(tx, ty) && b.y < ty * T + PLANK) { b.y = ty * T + PLANK; v.y = 0; break; }   // head hits the planks (bridges: jump through from below)
        }
    }
}

} // namespace world
