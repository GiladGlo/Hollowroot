// Hollowroot - shared context for level geometry (Renderer::Build and its per-region section files R3DLevel*.cpp)
#pragma once
#include "R3DInternal.h"

#ifdef _MSC_VER
#pragma warning(disable : 4189)   // LEVEL_LOCALS/CHUNK_LOCALS unpack every name; MSVC ignores [[maybe_unused]] on them
#endif

// Everything Build sets up once per level; the section functions read it through LEVEL_LOCALS.
struct Renderer::LevelCtx {
    Renderer& r;
    const Game& g;
    const world::Level& L;
    int h = 0, nChunks = 0;
    bool cave = false;                 // underground geometry: crystal caves, and the catacombs of Ruins Deep
    bool crys = false;                 // crystal-cave dressing (crystals, lava, glowing moss)
    bool ruin = false, cata = false;   // Ruins Deep / its underground depth
    Palette pal{};
    std::vector<float> backH;          // smoothed height of the background ground per column

    LevelCtx(Renderer& r_, const Game& g_) : r(r_), g(g_), L(g_.lvl) {}
    void forestTree(TreeMB& tree, Vector3 base, float height, int seed) const;
    float LavaDist(float px) const;    // distance (tiles) to the nearest lava flow, 99 if none
    bool NearLava(float px, float rad) const { return LavaDist(px) < rad; }
    void BankCrystal(Vector3 p, float size, int seed, bool light);
    float D(float x, float y) const { return ZF + (FBM(x * 0.85f, y * 0.85f, 11) - 0.5f) * 0.55f + 0.08f; }
    float Top(int x) const { return (x >= 0 && x < L.w && L.surf[x] >= 0) ? (float)(h - L.surf[x]) : -10.0f; }
    float GroundUnder(float x, float rad) const;
    float EdgeE(float xs, float z) const { return (FBM(z * 0.85f + xs * 3.7f, xs * 1.9f + 5, 29) - 0.6f) * 0.85f; }
    float cryptEdge(float offset, float z, bool pit) const;
    float EdgeShift(int x, int side, float y, float z) const;   // signed x offset of the wall/edge at (y, z)
};

// The mesh builders one chunk (world::CHUNK_W columns) is assembled into before FinishChunk uploads them.
struct Renderer::ChunkCtx {
    int ci = 0, c0 = 0, c1 = 0;
    MB mb, wm, fg, gm, ledges, road, wetRoad, cypress;
    TreeMB tm;
};

// Section bodies keep the names they had as one function: these unpack the context into the same local names.
#define LEVEL_LOCALS(c)                                                                                                        \
    [[maybe_unused]] const Game& g = (c).g;                                                                                    \
    [[maybe_unused]] const world::Level& L = (c).L;                                                                            \
    [[maybe_unused]] const int h = (c).h, nChunks = (c).nChunks;                                                               \
    [[maybe_unused]] const bool cave = (c).cave, crys = (c).crys, ruin = (c).ruin, cata = (c).cata;                            \
    [[maybe_unused]] const Palette& pal = (c).pal;                                                                             \
    [[maybe_unused]] const std::vector<float>& backH = (c).backH;                                                              \
    [[maybe_unused]] auto forestTree = [&](TreeMB& t_, Vector3 b_, float h_, int s_) { (c).forestTree(t_, b_, h_, s_); };       \
    [[maybe_unused]] auto LavaDist = [&](float px_) { return (c).LavaDist(px_); };                                             \
    [[maybe_unused]] auto NearLava = [&](float px_, float r_) { return (c).NearLava(px_, r_); };                               \
    [[maybe_unused]] auto BankCrystal = [&](Vector3 p_, float s_, int seed_, bool l_) { (c).BankCrystal(p_, s_, seed_, l_); }; \
    [[maybe_unused]] auto D = [&](float x_, float y_) { return (c).D(x_, y_); };                                               \
    [[maybe_unused]] auto Top = [&](int x_) { return (c).Top(x_); };                                                           \
    [[maybe_unused]] auto GroundUnder = [&](float x_, float r_) { return (c).GroundUnder(x_, r_); };                           \
    [[maybe_unused]] auto EdgeE = [&](float xs_, float z_) { return (c).EdgeE(xs_, z_); };                                     \
    [[maybe_unused]] auto cryptEdge = [&](float o_, float z_, bool p_) { return (c).cryptEdge(o_, z_, p_); };                 \
    [[maybe_unused]] auto EdgeShift = [&](int x_, int s_, float y_, float z_) { return (c).EdgeShift(x_, s_, y_, z_); }

#define CHUNK_LOCALS(k)                                                                                                        \
    [[maybe_unused]] const int ci = (k).ci, c0 = (k).c0, c1 = (k).c1;                                                          \
    [[maybe_unused]] MB &mb = (k).mb, &wm = (k).wm, &fg = (k).fg, &gm = (k).gm, &ledges = (k).ledges, &road = (k).road,        \
                        &wetRoad = (k).wetRoad, &cypress = (k).cypress;                                                        \
    [[maybe_unused]] TreeMB& tm = (k).tm
