// Continuous, skeleton-bound anatomy for Ruins Deep. Shared source assets stay untouched.
#include "R3DInternal.h"
#include <array>
#include <map>

namespace {
// Share coincident surface vertices so animation cost scales with the surface, not triangle corners.
// Rest coordinates travel in the unused tangent attribute, keeping pores/scales/fur attached during bends.
void WeldSkin(Mesh& mesh) {
    using Key = std::array<int, 19>;
    std::map<Key, unsigned short> seen;
    std::vector<int> source;
    std::vector<unsigned short> indices;
    for (int i = 0; i < mesh.vertexCount; ++i) {
        Key key{};
        for (int k = 0; k < 3; ++k) {
            key[k] = (int)std::round(mesh.vertices[i * 3 + k] * 100000);
            key[3 + k] = (int)std::round(mesh.normals[i * 3 + k] * 1000);
        }
        for (int k = 0; k < 2; ++k) key[6 + k] = mesh.texcoords ? (int)std::round(mesh.texcoords[i * 2 + k] * 10000) : 0;
        for (int k = 0; k < 3; ++k) key[8 + k] = mesh.colors ? mesh.colors[i * 4 + k] : 255;
        for (int k = 0; k < 4; ++k) {
            key[11 + k] = mesh.boneIds[i * 4 + k];
            key[15 + k] = (int)std::round(mesh.boneWeights[i * 4 + k] * 1000);
        }
        auto found = seen.find(key);
        if (found == seen.end()) {
            if (source.size() >= 65535) return;
            unsigned short index = (unsigned short)source.size();
            seen.emplace(key, index);
            source.push_back(i);
            indices.push_back(index);
        } else
            indices.push_back(found->second);
    }
    Mesh dst{};
    dst.vertexCount = (int)source.size();
    dst.triangleCount = mesh.triangleCount;
    dst.boneCount = mesh.boneCount;
    dst.vertices = (float*)MemAlloc(dst.vertexCount * 3 * sizeof(float));
    dst.normals = (float*)MemAlloc(dst.vertexCount * 3 * sizeof(float));
    dst.texcoords = (float*)MemAlloc(dst.vertexCount * 2 * sizeof(float));
    dst.tangents = (float*)MemAlloc(dst.vertexCount * 4 * sizeof(float));
    dst.colors = (unsigned char*)MemAlloc(dst.vertexCount * 4);
    dst.boneIds = (unsigned char*)MemAlloc(dst.vertexCount * 4);
    dst.boneWeights = (float*)MemAlloc(dst.vertexCount * 4 * sizeof(float));
    dst.boneMatrices = (Matrix*)MemAlloc(dst.boneCount * sizeof(Matrix));
    dst.animVertices = (float*)MemAlloc(dst.vertexCount * 3 * sizeof(float));
    dst.animNormals = (float*)MemAlloc(dst.vertexCount * 3 * sizeof(float));
    dst.indices = (unsigned short*)MemAlloc((unsigned int)(indices.size() * sizeof(unsigned short)));
    for (int i = 0; i < dst.vertexCount; ++i) {
        int j = source[i];
        for (int k = 0; k < 3; ++k) {
            dst.vertices[i * 3 + k] = dst.animVertices[i * 3 + k] = dst.tangents[i * 4 + k] = mesh.vertices[j * 3 + k];
            dst.normals[i * 3 + k] = dst.animNormals[i * 3 + k] = mesh.normals[j * 3 + k];
        }
        dst.tangents[i * 4 + 3] = 1;
        for (int k = 0; k < 2; ++k) dst.texcoords[i * 2 + k] = mesh.texcoords ? mesh.texcoords[j * 2 + k] : 0;
        for (int k = 0; k < 4; ++k) {
            dst.colors[i * 4 + k] = mesh.colors ? mesh.colors[j * 4 + k] : 255;
            dst.boneIds[i * 4 + k] = mesh.boneIds[j * 4 + k];
            dst.boneWeights[i * 4 + k] = mesh.boneWeights[j * 4 + k];
        }
    }
    for (int i = 0; i < dst.boneCount; ++i) dst.boneMatrices[i] = MatrixIdentity();
    std::memcpy(dst.indices, indices.data(), indices.size() * sizeof(unsigned short));
    UploadMesh(&dst, true);
    UnloadMesh(mesh);
    mesh = dst;
}
struct Volume {
    Vector3 a, b, r;
    int ba, bb;
    float end;
    bool ellipsoid;
};
float Distance(const Volume& s, Vector3 p, float* along = nullptr) {
    Vector3 ab = Vector3Subtract(s.b, s.a);
    float t = std::clamp(Vector3DotProduct(Vector3Subtract(p, s.a), ab) / std::max(0.000001f, Vector3LengthSqr(ab)), 0.0f, 1.0f);
    if (along) *along = t;
    Vector3 q = Vector3Subtract(p, Vector3Lerp(s.a, s.b, t));
    if (!s.ellipsoid) return Vector3Length(q) - (s.r.x + (s.end - s.r.x) * t);
    Vector3 u = { q.x / s.r.x, q.y / s.r.y, q.z / s.r.z };
    Vector3 v = { q.x / (s.r.x * s.r.x), q.y / (s.r.y * s.r.y), q.z / (s.r.z * s.r.z) };
    float k = Vector3Length(u);
    if (k < 0.00001f) return -std::min({ s.r.x, s.r.y, s.r.z });
    return k * (k - 1) / std::max(0.00001f, Vector3Length(v));
}
Mesh SkinBody(const Model& model, bool reptile) {
    std::vector<Volume> shapes;
    auto id = [&](const std::string& name) {
        for (int i = 0; i < model.boneCount; ++i)
            if (name == model.bones[i].name) return i;
        return -1;
    };
    auto pos = [&](int i) { return model.bindPose[i].translation; };
    auto link = [&](const std::string& a, const std::string& b, float r, float end) {
        int i = id(a), j = id(b);
        if (i >= 0 && j >= 0) shapes.push_back({ pos(i), pos(j), { r, r, r }, i, j, end, false });
    };
    auto mass = [&](const char* name, Vector3 offset, Vector3 r) {
        int b = id(name);
        if (b >= 0) {
            Vector3 p = Vector3Add(pos(b), offset);
            shapes.push_back({ p, p, r, b, b, 0, true });
        }
    };
    // A continuous pelvis, abdominal wall, rib cage and trapezius, with paired pectorals.
    mass("pelvis", { 0, 0.03f, 0 }, { 0.18f, 0.16f, 0.135f });
    mass("spine_01", { 0, 0.035f, 0 }, { 0.155f, 0.19f, 0.12f });
    mass("spine_03", { 0, -0.055f, -0.005f }, { reptile ? 0.245f : 0.215f, 0.19f, reptile ? 0.155f : 0.135f });
    mass("spine_03", { -0.105f, -0.055f, 0.09f }, { 0.115f, 0.09f, 0.07f });
    mass("spine_03", { 0.105f, -0.055f, 0.09f }, { 0.115f, 0.09f, 0.07f });
    link("spine_03", "neck_01", 0.11f, reptile ? 0.095f : 0.075f);
    link("neck_01", "Head", reptile ? 0.082f : 0.065f, 0.06f);
    for (const char* side : { "l", "r" }) {
        const std::string s = side;
        link("spine_03", "upperarm_" + s, 0.12f, reptile ? 0.105f : 0.09f);
        link("upperarm_" + s, "lowerarm_" + s, reptile ? 0.098f : 0.082f, 0.055f);
        link("lowerarm_" + s, "hand_" + s, reptile ? 0.077f : 0.068f, 0.035f);
        // The original articulated hands meet these tapered wrists; reptile claws are drawn separately.
        if (reptile) {
            link("pelvis", "thigh_" + s, 0.145f, 0.12f);
            link("thigh_" + s, "calf_" + s, 0.115f, 0.075f);
            link("calf_" + s, "foot_" + s, 0.073f, 0.042f);
            link("foot_" + s, "ball_" + s, 0.055f, 0.065f);
        }
    }
    auto field = [&](Vector3 p) {
        float d = 100;
        for (const auto& s : shapes) {
            float v = Distance(s, p), h = std::max(0.055f - std::fabs(d - v), 0.0f) / 0.055f;
            d = std::min(d, v) - h * h * 0.01375f;
        }
        return d;
    };
    auto normal = [&](Vector3 p) {
        constexpr float e = 0.001f;
        return Vector3Normalize(Vector3{ field(Vector3Add(p, { e, 0, 0 })) - field(Vector3Subtract(p, { e, 0, 0 })),
                                         field(Vector3Add(p, { 0, e, 0 })) - field(Vector3Subtract(p, { 0, e, 0 })),
                                         field(Vector3Add(p, { 0, 0, e })) - field(Vector3Subtract(p, { 0, 0, e })) });
    };
    r3d::MB mb;
    std::vector<unsigned char> ids;
    std::vector<float> weights;
    const float pelvisY = pos(id("pelvis")).y, chestY = pos(id("spine_03")).y;
    auto vertex = [&](Vector3 p) {
        Vector3 n = normal(p);
        mb.p.insert(mb.p.end(), { p.x, p.y, p.z });
        mb.n.insert(mb.n.end(), { n.x, n.y, n.z }); // Subtle surface colour variation follows anatomy rather than repeating as stripes.
        float torso = std::clamp((0.22f - std::fabs(p.x)) * 24, 0.0f, 1.0f);
        float belly = torso * std::clamp((p.z + 0.015f) * 10, 0.0f, 1.0f) * std::clamp((p.y - pelvisY + 0.05f) * 12, 0.0f, 1.0f) *
                      std::clamp((chestY + 0.08f - p.y) * 12, 0.0f, 1.0f);
        Color colour = reptile ? r3d::Mix(Color{ 207, 220, 193, 255 }, Color{ 255, 246, 211, 255 }, belly) : Color{ 255, 255, 255, 255 };
        mb.c.insert(mb.c.end(), { colour.r, colour.g, colour.b, 255 });
        mb.t.insert(mb.t.end(), { p.x * 2, p.y * 2 });
        std::vector<float> w(model.boneCount, 0);
        float nearest = 100;
        for (const auto& s : shapes) nearest = std::min(nearest, Distance(s, p));
        for (const auto& s : shapes) {
            float t;
            float d = Distance(s, p, &t);
            float k = std::exp(std::max(-40.0f, -(d - nearest) * 95));
            w[s.ba] += k * (1 - t);
            w[s.bb] += k * t;
        }
        std::array<int, 4> best{};
        for (int k = 0; k < 4; ++k) {
            best[k] = (int)(std::max_element(w.begin(), w.end()) - w.begin());
            weights.push_back(w[best[k]]);
            w[best[k]] = 0;
            ids.push_back((unsigned char)best[k]);
        }
        float sum = 0;
        for (int k = 0; k < 4; ++k) sum += weights[weights.size() - 4 + k];
        for (int k = 0; k < 4; ++k) weights[weights.size() - 4 + k] /= std::max(0.00001f, sum);
    };
    auto tri = [&](Vector3 a, Vector3 b, Vector3 c) {
        Vector3 center = Vector3Scale(Vector3Add(Vector3Add(a, b), c), 1 / 3.0f);
        if (Vector3DotProduct(Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a)), normal(center)) < 0) std::swap(b, c);
        vertex(a);
        vertex(b);
        vertex(c);
    };
    Vector3 lo = { 100, 100, 100 }, hi = { -100, -100, -100 };
    for (const auto& s : shapes)
        for (Vector3 p : { s.a, s.b }) {
            float r = std::max({ s.r.x, s.r.y, s.r.z, s.end }) + 0.05f;
            lo = Vector3Min(lo, Vector3Subtract(p, { r, r, r }));
            hi = Vector3Max(hi, Vector3Add(p, { r, r, r }));
        }
    constexpr float step = 0.022f;
    const int nx = (int)std::ceil((hi.x - lo.x) / step) + 1, ny = (int)std::ceil((hi.y - lo.y) / step) + 1,
              nz = (int)std::ceil((hi.z - lo.z) / step) + 1;
    std::vector<float> grid((size_t)nx * ny * nz);
    auto at = [&](int x, int y, int z) { return ((size_t)z * ny + y) * nx + x; };
    auto point = [&](int x, int y, int z) { return Vector3{ lo.x + x * step, lo.y + y * step, lo.z + z * step }; };
    for (int z = 0; z < nz; ++z)
        for (int y = 0; y < ny; ++y)
            for (int x = 0; x < nx; ++x) grid[at(x, y, z)] = field(point(x, y, z));
    const int corner[8][3] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } };
    const int tetra[6][4] = { { 0, 5, 1, 6 }, { 0, 1, 2, 6 }, { 0, 2, 3, 6 }, { 0, 3, 7, 6 }, { 0, 7, 4, 6 }, { 0, 4, 5, 6 } };
    for (int z = 0; z < nz - 1; ++z)
        for (int y = 0; y < ny - 1; ++y)
            for (int x = 0; x < nx - 1; ++x) {
                Vector3 p[8];
                float d[8];
                int inside = 0;
                for (int k = 0; k < 8; ++k) {
                    int a = x + corner[k][0], b = y + corner[k][1], c = z + corner[k][2];
                    p[k] = point(a, b, c);
                    d[k] = grid[at(a, b, c)];
                    inside += d[k] < 0;
                }
                if (!inside || inside == 8) continue;
                auto edge = [&](int a, int b) { return Vector3Lerp(p[a], p[b], d[a] / (d[a] - d[b])); };
                for (const auto& t : tetra) {
                    int in[4], out[4], ni = 0, no = 0;
                    for (int k : t)
                        if (d[k] < 0)
                            in[ni++] = k;
                        else
                            out[no++] = k;
                    if (ni == 1) tri(edge(in[0], out[0]), edge(in[0], out[1]), edge(in[0], out[2]));
                    if (ni == 3) tri(edge(out[0], in[0]), edge(out[0], in[1]), edge(out[0], in[2]));
                    if (ni == 2) {
                        Vector3 a = edge(in[0], out[0]), b = edge(in[0], out[1]), c = edge(in[1], out[0]), d0 = edge(in[1], out[1]);
                        tri(a, b, c);
                        tri(b, d0, c);
                    }
                }
            }
    Mesh mesh = mb.Build();
    mesh.boneCount = model.boneCount;
    mesh.boneIds = (unsigned char*)MemAlloc((unsigned int)ids.size());
    std::memcpy(mesh.boneIds, ids.data(), ids.size());
    mesh.boneWeights = (float*)MemAlloc((unsigned int)(weights.size() * sizeof(float)));
    std::memcpy(mesh.boneWeights, weights.data(), weights.size() * sizeof(float));
    mesh.boneMatrices = (Matrix*)MemAlloc(mesh.boneCount * sizeof(Matrix));
    for (int i = 0; i < mesh.boneCount; ++i) mesh.boneMatrices[i] = MatrixIdentity();
    mesh.animVertices = (float*)MemAlloc(mesh.vertexCount * 3 * sizeof(float));
    mesh.animNormals = (float*)MemAlloc(mesh.vertexCount * 3 * sizeof(float));
    TraceLog(LOG_INFO, "RUINS ANATOMY %s: %d triangles, %d bones", reptile ? "lizard" : "goblin", mesh.triangleCount, mesh.boneCount);
    return mesh;
}

