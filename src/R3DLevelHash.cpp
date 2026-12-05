// Hollowroot - --levelhash: FNV-1a hash of all geometry built by Renderer::Build (used to verify refactors are exact)
#include "R3DInternal.h"
#include <cstdio>

namespace {
struct Fnv {
    unsigned long long h = 1469598103934665603ull;
    void Bytes(const void* p, size_t n) {
        const unsigned char* b = (const unsigned char*)p;
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    }
    void Int(long long v) { Bytes(&v, sizeof v); }
    void F(float v) { Bytes(&v, sizeof v); }
    void V(Vector3 v) { F(v.x); F(v.y); F(v.z); }
    void M(const Model& m) {
        Int(m.meshCount);
        for (int i = 0; i < m.meshCount; ++i) {
            const Mesh& s = m.meshes[i];
            Int(s.vertexCount); Int(s.triangleCount);
            if (s.vertices) Bytes(s.vertices, s.vertexCount * 12);
            if (s.normals) Bytes(s.normals, s.vertexCount * 12);
            if (s.texcoords) Bytes(s.texcoords, s.vertexCount * 8);
            if (s.texcoords2) Bytes(s.texcoords2, s.vertexCount * 8);
            if (s.colors) Bytes(s.colors, s.vertexCount * 4);
            if (s.indices) Bytes(s.indices, s.triangleCount * 6);
        }
        for (int i = 0; i < 4; ++i) F(m.transform.m0 + m.transform.m5 * 3 + m.transform.m12 * 7 + m.transform.m13 * 11);
    }
    void L(const std::vector<Model>& v) { Int((long long)v.size()); for (auto& m : v) M(m); }
};
}

void Renderer::WriteLevelHash() const {
    Fnv total;
    std::string lines;
    auto Part = [&](const char* name, const Fnv& f) { lines += TextFormat("%-16s %016llx\n", name, f.h); total.Int((long long)f.h); };
    { Fnv f; f.L(chunks); Part("chunks", f); }
    { Fnv f; f.L(waterChunks); Part("water", f); }
    { Fnv f; f.L(fgChunks); Part("fg", f); }
    { Fnv f; f.L(barkChunks); Part("bark", f); }
    { Fnv f; f.L(leafChunks); Part("leaf", f); }
    { Fnv f; f.L(groundChunks); Part("ground", f); }
    { Fnv f; f.L(caveLedgeChunks); Part("caveLedge", f); }
    { Fnv f; f.L(roadChunks); f.L(roadWetChunks); Part("road", f); }
    { Fnv f; f.L(cypressChunks); f.Int((long long)cypressTrees.size()); for (auto& t : cypressTrees) { f.F(t.x); f.F(t.y); f.F(t.z); f.F(t.w); } Part("cypress", f); }
    { Fnv f; f.L(crumbleModels); for (auto& c : crumbleCenter) f.V(c); Part("crumble", f); }
    { Fnv f; f.Int((long long)bridgeModels.size()); for (auto& b : bridgeModels) f.M(b.model); Part("bridges", f); }
    { Fnv f; if (built) f.M(far); if (entranceCliff.meshCount) f.M(entranceCliff); if (setPiece.meshCount) f.M(setPiece); Part("far+set", f); }
    { Fnv f; for (auto& m : mushrooms) { f.V(m.p); f.F(m.s); f.Int(m.glow); f.Int(m.cap.r | m.cap.g << 8 | m.cap.b << 16); }
      for (auto& p : pits) { f.F(p.x0); f.F(p.x1); f.F(p.y); }
      for (auto& p : platformGlows) f.V(p);
      f.Int((long long)caveCrystals.size()); f.Int((long long)caveCeil.size()); f.Int((long long)lavaSpans.size()); f.Int((long long)caveShafts.size());
      f.Int((long long)caveMoss.size()); f.Int((long long)riverY.size()); f.Int((long long)torches.size()); f.Int((long long)doorGlows.size());
      f.Int((long long)leaves.size()); f.Int((long long)chunkX0.size()); for (auto x : chunkX0) f.F((float)x);
      Part("lists", f); }
    if (FILE* fp = std::fopen(levelHashPath, "a")) {
        std::fprintf(fp, "depth %d seed %u total %016llx\n%s", builtDepth, (unsigned)builtSeed, total.h, lines.c_str());
        std::fclose(fp);
    }
}
