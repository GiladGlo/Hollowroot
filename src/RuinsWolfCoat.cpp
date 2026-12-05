// Short underfur and longer guard hairs attached to the animated wolf triangles.
#include "R3DInternal.h"

void Renderer::BuildRuinsWolfCoat() {
    if (!wolfRig.ok) return;
    float total = 0;
    struct Face {
        int mesh, a, b, c;
        float end;
    };
    std::vector<Face> faces;
    for (int m = 0; m < wolfRig.m.meshCount; ++m) {
        const Mesh& mesh = wolfRig.m.meshes[m];
        for (int t = 0; t < mesh.triangleCount; ++t) {
            int a = mesh.indices ? mesh.indices[t * 3] : t * 3, b = mesh.indices ? mesh.indices[t * 3 + 1] : t * 3 + 1,
                c = mesh.indices ? mesh.indices[t * 3 + 2] : t * 3 + 2;
            auto P = [&](int i) { return Vector3{ mesh.vertices[i * 3], mesh.vertices[i * 3 + 1], mesh.vertices[i * 3 + 2] }; };
            float area = Vector3Length(Vector3CrossProduct(Vector3Subtract(P(b), P(a)), Vector3Subtract(P(c), P(a)))) * 0.5f;
            if (area < 0.000001f) continue;
            total += area;
            faces.push_back({ m, a, b, c, total });
        }
    }
    if (faces.empty()) return;
    const BoundingBox bb = GetModelBoundingBox(wolfRig.m);
    const float span = bb.max.z - bb.min.z;
    r3d::MB mb;
    for (int i = 0; i < 2600; ++i) {
        float area = r3d::H(i, 1, 991) * total;
        auto f = std::lower_bound(faces.begin(), faces.end(), area, [](const Face& f, float n) { return f.end < n; });
        if (f == faces.end()) f = faces.end() - 1;
        float u = r3d::H(i, 2, 991), v = r3d::H(i, 3, 991);
        if (u + v > 1) {
            u = 1 - u;
            v = 1 - v;
        }
        const Mesh& mesh = wolfRig.m.meshes[f->mesh];
        auto P = [&](int k) { return Vector3{ mesh.vertices[k * 3], mesh.vertices[k * 3 + 1], mesh.vertices[k * 3 + 2] }; };
        Vector3 p = Vector3Add(Vector3Scale(P(f->a), 1 - u - v), Vector3Add(Vector3Scale(P(f->b), u), Vector3Scale(P(f->c), v)));
        const float yn = (p.y - bb.min.y) / std::max(0.001f, bb.max.y - bb.min.y), zn = (p.z - bb.min.z) / std::max(0.001f, span);
        // Clear nose, inner mouth and toe pads; keep the longest fur on the neck and spine.
        if (yn < 0.14f || (zn > 0.85f && yn > 0.48f)) continue;
        float length = span * (0.009f + 0.012f * r3d::H(i, 4, 991)) * (yn > 0.6f ? 1.35f : 1);
        Color coat = r3d::Mix(Color{ 174, 161, 135, 255 }, Color{ 61, 65, 58, 255 }, std::clamp((yn - 0.35f) * 1.1f, 0.0f, 0.8f));
        coat = r3d::Shade(coat, 0.78f + 0.3f * r3d::H(i, 5, 991));
        wolfCoatAnchors.push_back({ f->mesh, f->a, f->b, f->c, u, v, length, coat });
        for (int t = 0; t < 4; ++t) mb.Tri({ 0, 0, 0 }, { 0.001f, 0, 0 }, { 0, 0.001f, 0 }, coat);
    }
    ruinsWolfCoat = LoadModelFromMesh(mb.Build());
    ruinsWolfCoat.materials[0].shader = lit;
}

void Renderer::DrawRuinsWolfCoat(const Matrix& root, Color tint) {
    if (!ruinsWolfCoat.meshCount) return;
    Mesh& dst = ruinsWolfCoat.meshes[0];
    int cursor = 0;
    for (const auto& a : wolfCoatAnchors) {
        const Mesh& src = wolfRig.m.meshes[a.mesh];
        const float* v = src.animVertices ? src.animVertices : src.vertices;
        const float* n = src.animNormals ? src.animNormals : src.normals;
        auto blend = [&](const float* data) {
            Vector3 p{};
            const int ids[3] = { a.a, a.b, a.c };
            const float w[3] = { 1 - a.u - a.v, a.u, a.v };
            for (int k = 0; k < 3; ++k) {
                p.x += data[ids[k] * 3] * w[k];
                p.y += data[ids[k] * 3 + 1] * w[k];
                p.z += data[ids[k] * 3 + 2] * w[k];
            }
            return p;
        };
        Vector3 normal = Vector3Normalize(blend(n)), p = Vector3Add(blend(v), Vector3Scale(normal, a.length * 0.06f));
        Vector3 comb = Vector3Normalize(Vector3Add(Vector3Scale(normal, 0.75f), Vector3{ 0, 0.10f, -0.42f }));
        Vector3 axis = Vector3Normalize(Vector3CrossProduct(comb, { 0.13f, 1, 0.17f }));
        Vector3 axis2 = Vector3Normalize(Vector3CrossProduct(comb, axis));
        auto emit = [&](Vector3 q) {
            dst.vertices[cursor * 3] = q.x;
            dst.vertices[cursor * 3 + 1] = q.y;
            dst.vertices[cursor * 3 + 2] = q.z;
            dst.normals[cursor * 3] = normal.x;
            dst.normals[cursor * 3 + 1] = normal.y;
            dst.normals[cursor * 3 + 2] = normal.z;
            ++cursor;
        };
        for (Vector3 side : { axis, axis2 }) {
            Vector3 l = Vector3Add(p, Vector3Scale(side, a.length * 0.11f)), r = Vector3Subtract(p, Vector3Scale(side, a.length * 0.11f)),
                    tip = Vector3Add(p, Vector3Scale(comb, a.length));
            emit(l);
            emit(r);
            emit(tip);
            emit(r);
            emit(l);
            emit(tip);
        }
    }
    UpdateMeshBuffer(dst, 0, dst.vertices, dst.vertexCount * 3 * (int)sizeof(float), 0);
    UpdateMeshBuffer(dst, 2, dst.normals, dst.vertexCount * 3 * (int)sizeof(float), 0);
    Part(ruinsWolfCoat, root, tint);
}