// Curved triangle refinement removes the flat silhouette while retaining the wolf's animation rig.
Mesh WolfMesh(const Mesh& src, const BoundingBox& bb) {
    r3d::MB mb;
    std::vector<unsigned char> ids;
    std::vector<float> weights;
    using Key = std::array<int, 3>;
    std::map<Key, Vector3> smooth;
    auto p = [&](int i) { return Vector3{ src.vertices[i * 3], src.vertices[i * 3 + 1], src.vertices[i * 3 + 2] }; };
    auto key = [&](Vector3 v) { return Key{ (int)std::round(v.x * 10000), (int)std::round(v.y * 10000), (int)std::round(v.z * 10000) }; };
    for (int t = 0; t < src.triangleCount; ++t) {
        int a = src.indices ? src.indices[t * 3] : t * 3, b = src.indices ? src.indices[t * 3 + 1] : t * 3 + 1,
            c = src.indices ? src.indices[t * 3 + 2] : t * 3 + 2;
        Vector3 n = Vector3CrossProduct(Vector3Subtract(p(b), p(a)), Vector3Subtract(p(c), p(a)));
        for (int i : { a, b, c }) smooth[key(p(i))] = Vector3Add(smooth[key(p(i))], n);
    }
    const float height = bb.max.y - bb.min.y, span = bb.max.z - bb.min.z;
    auto anatomy = [&](Vector3 v) {
        float y = (v.y - bb.min.y) / height, z = (v.z - bb.min.z) / span;
        auto g = [](float x, float c, float s) { return std::exp(-std::pow((x - c) / s, 2.0f)); };
        // Deep rib cage, tucked abdomen, muscular haunches and fuller neck. Paw contacts stay fixed.
        float body = g(y, 0.64f, 0.23f);
        v.x *= 1 + body * (0.16f * g(z, 0.61f, 0.16f) + 0.13f * g(z, 0.30f, 0.12f) - 0.10f * g(z, 0.46f, 0.09f));
        v.y += height * body * (0.026f * g(z, 0.63f, 0.13f) + 0.045f * g(z, 0.45f, 0.10f) * (1 - y));
        return v;
    };
    for (int t = 0; t < src.triangleCount; ++t) {
        int idx[3];
        Vector3 v[3], n[3];
        for (int k = 0; k < 3; ++k) {
            idx[k] = src.indices ? src.indices[t * 3 + k] : t * 3 + k;
            v[k] = p(idx[k]);
            n[k] = Vector3Normalize(smooth[key(v[k])]);
        }
        auto emit = [&](float u, float w) {
            float b[3] = { 1 - u - w, u, w };
            Vector3 q = {}, normal = {};
            for (int k = 0; k < 3; ++k) {
                q = Vector3Add(q, Vector3Scale(v[k], b[k]));
                normal = Vector3Add(normal, Vector3Scale(n[k], b[k]));
            }
            Vector3 curved = {};
            for (int k = 0; k < 3; ++k) {
                Vector3 plane = Vector3Subtract(q, Vector3Scale(n[k], Vector3DotProduct(Vector3Subtract(q, v[k]), n[k])));
                curved = Vector3Add(curved, Vector3Scale(plane, b[k]));
            }
            Vector3 base = Vector3Lerp(q, curved, 0.65f);
            q = anatomy(base);
            normal = Vector3Normalize(normal); // Recompute the normal under the anatomical deformation's local Jacobian.
            Vector3 tangent =
                        Vector3Normalize(Vector3CrossProduct(normal, std::fabs(normal.y) < 0.9f ? Vector3{ 0, 1, 0 } : Vector3{ 1, 0, 0 })),
                    bitangent = Vector3CrossProduct(normal, tangent);
            Vector3 da = Vector3Subtract(anatomy(Vector3Add(base, Vector3Scale(tangent, 0.001f))),
                                         anatomy(Vector3Subtract(base, Vector3Scale(tangent, 0.001f))));
            Vector3 db = Vector3Subtract(anatomy(Vector3Add(base, Vector3Scale(bitangent, 0.001f))),
                                         anatomy(Vector3Subtract(base, Vector3Scale(bitangent, 0.001f))));
            normal = Vector3Normalize(Vector3CrossProduct(da, db));
            mb.p.insert(mb.p.end(), { q.x, q.y, q.z });
            mb.n.insert(mb.n.end(), { normal.x, normal.y, normal.z });
            mb.c.insert(mb.c.end(), { 255, 255, 255, 255 });
            Vector2 uv{};
            for (int k = 0; k < 3; ++k)
                if (src.texcoords) {
                    uv.x += src.texcoords[idx[k] * 2] * b[k];
                    uv.y += src.texcoords[idx[k] * 2 + 1] * b[k];
                }
            mb.t.insert(mb.t.end(), { uv.x, uv.y });
            std::array<float, 256> bw{};
            for (int k = 0; k < 3; ++k)
                for (int j = 0; j < 4; ++j) bw[src.boneIds[idx[k] * 4 + j]] += src.boneWeights[idx[k] * 4 + j] * b[k];
            float total = 0;
            for (int j = 0; j < 4; ++j) {
                int i = (int)(std::max_element(bw.begin(), bw.end()) - bw.begin());
                ids.push_back((unsigned char)i);
                weights.push_back(bw[i]);
                total += bw[i];
                bw[i] = 0;
            }
            for (int j = 0; j < 4; ++j) weights[weights.size() - 4 + j] /= std::max(0.00001f, total);
        };
        constexpr int split = 3;
        for (int i = 0; i < split; ++i)
            for (int j = 0; j < split - i; ++j) {
                float a = i / (float)split, b = j / (float)split, c = (i + 1) / (float)split, d = (j + 1) / (float)split;
                emit(a, b);
                emit(c, b);
                emit(a, d);
                if (i + j < split - 1) {
                    emit(c, b);
                    emit(c, d);
                    emit(a, d);
                }
            }
    }
    Mesh dst = mb.Build();
    dst.boneCount = src.boneCount;
    dst.boneIds = (unsigned char*)MemAlloc((unsigned int)ids.size());
    std::memcpy(dst.boneIds, ids.data(), ids.size());
    dst.boneWeights = (float*)MemAlloc((unsigned int)(weights.size() * sizeof(float)));
    std::memcpy(dst.boneWeights, weights.data(), weights.size() * sizeof(float));
    dst.boneMatrices = (Matrix*)MemAlloc(dst.boneCount * sizeof(Matrix));
    for (int i = 0; i < dst.boneCount; ++i) dst.boneMatrices[i] = MatrixIdentity();
    dst.animVertices = (float*)MemAlloc(dst.vertexCount * 3 * sizeof(float));
    dst.animNormals = (float*)MemAlloc(dst.vertexCount * 3 * sizeof(float));
    return dst;
}
}

