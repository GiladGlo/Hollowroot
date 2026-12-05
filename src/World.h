// Hollowroot - tilemap, procedural level generation, tile collision
#pragma once
#include <cstdint>
#include <vector>

namespace world {

constexpr int TILE    = 32;
constexpr int CHUNK_W = 32;
constexpr int CHUNK_H = 18;
constexpr int LAIR_W = 14, LAIR_DEPTH = 12;   // caves: sinkhole width (columns) and depth (rows below the bridge)
constexpr int SKY_ROWS = 12;
constexpr int APRON = 26;       // columns of scenery added on the left of every map (behind the start barrier)   // extra open rows above the ground band (room for the climbing trees)

// regions, 3 depths each: 0 Whispering Forest (day, dusk, night), 1 Crystal Caves, 2 Ruins Deep. Past depth 9 they repeat.
inline int Region(int depth) { return ((depth - 1) / 3) % 3; }
inline int RegionStep(int depth) { return (depth - 1) % 3; }     // 0..2 within the region
// Ruins Deep alternates: depth 7 above ground (mountainside city at dawn), 8 below (catacombs), 9 above (summit citadel, storm)
inline bool Ruins(int depth) { return Region(depth) == 2; }
inline bool Underground(int depth) { return Region(depth) == 1 || (Region(depth) == 2 && RegionStep(depth) == 1); }

enum Tile : uint8_t { Empty = 0, Solid = 1, Platform = 2 };

struct Vec { float x = 0, y = 0; };
struct Box { float x = 0, y = 0, w = 0, h = 0; };

struct Decor { float x, y, scale; int kind; };   // kind 0 = tree, 1 = bush, 2 = rock
struct ClimbTree { int cx = 0, groundRow = 0, topRow = 0; Vec cache; };   // giant tree: trunk at column cx, zig-zag branches, treasure on the top branch
struct Crumble { int x0 = 0, x1 = 0, row = 0; float hold = 0.55f; bool lair = false; };   // a rotten branch (platform tiles) that breaks after you stand on it `hold` s; lair: the golem pit's lowest ledge, regrows only once the golem is dead

struct Level {
    bool throneTerrace = false;
    int depth = 1;
    uint32_t seed = 0;
    int w = 0, h = 0;
    std::vector<uint8_t> tiles;
    std::vector<int> surf;          // top surface row per column, -1 = pit
    std::vector<Vec> spawns;        // wave markers (feet position)
    std::vector<Decor> decor;
    std::vector<ClimbTree> climbs;
    std::vector<Crumble> crumbles;
    struct Span { int x0, x1, row; };
    std::vector<Span> lava;         // lava flows crossing the path: columns x0..x1 (a trench one row deep), row = lava surface row
    std::vector<Span> bridges;      // plank bridges over chasms: platform tiles x0..x1 on row
    struct Lair { bool on = false; int x0 = 0, x1 = 0, bankRow = 0, floorRow = 0; };
    Lair lair;                      // caves: a sinkhole under a long bridge, ledges down its wall, a boss arena at the bottom
    bool IsBridge(int x, int y) const { for (const auto& b : bridges) if (y == b.row && x >= b.x0 && x <= b.x1) return true; return false; }   // rope/plank bridges: jump up through them, land on top
    bool InLair(int x) const { return lair.on && x >= lair.x0 && x <= lair.x1; }
    Vec start, exit;                // feet positions
    int apron = 0;                  // scenery columns left of the playable map (the road carries on behind a barrier); collision walls them off
    // Ruins Deep: each depth has a real way in and out instead of a portal
    int exitKind = 0;               // 0 portal, 1 temple doorway into the mountain (depth 7), 2 sunlit shaft to climb (depth 8), 3 citadel gate (depth 9)
    int entryKind = 0;              // 0 none, 1 the passage down from the temple (depth 8), 2 out of a broken stairwell (depth 9)
    int featX = 0, featX1 = 0;      // exit feature columns: 1 doorway column .. end, 2 first shaft column .. end, 3 the gate column
    int featRow = 0;                // 2: the lip row at the top of the shaft; 1: tunnel ceiling height (rows above the floor)
    bool InFeature(int x) const { return exitKind == 2 && x >= featX && x <= featX1; }

    bool IsLava(int x) const { for (const auto& l : lava) if (x >= l.x0 && x <= l.x1) return true; return false; }

    uint8_t At(int x, int y) const {
        if (x < 0 || x >= w) return Solid;      // side walls
        if (y < 0 || y >= h) return Empty;      // open sky / bottomless pit
        return tiles[(size_t)y * w + x];
    }
    bool IsSolid(int x, int y) const { return At(x, y) == Solid; }
    float PixelW() const { return (float)w * TILE; }
    float PixelH() const { return (float)h * TILE; }
    // y (px) of the ground surface at or near column, searching right; returns -1 if none
    float GroundYNear(int col, int* outCol = nullptr) const;
};

Level Generate(uint32_t seed, int depth);
bool  Validate(const Level& L, const char** why = nullptr);

// Axis-separated AABB move. dropThrough lets the body fall through one-way platforms.
void MoveAndCollide(const Level& L, Box& b, Vec& v, float dt, bool& onGround, bool dropThrough, bool shoulderPlanks = false);   // shoulderPlanks: big bodies (Ruins Deep heavies) are not stopped side-on by one-way planks

} // namespace world