void Renderer::BuildRuinsAnatomy() {
    if (goblinH.ok && !goblinH.m.empty()) {
        ruinsGoblinBody = SkinBody(goblinH.m[0], false);
        ruinsLizardBody = SkinBody(goblinH.m[0], true);
    }
    if (goblinH.ok && !goblinH.m.empty()) {
        const Model& body = goblinH.m[0];
        r3d::MB mb;
        std::vector<unsigned char> ids;
        std::vector<float> weights;
        auto handBone = [&](int i) {
            std::string n = body.bones[i].name;
            return n.find("hand_") == 0 || n.find("index_") == 0 || n.find("middle_") == 0 || n.find("ring_") == 0 ||
                   n.find("pinky_") == 0 || n.find("thumb_") == 0;
        };
        for (int m = 0; m < body.meshCount; ++m) {
            const Mesh& src = body.meshes[m];
            for (int t = 0; t < src.triangleCount; ++t) {
                int indices[3];
                float minimum = 1;
                for (int k = 0; k < 3; ++k) {
                    int i = indices[k] = src.indices ? src.indices[t * 3 + k] : t * 3 + k;
                    float sum = 0;
                    for (int j = 0; j < 4; ++j)
                        if (handBone(src.boneIds[i * 4 + j])) sum += src.boneWeights[i * 4 + j];
                    minimum = std::min(minimum, sum);
                }
                if (minimum < 0.60f) continue;
                for (int i : indices) {
                    mb.p.insert(mb.p.end(), src.vertices + i * 3, src.vertices + i * 3 + 3);
                    mb.n.insert(mb.n.end(), src.normals + i * 3, src.normals + i * 3 + 3);
                    mb.c.insert(mb.c.end(), { 255, 255, 255, 255 });
                    mb.t.insert(mb.t.end(), { 0, 0 });
                    ids.insert(ids.end(), src.boneIds + i * 4, src.boneIds + i * 4 + 4);
                    weights.insert(weights.end(), src.boneWeights + i * 4, src.boneWeights + i * 4 + 4);
                }
            }
        }
        ruinsGoblinHands = mb.Build();
        auto& mesh = ruinsGoblinHands;
        mesh.boneCount = body.boneCount;
        mesh.boneIds = (unsigned char*)MemAlloc((unsigned int)ids.size());
        std::memcpy(mesh.boneIds, ids.data(), ids.size());
        mesh.boneWeights = (float*)MemAlloc((unsigned int)(weights.size() * sizeof(float)));
        std::memcpy(mesh.boneWeights, weights.data(), weights.size() * sizeof(float));
        mesh.boneMatrices = (Matrix*)MemAlloc(mesh.boneCount * sizeof(Matrix));
        mesh.animVertices = (float*)MemAlloc(mesh.vertexCount * 3 * sizeof(float));
        mesh.animNormals = (float*)MemAlloc(mesh.vertexCount * 3 * sizeof(float));
    }
    if (wolfRig.ok) {
        BoundingBox box = GetModelBoundingBox(wolfRig.m);
        for (int i = 0; i < wolfRig.m.meshCount; ++i) ruinsWolfMeshes.push_back(WolfMesh(wolfRig.m.meshes[i], box));
    }
    for (Mesh* mesh : { &ruinsGoblinBody, &ruinsLizardBody, &ruinsGoblinHands })
        if (mesh->vertexCount) WeldSkin(*mesh);
    for (auto& mesh : ruinsWolfMeshes) WeldSkin(mesh);
    for (auto& model : trollLimbs) {
        r3d::MB mb;
        for (int i = 0; i < 28 * 24 * 2; ++i) mb.Tri({ 0, 0, 0 }, { 0.001f, 0, 0 }, { 0, 0.001f, 0 }, WHITE);
        model = LoadModelFromMesh(mb.Build());
        model.materials[0].shader = lit;
        model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = ruinsEnemyTextures[1][0];
        model.materials[0].maps[MATERIAL_MAP_NORMAL].texture = ruinsEnemyTextures[1][1];
    }
}

void Renderer::DrawRuinsBody(bool reptile, const Matrix& root, Color tint, int form) {
    if (goblinH.m.empty()) return;
    Mesh& mesh = reptile ? ruinsLizardBody : ruinsGoblinBody;
    if (!mesh.vertexCount) return;
    Model body = goblinH.m[0];
    body.meshCount = 1;
    body.meshes = &mesh;
    int mapping = 0;
    body.meshMaterial = &mapping;
    Material material = LoadMaterialDefault();
    material.shader = shadowPass ? depthSh : lit;
    material.maps[MATERIAL_MAP_DIFFUSE].texture = reptile ? lizardSkin[form][0] : ruinsEnemyTextures[1][0];
    material.maps[MATERIAL_MAP_NORMAL].texture = reptile ? lizardDetail[form][0] : ruinsEnemyTextures[1][1];
    body.materialCount = 1;
    body.materials = &material;
    UpdateModelAnimationBones(body, goblinH.scratch[0], 0);
    SkinRuinsMesh(mesh);
    if (!shadowPass) {
        float detail = reptile ? 5.0f : 6.0f, fill = 0.10f, gloss = reptile ? 0.19f : 0.08f;
        SetShaderValue(lit, locSurfaceDetail, &detail, SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit, locEnemyFill, &fill, SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit, locSurfaceGloss, &gloss, SHADER_UNIFORM_FLOAT);
    }
    Part(body, root, tint);
    if (ruinsGoblinHands.vertexCount) {
        body.meshes = &ruinsGoblinHands;
        UpdateModelAnimationBones(body, goblinH.scratch[0], 0);
        SkinRuinsMesh(ruinsGoblinHands);
        Part(body, root, tint);
    }
    // Only the temporary material maps belong to this draw; textures and shader are shared.
    MemFree(material.maps);
    if (!shadowPass) {
        float zero = 0;
        SetShaderValue(lit, locSurfaceDetail, &zero, SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit, locEnemyFill, &zero, SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit, locSurfaceGloss, &zero, SHADER_UNIFORM_FLOAT);
    }
}

void Renderer::DrawTrollLimb(int slot, Vector3 a, Vector3 b, Vector3 c, float ra, float rb, float rc, const Matrix& root, Color colour) {
    Mesh& mesh = trollLimbs[slot].meshes[0];
    int cursor = 0;
    const Vector3 reference = std::fabs(Vector3Normalize(Vector3Subtract(c, a)).z) < 0.9f ? Vector3{ 0, 0, 1 } : Vector3{ 1, 0, 0 };
    auto center = [&](float u) {
        float t = u * 2;
        bool upper = t <= 1;
        if (!upper) t -= 1;
        Vector3 start = upper ? a : b, end = upper ? b : c;
        Vector3 m0 = upper ? Vector3Subtract(b, a) : Vector3Scale(Vector3Subtract(c, a), 0.5f);
        Vector3 m1 = upper ? Vector3Scale(Vector3Subtract(c, a), 0.5f) : Vector3Subtract(c, b);
        float t2 = t * t, t3 = t2 * t;
        return Vector3Add(Vector3Add(Vector3Scale(start, 2 * t3 - 3 * t2 + 1), Vector3Scale(m0, t3 - 2 * t2 + t)),
                          Vector3Add(Vector3Scale(end, -2 * t3 + 3 * t2), Vector3Scale(m1, t3 - t2)));
    };
    auto shape = [&](float u, float angle) {
        float t = u * 2;
        float r;
        if (t <= 1) {
            float h = t * t * (3 - 2 * t);
            r = ra + (rb - ra) * h;
        } else {
            t -= 1;
            float h = t * t * (3 - 2 * t);
            r = rb + (rc - rb) * h;
        }
        Vector3 tangent = Vector3Normalize(Vector3Subtract(center(std::min(1.0f, u + 0.001f)), center(std::max(0.0f, u - 0.001f))));
        Vector3 side = Vector3Normalize(Vector3CrossProduct(tangent, reference)),
                other = Vector3Normalize(Vector3CrossProduct(tangent, side));
        // Continuous tangents carry the muscle volume through the bend instead of forming an angular elbow seam.
        r *= 1 + 0.14f * std::pow(std::sin(PI * u * 2), 2.0f) -
             0.035f * std::exp(-std::pow((u - 0.5f) * 25, 2.0f)) * (0.5f + 0.5f * std::cos(angle));
        float cap = std::min(1.0f, std::min(u, 1 - u) * 12 + 0.05f);
        return Vector3Add(center(u),
                          Vector3Add(Vector3Scale(side, std::cos(angle) * r * cap), Vector3Scale(other, std::sin(angle) * r * 0.9f * cap)));
    };
    auto emit = [&](float u, float angle) {
        Vector3 p = shape(u, angle),
                du = Vector3Subtract(shape(std::min(1.0f, u + 0.001f), angle), shape(std::max(0.0f, u - 0.001f), angle)),
                da = Vector3Subtract(shape(u, angle + 0.001f), shape(u, angle - 0.001f));
        Vector3 n = Vector3Normalize(Vector3CrossProduct(da, du));
        for (int k = 0; k < 3; ++k) {
            mesh.vertices[cursor * 3 + k] = k == 0 ? p.x : k == 1 ? p.y : p.z;
            mesh.normals[cursor * 3 + k] = k == 0 ? n.x : k == 1 ? n.y : n.z;
        }
        ++cursor;
    };
    for (int i = 0; i < 28; ++i)
        for (int j = 0; j < 24; ++j) {
            float u = i / 28.0f, v = (i + 1) / 28.0f, x = j * 2 * PI / 24, y = (j + 1) * 2 * PI / 24;
            emit(u, x);
            emit(u, y);
            emit(v, y);
            emit(u, x);
            emit(v, y);
            emit(v, x);
        }
    UpdateMeshBuffer(mesh, 0, mesh.vertices, mesh.vertexCount * 3 * sizeof(float), 0);
    UpdateMeshBuffer(mesh, 2, mesh.normals, mesh.vertexCount * 3 * sizeof(float), 0);
    Part(trollLimbs[slot], root, colour);
}

void Renderer::UnloadRuinsAnatomy() {
    for (auto* m : { &ruinsGoblinBody, &ruinsLizardBody, &ruinsGoblinHands })
        if (m->vertexCount) {
            UnloadMesh(*m);
            *m = {};
        }
    for (auto& m : ruinsWolfMeshes) UnloadMesh(m);
    ruinsWolfMeshes.clear();
    for (auto& m : trollLimbs)
        if (m.meshCount) {
            m.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = {};
            m.materials[0].maps[MATERIAL_MAP_NORMAL].texture = {};
            UnloadModel(m);
            m = {};
        }
}

// raylib's CPU normal skinning includes bone translation. These bodies need only the
// rotational part; otherwise a raised arm acquires a false highlight at the elbow.
void Renderer::FixRuinsNormals(Mesh& mesh) {
    for (int i = 0; i < mesh.vertexCount; ++i) {
        Vector3 n = { mesh.normals[i * 3], mesh.normals[i * 3 + 1], mesh.normals[i * 3 + 2] }, sum = {};
        for (int j = 0; j < 4; ++j) {
            float w = mesh.boneWeights[i * 4 + j];
            if (w <= 0) continue;
            Matrix m = mesh.boneMatrices[mesh.boneIds[i * 4 + j]];
            Vector3 q = Vector3Transform(n, m);
            q = Vector3Subtract(q, { m.m12, m.m13, m.m14 });
            sum = Vector3Add(sum, Vector3Scale(q, w));
        }
        sum = Vector3Normalize(sum);
        mesh.animNormals[i * 3] = sum.x;
        mesh.animNormals[i * 3 + 1] = sum.y;
        mesh.animNormals[i * 3 + 2] = sum.z;
    }
    UpdateMeshBuffer(mesh, 2, mesh.animNormals, mesh.vertexCount * 3 * sizeof(float), 0);
}

bool Renderer::CheckRuinsAnatomy() {
    FILE* report = std::fopen("anatomy-check.txt", "w");
    int checks = 0, bad = 0, poses = 0;
    auto check = [&](bool ok) {
        ++checks;
        if (!ok) ++bad;
    };
    auto inspect = [&](const Mesh& mesh, bool animated) {
        check(mesh.vertexCount > 0 && (mesh.indices || mesh.vertexCount == mesh.triangleCount * 3));
        if (mesh.indices)
            for (int i = 0; i < mesh.triangleCount * 3; ++i) check(mesh.indices[i] < mesh.vertexCount);
        for (int i = 0; i < mesh.vertexCount; ++i) {
            const float* v = animated ? mesh.animVertices : mesh.vertices;
            const float* n = animated ? mesh.animNormals : mesh.normals;
            for (int k = 0; k < 3; ++k) check(std::isfinite(v[i * 3 + k]) && std::fabs(v[i * 3 + k]) < 30 && std::isfinite(n[i * 3 + k]));
            float sum = 0;
            for (int j = 0; j < 4; ++j) {
                float w = mesh.boneWeights[i * 4 + j];
                check(std::isfinite(w) && w >= 0 && w <= 1 && mesh.boneIds[i * 4 + j] < mesh.boneCount);
                sum += w;
            }
            check(std::fabs(sum - 1) < 0.001f);
            float length = Vector3Length({ n[i * 3], n[i * 3 + 1], n[i * 3 + 2] });
            check(length > 0.9f && length < 1.1f);
        }
    };
    for (auto* mesh : { &ruinsGoblinBody, &ruinsLizardBody, &ruinsGoblinHands }) {
        inspect(*mesh, false);
        if (report)
            std::fprintf(report, "humanoid triangles %d vertices %d bones %d\n", mesh->triangleCount, mesh->vertexCount, mesh->boneCount);
    }
    for (const auto& mesh : ruinsWolfMeshes) inspect(mesh, false);
    if (goblinH.ok)
        for (int clip = 0; clip < (int)heroAnims.size(); ++clip)
            for (float fraction : { 0.0f, 0.5f, 0.95f }) {
                CreatureAnim state;
                state.cur = clip;
                state.blend = 1;
                state.t = heroAnims[clip].frames / heroAnims[clip].fps * fraction;
                HumanPose(goblinH, state, 0.38f);
                for (Mesh* mesh : { &ruinsGoblinBody, &ruinsLizardBody, &ruinsGoblinHands }) {
                    Model body = goblinH.m[0];
                    body.meshes = mesh;
                    body.meshCount = 1;
                    UpdateModelAnimationBones(body, goblinH.scratch[0], 0);
                    SkinRuinsMesh(*mesh);
                    inspect(*mesh, true);
                    ++poses;
                }
            }
    Mesh* original = wolfRig.m.meshes;
    if (!ruinsWolfMeshes.empty()) wolfRig.m.meshes = ruinsWolfMeshes.data();
    if (wolfRig.ok)
        for (int clip = 0; clip < (int)wolfRig.clips.size(); ++clip)
            for (float fraction : { 0.0f, 0.5f, 0.95f }) {
                CreatureAnim state;
                state.cur = clip;
                state.blend = 1;
                state.t = wolfRig.clips[clip].frames / wolfRig.clips[clip].fps * fraction;
                RigPose(wolfRig, state);
                for (auto& mesh : ruinsWolfMeshes) {
                    FixRuinsNormals(mesh);
                    inspect(mesh, true);
                    ++poses;
                }
            }
    wolfRig.m.meshes = original;
    for (int slot = 0; slot < 4; ++slot)
        for (Vector3 bend : { Vector3{ 0.1f, 0.6f, 0 }, Vector3{ 0.6f, 0.5f, 0.2f }, Vector3{ -0.4f, 0.5f, -0.1f } }) {
            DrawTrollLimb(slot, { 0, 1, 0 }, bend, { 0, 0, 0 }, 0.3f, 0.22f, 0.15f, MatrixIdentity(), WHITE);
            const Mesh& mesh = trollLimbs[slot].meshes[0];
            for (int i = 0; i < mesh.vertexCount * 3; ++i) check(std::isfinite(mesh.vertices[i]) && std::isfinite(mesh.normals[i]));
            ++poses;
        }
    if (report) {
        std::fprintf(report, "%d checks; %d sampled mesh poses; %d failures\n", checks, poses, bad);
        std::fclose(report);
    }
    return bad == 0;
}

// Skin position and normal together, uploading each once. The normals never inherit translation.
void Renderer::SkinRuinsMesh(Mesh& mesh) {
    for (int i = 0; i < mesh.vertexCount; ++i) {
        Vector3 p = { mesh.vertices[i * 3], mesh.vertices[i * 3 + 1], mesh.vertices[i * 3 + 2] },
                n = { mesh.normals[i * 3], mesh.normals[i * 3 + 1], mesh.normals[i * 3 + 2] }, position = {}, normal = {};
        for (int j = 0; j < 4; ++j) {
            float w = mesh.boneWeights[i * 4 + j];
            if (w <= 0) continue;
            const Matrix& m = mesh.boneMatrices[mesh.boneIds[i * 4 + j]];
            position = Vector3Add(position, Vector3Scale(Vector3Transform(p, m), w));
            Vector3 q = { m.m0 * n.x + m.m4 * n.y + m.m8 * n.z, m.m1 * n.x + m.m5 * n.y + m.m9 * n.z,
                          m.m2 * n.x + m.m6 * n.y + m.m10 * n.z };
            normal = Vector3Add(normal, Vector3Scale(q, w));
        }
        normal = Vector3Normalize(normal);
        mesh.animVertices[i * 3] = position.x;
        mesh.animVertices[i * 3 + 1] = position.y;
        mesh.animVertices[i * 3 + 2] = position.z;
        mesh.animNormals[i * 3] = normal.x;
        mesh.animNormals[i * 3 + 1] = normal.y;
        mesh.animNormals[i * 3 + 2] = normal.z;
    }
    UpdateMeshBuffer(mesh, 0, mesh.animVertices, mesh.vertexCount * 3 * sizeof(float), 0);
    UpdateMeshBuffer(mesh, 2, mesh.animNormals, mesh.vertexCount * 3 * sizeof(float), 0);
}
