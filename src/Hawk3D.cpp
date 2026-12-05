// A skeleton-bound raptor with layered vanes, separated flight feathers and anatomical face/feet.
#include "R3DInternal.h"
#include <array>
#include <type_traits>

namespace {
struct BirdMesh {
    r3d::MB data;
    std::vector<unsigned char> ids;
    std::vector<float> weights, flex;
    std::vector<unsigned short> indices;
    int Vertex(Vector3 p, Vector3 n, Color colour, Vector2 uv, int a, int b = -1, float blend = 0, float bend = 0) {
        int index = (int)data.p.size() / 3;
        data.p.insert(data.p.end(), { p.x, p.y, p.z });
        data.n.insert(data.n.end(), { n.x, n.y, n.z });
        data.c.insert(data.c.end(), { colour.r, colour.g, colour.b, 255 });
        data.t.insert(data.t.end(), { uv.x, uv.y });
        ids.insert(ids.end(), { (unsigned char)a, (unsigned char)(b < 0 ? a : b), 0, 0 });
        weights.insert(weights.end(), { 1 - blend, blend, 0, 0 });
        flex.insert(flex.end(), { bend, 0 });
        return index;
    }
    void Tri(int a, int b, int c) {
        auto p = [&](int i) { return Vector3{ data.p[i * 3], data.p[i * 3 + 1], data.p[i * 3 + 2] }; };
        if (Vector3LengthSqr(Vector3CrossProduct(Vector3Subtract(p(b), p(a)), Vector3Subtract(p(c), p(a)))) < 1e-14f) return;
        indices.insert(indices.end(), { (unsigned short)a, (unsigned short)b, (unsigned short)c });
    }
    void Quad(int a, int b, int c, int d) {
        Tri(a, b, c);
        Tri(a, c, d);
    }
    Model Build(int bones) {
        Mesh mesh{};
        mesh.vertexCount = (int)data.p.size() / 3;
        mesh.triangleCount = (int)indices.size() / 3;
        mesh.boneCount = bones;
        auto copy = [](const auto& source) {
            using T = typename std::decay_t<decltype(source)>::value_type;
            T* p = (T*)MemAlloc((unsigned int)(source.size() * sizeof(T)));
            std::memcpy(p, source.data(), source.size() * sizeof(T));
            return p;
        };
        mesh.vertices = copy(data.p);
        mesh.normals = copy(data.n);
        mesh.colors = copy(data.c);
        mesh.texcoords = copy(data.t);
        mesh.texcoords2 = copy(flex);
        mesh.indices = copy(indices);
        mesh.boneIds = copy(ids);
        mesh.boneWeights = copy(weights);
        mesh.animVertices = copy(data.p);
        mesh.animNormals = copy(data.n);
        mesh.boneMatrices = (Matrix*)MemAlloc(bones * sizeof(Matrix));
        for (int i = 0; i < bones; ++i) mesh.boneMatrices[i] = MatrixIdentity();
        UploadMesh(&mesh, true);
        return LoadModelFromMesh(mesh);
    }
};
struct Section {
    float z, y, xr, yr;
    int bone;
};
struct BirdLoft {
    std::vector<Section> s;
    Vector3 Point(float u, float angle) const {
        float q = std::clamp(u, 0.0f, 1.0f) * (s.size() - 1);
        int i = std::min((int)s.size() - 2, (int)q);
        float t = q - i;
        auto value = [&](float Section::* member) {
            float a = s[std::max(0, i - 1)].*member, b = s[i].*member, c = s[i + 1].*member,
                  d = s[std::min((int)s.size() - 1, i + 2)].*member;
            return 0.5f * ((2 * b) + (-a + c) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (-a + 3 * b - 3 * c + d) * t * t * t);
        };
        return { std::cos(angle) * std::max(0.002f, value(&Section::xr)),
                 value(&Section::y) + std::sin(angle) * std::max(0.002f, value(&Section::yr)), value(&Section::z) };
    }
    Vector3 Normal(float u, float angle) const {
        Vector3 du = Vector3Subtract(Point(std::min(1.0f, u + 0.001f), angle), Point(std::max(0.0f, u - 0.001f), angle)),
                da = Vector3Subtract(Point(u, angle + 0.002f), Point(u, angle - 0.002f));
        return Vector3Normalize(Vector3CrossProduct(du, da));
    }
    void Bones(float u, int& a, int& b, float& w) const {
        float q = std::clamp(u, 0.0f, 1.0f) * (s.size() - 1);
        int i = std::min((int)s.size() - 2, (int)q);
        a = s[i].bone;
        b = s[i + 1].bone;
        w = q - i;
    }
};
Color Plumage(Vector3 n, float u, int variation = 0) {
    float underside = std::clamp((-n.y - 0.10f) * 1.7f, 0.0f, 1.0f);
    Color c = r3d::Mix(Color{ 94, 64, 39, 255 }, Color{ 223, 202, 163, 255 }, underside);
    if (u > 0.76f) c = r3d::Mix(c, Color{ 143, 111, 74, 255 }, 0.45f);
    return r3d::Shade(c, 0.90f + 0.12f * r3d::H(variation, 4, 31));
}
void AddLoft(BirdMesh& mesh, const BirdLoft& loft, int rings, int sides, Color colour, bool plumage = false) {
    int base = (int)mesh.data.p.size() / 3;
    for (int i = 0; i <= rings; ++i)
        for (int j = 0; j <= sides; ++j) {
            float u = i / (float)rings, a = 2 * PI * j / sides;
            Vector3 p = loft.Point(u, a), n = loft.Normal(u, a);
            int b, c;
            float w;
            loft.Bones(u, b, c, w);
            mesh.Vertex(p, n, plumage ? Plumage(n, u, i * 17 + j) : colour,
                        plumage ? Vector2{ .52f + j / (float)sides * .46f, .52f + u * .46f } : Vector2{ j / (float)sides * 4, u * 10 }, b,
                        c, w);
        }
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < sides; ++j) {
            int a = base + i * (sides + 1) + j, b = a + sides + 1;
            mesh.Quad(a, b, b + 1, a + 1);
        }
    for (int end : { 0, rings }) {
        Vector3 c = { 0, loft.Point(end / (float)rings, 0).y, loft.Point(end / (float)rings, 0).z };
        int bone = loft.s[end == 0 ? 0 : loft.s.size() - 1].bone;
        int center = mesh.Vertex(c, { 0, 0, end == 0 ? 1.0f : -1.0f }, colour, { 0, 0 }, bone);
        for (int j = 0; j < sides; ++j) {
            int a = base + end * (sides + 1) + j;
            if (end == 0)
                mesh.Tri(center, a + 1, a);
            else
                mesh.Tri(center, a, a + 1);
        }
    }
}

void Ellipsoid(BirdMesh& mesh, Vector3 center, Vector3 radius, Color colour, int bone, int rings = 12, int sides = 20) {
    int base = (int)mesh.data.p.size() / 3;
    for (int i = 0; i <= rings; ++i)
        for (int j = 0; j <= sides; ++j) {
            float v = i / (float)rings, a = j * 2 * PI / sides, p = -PI / 2 + PI * v;
            Vector3 d = { std::cos(p) * std::cos(a), std::sin(p), std::cos(p) * std::sin(a) };
            Vector3 n = Vector3Normalize({ d.x / radius.x, d.y / radius.y, d.z / radius.z });
            mesh.Vertex(Vector3Add(center, Vector3Multiply(d, radius)), n, colour, { j / (float)sides, v }, bone);
        }
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < sides; ++j) {
            int a = base + i * (sides + 1) + j, b = a + sides + 1;
            mesh.Quad(a, b, b + 1, a + 1);
        }
}
void Tube(BirdMesh& mesh, Vector3 a, Vector3 b, float ra, float rb, Color colour, int boneA, int boneB, int rings = 10) {
    Vector3 axis = Vector3Normalize(Vector3Subtract(b, a));
    Vector3 side = Vector3Normalize(Vector3CrossProduct(axis, std::fabs(axis.y) < 0.9f ? Vector3{ 0, 1, 0 } : Vector3{ 1, 0, 0 })),
            up = Vector3CrossProduct(axis, side);
    int base = (int)mesh.data.p.size() / 3;
    constexpr int sides = 12;
    for (int i = 0; i <= rings; ++i)
        for (int j = 0; j <= sides; ++j) {
            float u = i / (float)rings, t = j * 2 * PI / sides, r = ra + (rb - ra) * u;
            Vector3 n = Vector3Add(Vector3Scale(side, std::cos(t)), Vector3Scale(up, std::sin(t)));
            Vector3 p = Vector3Add(Vector3Lerp(a, b, u), Vector3Scale(n, r));
            mesh.Vertex(p, n, colour, { j / (float)sides * 2, u * 4 }, boneA, boneB, u);
        }
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < sides; ++j) {
            int a0 = base + i * (sides + 1) + j, b0 = a0 + sides + 1;
            mesh.Quad(a0, a0 + 1, b0 + 1, b0);
        }
}

// A thin closed vane with camber and an asymmetric rachis. These are solid feather silhouettes, not cards.
void Feather(BirdMesh& mesh, Vector3 root, Vector3 direction, Vector3 normal, float length, float width, int bone, int featherBone,
             Color colour, int style, int seed, bool flight = false, int rootParent = -1, float rootBlend = 0) {
    Vector3 dir = Vector3Normalize(direction), side = Vector3Normalize(Vector3CrossProduct(dir, normal));
    normal = Vector3Normalize(Vector3CrossProduct(side, dir));
    int rows = flight ? 24 : 6;
    constexpr int lanes = 4;
    int base = (int)mesh.data.p.size() / 3;
    for (int face = 0; face < 2; ++face)
        for (int i = 0; i <= rows; ++i)
            for (int j = 0; j <= lanes; ++j) {
                float u = i / (float)rows, v = j / (float)lanes * 2 - 1;
                float tip = (u - .84f) / .16f;
                float profile = flight ? std::min(1.0f, u * 5) * std::sqrt(std::max(0.0f, 1 - std::pow(std::max(0.0f, tip), 2.0f)))
                                       : std::pow(std::max(0.0f, std::sin(PI * u)), 0.65f);
                profile *= 0.97f + 0.018f * std::sin(seed + u * 31);
                float asym = flight ? (v < 0 ? 0.75f : 1.1f) : 1;
                float edge = std::max(0.0005f, width * profile) * v * asym;
                float curve = length * ((flight ? 0.045f : 0.010f) * std::sin(PI * u) - (flight ? 0.022f : 0.004f) * u * u) +
                              width * (flight ? 0.09f : 0.025f) * (1 - v * v) * std::sin(PI * u);
                Vector3 p =
                    Vector3Add(root, Vector3Add(Vector3Scale(dir, length * u),
                                                Vector3Add(Vector3Scale(side, edge + length * 0.025f * u * u),
                                                           Vector3Scale(normal, curve + (face == 0 ? 1 : -1) * 0.0012f * (1 - v * v)))));
                Vector3 n = Vector3Normalize(Vector3Add(Vector3Scale(normal, face == 0 ? 1.0f : -1.0f), Vector3Scale(side, v * 0.18f)));
                float uvx = (style % 2 + (v * .5f + .5f) * 0.96f + 0.02f) * 0.5f, uvy = (style / 2 + u * 0.96f + 0.02f) * 0.5f;
                int vertex =
                    mesh.Vertex(p, n, colour, { uvx, uvy }, bone, rootParent >= 0 ? rootParent : featherBone,
                                rootParent >= 0 ? rootBlend : (flight ? 0.12f + 0.38f * u : 0.10f * u), u * u * (flight ? 1.0f : 0.16f));
                if (rootParent >= 0 && flight) {
                    float tipInfluence = 0.18f * u * u;
                    mesh.weights[vertex * 4] *= 1 - tipInfluence;
                    mesh.weights[vertex * 4 + 1] *= 1 - tipInfluence;
                    mesh.ids[vertex * 4 + 2] = (unsigned char)featherBone;
                    mesh.weights[vertex * 4 + 2] = tipInfluence;
                }
            }
    int count = (rows + 1) * (lanes + 1);
    for (int i = 0; i < rows; ++i)
        for (int j = 0; j < lanes; ++j) {
            int a = base + i * (lanes + 1) + j, b = a + lanes + 1;
            mesh.Quad(a, a + 1, b + 1, b);
            a += count;
            b += count;
            mesh.Quad(a, b, b + 1, a + 1);
        }
    for (int i = 0; i < rows; ++i)
        for (int edge : { 0, lanes }) {
            int a = base + i * (lanes + 1) + edge, b = a + lanes + 1;
            if (edge == 0)
                mesh.Quad(a, a + count, b + count, b);
            else
                mesh.Quad(a, b, b + count, a + count);
        }
}

void SweepWings(const Model& model, std::vector<Transform>& pose, float fold) {
    for (const char* name : { "Wing.R", "Wing.L" }) {
        int root = -1;
        for (int i = 0; i < model.boneCount; ++i)
            if (std::strcmp(model.bones[i].name, name) == 0) root = i;
        if (root < 0) continue;
        float sign = name[5] == 'R' ? 1.0f : -1.0f;
        Vector3 pivot = pose[root].translation;
        Quaternion q = QuaternionFromAxisAngle({ 0, 1, 0 }, -sign * fold);
        for (int b = 0; b < model.boneCount; ++b) {
            int parent = b;
            while (parent >= 0 && parent != root) parent = model.bones[parent].parent;
            if (parent != root) continue;
            pose[b].translation = Vector3Add(pivot, Vector3RotateByQuaternion(Vector3Subtract(pose[b].translation, pivot), q));
            pose[b].rotation = QuaternionMultiply(q, pose[b].rotation);
        }
    }
}
}

void Renderer::BuildHawkModels() {
    if (!hawkRig.ok) return;
    const Model& rig = hawkRig.m;
    auto bone = [&](const std::string& name) {
        for (int i = 0; i < rig.boneCount; ++i)
            if (name == rig.bones[i].name) return i;
        return 0;
    };
    auto position = [&](int id) { return rig.bindPose[id].translation; };
    BirdMesh body, feathers, horn, feet, eyes;
    BirdLoft torso{ { { 1.38f, 0.85f, 0.07f, 0.08f, bone("spine") },
                      { 1.02f, 0.88f, 0.22f, 0.22f, bone("spine.001") },
                      { 0.56f, 0.91f, 0.31f, 0.31f, bone("spine.002") },
                      { 0.18f, 0.93f, 0.34f, 0.36f, bone("spine.003") },
                      { -0.15f, 0.97f, 0.30f, 0.34f, bone("spine.005") },
                      { -0.43f, 1.00f, 0.22f, 0.25f, bone("neck.001") },
                      { -0.67f, 1.06f, 0.165f, 0.20f, bone("neck.002") },
                      { -0.86f, 1.105f, 0.18f, 0.19f, bone("head") },
                      { -1.015f, 1.08f, 0.10f, 0.10f, bone("head") },
                      { -1.075f, 1.06f, 0.026f, 0.04f, bone("head") } } };
    AddLoft(body, torso, 90, 48, WHITE, true);
    for (int row = 0; row < 16; ++row)
        for (int j = 0; j < 24; ++j) {
            float u = 0.16f + row * 0.041f, angle = (j + (row % 2) * 0.5f) * 2 * PI / 24;
            Vector3 p = torso.Point(u, angle), n = torso.Normal(u, angle),
                    dir = Vector3Subtract(torso.Point(u - 0.01f, angle), torso.Point(u + 0.01f, angle));
            int a, b;
            float w;
            torso.Bones(u, a, b, w);
            Feather(feathers, Vector3Add(p, Vector3Scale(n, 0.002f)), dir, n, 0.123f - row * 0.0028f, 0.045f - row * 0.0010f, a, b,
                    Plumage(n, u, row * 41 + j), n.y < -.15f ? 2 : 1, row * 31 + j, false, b, w);
        }
    const Color upper = { 99, 69, 43, 255 }, flight = { 96, 81, 64, 255 };
    for (const char* suffix : { ".R", ".L" }) {
        std::string s = suffix;
        float sign = s == ".R" ? 1.0f : -1.0f;
        int shoulder = bone("shoulder" + s), arm = bone("Wing" + s), elbow = bone("Wing.001" + s), wrist = bone("Wing.002" + s);
        Vector3 a = position(arm), b = position(elbow), c = position(wrist);
        Tube(body, position(shoulder), a, 0.15f, 0.12f, upper, shoulder, arm);
        Tube(body, a, b, 0.105f, 0.075f, upper, arm, elbow);
        Tube(body, b, c, 0.075f, 0.035f, upper, elbow, wrist);
        for (int i = 0; i < 11; ++i) {
            float t = i / 10.0f;
            Vector3 root = Vector3Lerp(a, b, t);
            root.z += 0.045f;
            Feather(feathers, root, { sign * (0.10f + 0.22f * t), -0.035f, 1 }, { 0, 1, 0 }, 0.68f + 0.16f * std::sin(t * PI), 0.085f, arm,
                    bone((i < 6 ? "w_feather.004" : "w_feather.003") + s), flight, 0, i + 17, true, elbow, t);
        }
        for (int i = 0; i < 10; ++i) {
            float t = i / 9.0f;
            Vector3 root = Vector3Lerp(b, c, t);
            root.z += 0.04f;
            Feather(feathers, root, { sign * (0.35f + 0.62f * t), -0.025f, 0.94f - 0.55f * t }, { 0, 1, 0 },
                    (0.94f + 0.23f * std::sin(t * PI)) * (i == 9 ? 0.88f : 1), 0.078f, elbow,
                    bone((i < 5 ? "w_feather.001" : "w_feather.002") + s), r3d::Shade(flight, 0.86f + 0.12f * t), 0, i + 73, true, wrist,
                    t);
        }
        for (int row = 0; row < 3; ++row)
            for (int i = 0; i < 15; ++i) {
                float t = (i + (row % 2) * .4f) / 15;
                Vector3 root = t < .5f ? Vector3Lerp(a, b, t * 2) : Vector3Lerp(b, c, (t - .5f) * 2);
                root.y += 0.06f + row * 0.006f;
                root.z += row * 0.105f - 0.025f;
                int joint = t < .5f ? arm : elbow;
                Feather(feathers, root, { sign * 0.15f, 0, 1 }, { 0, 1, 0 }, 0.29f + row * 0.065f, 0.070f, joint, joint,
                        r3d::Shade(upper, .91f + .13f * r3d::H(i, row)), 1, row * 47 + i, false, t < .5f ? elbow : wrist,
                        t < .5f ? t * 2 : (t - .5f) * 2);
            }
        for (int i = 0; i < 3; ++i) {
            Vector3 p = Vector3Lerp(b, c, 0.10f + i * 0.07f);
            p.z -= 0.02f;
            Feather(feathers, p, { sign * .25f, 0, -1 }, { 0, 1, 0 }, 0.23f - i * .025f, 0.045f, elbow, wrist, upper, 1, 101 + i, false,
                    wrist, .10f + i * .07f);
        }
        // Feathered thighs, tucked scaly tarsi, articulated digits and curved black talons.
        int thigh = bone("thigh" + s), shin = bone("shin" + s), foot = bone("foot" + s);
        Ellipsoid(body, position(thigh), { 0.09f, 0.14f, 0.15f }, { 158, 126, 86, 255 }, thigh);
        Tube(feet, position(thigh), position(shin), 0.035f, 0.024f, { 194, 153, 63, 255 }, thigh, shin);
        Tube(feet, position(shin), position(foot), 0.025f, 0.024f, { 209, 167, 73, 255 }, shin, foot);
        for (const char* name : { "t_ring", "t_index", "t_middle", "t_thumb" }) {
            int first = bone(std::string(name) + ".001" + s), last = bone(std::string(name) + ".002" + s);
            Vector3 p = position(first), q = position(last);
            Tube(feet, position(foot), p, 0.021f, 0.017f, { 194, 150, 59, 255 }, foot, first, 5);
            Tube(feet, p, q, 0.018f, 0.012f, { 201, 155, 61, 255 }, first, last, 8);
            Vector3 along = Vector3Normalize(Vector3Subtract(q, p));
            Vector3 previous = q;
            for (int k = 1; k <= 9; ++k) {
                float u = k / 9.0f;
                Vector3 next =
                    Vector3Add(q, Vector3Add(Vector3Scale(along, 0.075f * u * (1 - u)), Vector3{ 0, -0.10f * u * u, -0.04f * u * u }));
                Tube(horn, previous, next, 0.014f * (1 - (k - 1) / 9.0f) + 0.0005f, 0.014f * (1 - u) + 0.0005f, { 47, 43, 35, 255 }, last,
                     last, 1);
                previous = next;
            }
        }
    }
    for (int i = 0; i < 9; ++i) {
        float fan = (i - 4) / 4.0f;
        Vector3 root = position(bone("spine"));
        root.z -= 0.14f;
        root.x += fan * 0.12f;
        root.y += 0.04f;
        Feather(feathers, root, { fan * .30f, 0.035f, 1 }, { 0, 1, 0 }, 0.89f - 0.05f * std::fabs(fan), 0.084f, bone("spine"),
                bone(fan < 0 ? "t_feather.L" : "t_feather.R"), { 158, 99, 53, 255 }, 0, i + 401, true);
    }
    // The hooked upper bill and lower mandible have separate jaw weights.
    BirdLoft bill{ { { -1.035f, 1.075f, 0.069f, 0.063f, bone("head") },
                     { -1.12f, 1.083f, 0.064f, 0.057f, bone("beak.001.T") },
                     { -1.21f, 1.068f, 0.043f, 0.049f, bone("beak.001.T") },
                     { -1.275f, 1.028f, 0.020f, 0.040f, bone("beak.001.T") },
                     { -1.295f, 0.985f, 0.002f, 0.006f, bone("beak.001.T") } } };
    AddLoft(horn, bill, 32, 24, { 73, 67, 48, 255 });
    BirdLoft jaw{ { { -1.03f, 1.028f, 0.056f, 0.021f, bone("beak_001.B") },
                    { -1.14f, 1.026f, 0.044f, 0.017f, bone("beak_001.B") },
                    { -1.245f, 1.012f, 0.003f, 0.007f, bone("beak_001.B") } } };
    AddLoft(horn, jaw, 18, 20, { 63, 57, 43, 255 });
    for (int side : { -1, 1 }) {
        int head = bone("head");
        float s = (float)side;
        Ellipsoid(feet, { s * 0.045f, 1.092f, -1.066f }, { 0.028f, 0.045f, 0.055f }, { 188, 151, 70, 255 }, head);
        Ellipsoid(horn, { s * 0.068f, 1.10f, -1.104f }, { 0.0035f, 0.008f, 0.015f }, { 42, 40, 31, 255 }, head, 8, 12);
        Ellipsoid(body, { s * .150f, 1.155f, -.957f }, { .018f, .043f, .050f }, { 61, 43, 27, 255 }, head);
        Ellipsoid(eyes, { s * .165f, 1.153f, -.957f }, { .019f, .028f, .031f }, { 31, 27, 18, 255 }, head);
        Ellipsoid(eyes, { s * .179f, 1.154f, -.963f }, { .009f, .023f, .024f }, { 185, 130, 42, 255 }, head);
        Ellipsoid(eyes, { s * .187f, 1.155f, -.964f }, { .004f, .013f, .014f }, { 9, 10, 9, 255 }, head);
        Ellipsoid(eyes, { s * .191f, 1.165f, -.971f }, { .0025f, .0035f, .0035f }, { 235, 231, 207, 255 }, head, 6, 10);
        Ellipsoid(body, { s * .145f, 1.185f, -.963f }, { .037f, .018f, .065f }, { 105, 78, 43, 255 }, head);
    }
    BirdMesh* all[] = { &body, &feathers, &horn, &feet, &eyes };
    for (int i = 0; i < 5; ++i) hawkModels[i] = all[i]->Build(rig.boneCount);
    // Neutral feather atlas: barbs radiate from the rachis; body colour is carried by the geometry.
    constexpr int size = 1024;
    for (int kind = 0; kind < 2; ++kind) {
        Image colour = GenImageColor(size, size, WHITE), detail = GenImageColor(size, size, WHITE);
        auto* c = (Color*)colour.data;
        auto* n = (Color*)detail.data;
        std::vector<float> heights(size * size);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                float u = (x % 512 + .5f) / 512, v = (y % 512 + .5f) / 512;
                int style = (x / 512) + (y / 512) * 2;
                float noise = r3d::H(x, y, 72), value = 1, height = 0;
                if (kind == 0) {
                    float shaft = std::exp(-std::pow((u - .5f) * 85, 2.0f));
                    float barbs = .5f + .5f * std::sin((v - std::fabs(u - .5f) * .42f) * 2 * PI * 105);
                    float bands = style == 0   ? (0.78f + 0.22f * std::sin(v * 2 * PI * 4.4f))
                                  : style == 2 ? (.83f + .17f * std::sin(u * 31 + v * 19))
                                               : .95f;
                    float terminal = style == 0 ? 1 - .36f * std::exp(-std::pow((v - .83f) / .07f, 2.0f)) : 1;
                    float fleck =
                        style == 2 ? 1 - .38f * std::exp(-std::pow((u - .5f) * 7, 2.0f)) * std::pow(.5f + .5f * std::sin(v * 39), 4.0f) : 1;
                    value = (.82f + .12f * barbs + .05f * noise + shaft * .10f) * bands * terminal * fleck;
                    height = .015f * barbs + .035f * shaft + .004f * noise;
                } else {
                    float scale = std::pow(.5f + .5f * std::cos(v * 2 * PI * 24 + std::sin(u * 2 * PI * 9) * .6f), 6.0f);
                    value = .83f + .13f * scale + .04f * noise;
                    height = .025f * scale;
                }
                c[y * size + x] = r3d::Shade(WHITE, value);
                heights[y * size + x] = height;
            }
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                auto h = [&](int a, int b) { return heights[((b + size) % size) * size + (a + size) % size]; };
                Vector3 q = Vector3Normalize({ (h(x - 1, y) - h(x + 1, y)) * 1.6f, (h(x, y - 1) - h(x, y + 1)) * 1.6f, 1 });
                n[y * size + x] = { r3d::U8((q.x * .5f + .5f) * 255), r3d::U8((q.y * .5f + .5f) * 255), r3d::U8((q.z * .5f + .5f) * 255),
                                    (unsigned char)(kind == 0 ? 220 : 193) };
            }
        hawkTextures[kind][0] = LoadTextureFromImage(colour);
        hawkTextures[kind][1] = LoadTextureFromImage(detail);
        UnloadImage(colour);
        UnloadImage(detail);
        for (auto& t : hawkTextures[kind]) {
            GenTextureMipmaps(&t);
            SetTextureFilter(t, TEXTURE_FILTER_ANISOTROPIC_4X);
            SetTextureWrap(t, TEXTURE_WRAP_REPEAT);
        }
    }
    for (int i = 0; i < 5; ++i) {
        auto& m = hawkModels[i].materials[0];
        m.shader = lit;
        if (i == 0 || i == 1 || i == 3) {
            int t = i == 3 ? 1 : 0;
            m.maps[MATERIAL_MAP_DIFFUSE].texture = hawkTextures[t][0];
            m.maps[MATERIAL_MAP_NORMAL].texture = hawkTextures[t][1];
        }
    }
    BoundingBox bb = GetModelBoundingBox(hawkModels[1]);
    hawkRig.fit = 1.9f / (bb.max.x - bb.min.x);
}

void Renderer::UpdateHawkMotion(const Enemy& e, float dt, float time) {
    auto& state = hawkFlight[e.uid];
    float yaw = e.facing > 0 ? 0 : PI;
    float pitch = e.bstate == 2 ? -std::atan2(e.vel.y, std::fabs(e.vel.x) + 30) * .85f : e.bstate == 1 ? .24f : 0;
    if (!state.ready) {
        state = { yaw, pitch, 0, 0, true };
        return;
    }
    dt = std::clamp(dt, 0.0f, .08f);
    float error = std::remainder(yaw - state.yaw, 2 * PI);
    state.yaw += std::clamp(error * (1 - std::exp(-10 * dt)), -10 * dt, 10 * dt);
    state.pitch += (pitch - state.pitch) * (1 - std::exp(-12 * dt));
    float bank = std::clamp(error * .36f, -.6f, .6f) + (e.bstate == 0 ? .14f * std::sin(time * 1.3f + e.orbitA) : 0);
    state.bank += (bank - state.bank) * (1 - std::exp(-8 * dt));
    state.fold += ((e.bstate == 2 ? .75f : 0) - state.fold) * (1 - std::exp(-11 * dt));
}

void Renderer::DrawHawkRig(const Game& g, const Enemy& e, CreatureAnim& animation) {
    if (!hawkModels[0].meshCount) return;
    RigPose(hawkRig, animation, false);
    auto find = [&](const char* name) {
        for (int i = 0; i < hawkRig.m.boneCount; ++i)
            if (std::strcmp(hawkRig.m.bones[i].name, name) == 0) return i;
        return -1;
    };
    const auto it = hawkFlight.find(e.uid);
    HawkFlightPose motion = it == hawkFlight.end() ? HawkFlightPose{ e.facing > 0 ? 0.0f : PI, 0, 0, 0, true } : it->second;
    // Sweep each wing back for the dive; the entire subtree and its feathers share the same pivot.
    SweepWings(hawkRig.m, hawkRig.pose, motion.fold);
    int hd = find("head"), tail = find("spine");
    Vector3 head = hd >= 0 ? hawkRig.pose[hd].translation : Vector3{ 0, 1, -.8f },
            rear = tail >= 0 ? hawkRig.pose[tail].translation : Vector3{ 0, 1, 1.3f };
    Vector3 axis = Vector3Subtract(head, rear), mid = Vector3Lerp(head, rear, .45f);
    Quaternion level = QuaternionFromVector3ToVector3(Vector3Normalize(axis), { 0, 0, -1 });
    Matrix m = MatrixMultiply(MatrixMultiply(MatrixTranslate(-mid.x, -mid.y, -mid.z), QuaternionToMatrix(level)),
                              MatrixScale(hawkRig.fit, hawkRig.fit, hawkRig.fit));
    m = MatrixMultiply(m, MatrixRotateY(-PI / 2));
    m = MatrixMultiply(m, MatrixRotateX(.18f + motion.bank));
    m = MatrixMultiply(m, MatrixRotateZ(motion.pitch));
    m = MatrixMultiply(m, MatrixRotateY(motion.yaw));
    Vector3 center = W(e.box.x + e.box.w / 2, e.box.y + e.box.h / 2, .15f);
    m = MatrixMultiply(m, MatrixTranslate(center.x, center.y, center.z));
    Color tint = e.hurtT > 0 ? Color{ 255, 165, 150, 255 } : e.freezeT > 0 ? Color{ 170, 215, 255, 255 } : WHITE;
    for (int i = 0; i < 5; ++i) {
        Model& model = hawkModels[i];
        Model skin = hawkRig.m;
        skin.meshes = model.meshes;
        skin.meshCount = 1;
        UpdateModelAnimationBones(skin, hawkRig.scratch, 0);
        Mesh& mesh = model.meshes[0];
        SkinRuinsMesh(mesh);
        if (i == 1 && e.freezeT <= 0 && e.rootT <= 0 && e.stunT <= 0) {
            for (int v = 0; v < mesh.vertexCount; ++v) {
                float bend = mesh.texcoords2[v * 2],
                      wave = std::sin(animation.t * 14 + mesh.vertices[v * 3] * 2.3f + mesh.vertices[v * 3 + 2] * 3.1f) * .018f * bend;
                for (int k = 0; k < 3; ++k) mesh.animVertices[v * 3 + k] += mesh.animNormals[v * 3 + k] * wave;
            }
            UpdateMeshBuffer(mesh, 0, mesh.animVertices, mesh.vertexCount * 3 * sizeof(float), 0);
        }
        if (!shadowPass) {
            float detail = i == 0 || i == 1 || i == 3 ? 1.0f : 0.0f, gloss = i == 4 ? .75f : i == 2 ? .28f : .09f, fill = .08f;
            SetShaderValue(lit, locSurfaceDetail, &detail, SHADER_UNIFORM_FLOAT);
            SetShaderValue(lit, locSurfaceGloss, &gloss, SHADER_UNIFORM_FLOAT);
            SetShaderValue(lit, locEnemyFill, &fill, SHADER_UNIFORM_FLOAT);
        }
        Part(model, m, tint);
    }
    if (!shadowPass) {
        float zero = 0;
        SetShaderValue(lit, locSurfaceDetail, &zero, SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit, locSurfaceGloss, &zero, SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit, locEnemyFill, &zero, SHADER_UNIFORM_FLOAT);
    }
    (void)g;
}

void Renderer::UnloadHawkModels() {
    for (auto& model : hawkModels)
        if (model.meshCount) {
            model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = {};
            model.materials[0].maps[MATERIAL_MAP_NORMAL].texture = {};
            UnloadModel(model);
            model = {};
        }
    for (auto& pair : hawkTextures)
        for (auto& texture : pair)
            if (texture.id) {
                UnloadTexture(texture);
                texture = {};
            }
    hawkFlight.clear();
}

void Renderer::DebugHawk(Game& g, int phase) {
    if (g.lvl.climbs.empty()) return;
    g.DebugWarpToClimb(2);
    g.enemies.clear();
    g.waveDone.assign(g.waveDone.size(), true);
    g.SpawnBird(0);
    auto& e = g.enemies.back();
    e.box.x = g.pl.box.x + 100;
    e.box.y = g.pl.box.y - 70;
    e.bstate = std::clamp(phase, 0, 3);
    e.bt = 0;
    e.bcd = 5;
    e.vel = { -160, phase == 2 ? 140.0f : 0.0f };
    e.facing = -1;
}

bool Renderer::CheckHawkModels() {
    int checks = 0, bad = 0;
    auto check = [&](bool ok) {
        ++checks;
        if (!ok) ++bad;
    };
    for (int i = 0; i < 5; ++i) {
        check(hawkModels[i].meshCount == 1);
        if (!hawkModels[i].meshCount) continue;
        const Mesh& mesh = hawkModels[i].meshes[0];
        check(mesh.vertexCount < 65535);
        for (int k = 0; k < mesh.triangleCount * 3; ++k) check(mesh.indices[k] < mesh.vertexCount);
        for (int v = 0; v < mesh.vertexCount; ++v) {
            float sum = 0;
            for (int j = 0; j < 4; ++j) {
                float w = mesh.boneWeights[v * 4 + j];
                check(w >= 0 && w <= 1 && mesh.boneIds[v * 4 + j] < mesh.boneCount);
                sum += w;
            }
            check(std::fabs(sum - 1) < .0001f);
        }
    }
    for (int frame = 0; frame < 40; ++frame)
        for (float fold : { 0.0f, 0.75f }) {
            CreatureAnim a;
            a.cur = 0;
            a.blend = 1;
            a.t = frame / 30.0f;
            RigPose(hawkRig, a, false);
            SweepWings(hawkRig.m, hawkRig.pose, fold);
            for (auto& model : hawkModels) {
                Model skin = hawkRig.m;
                skin.meshCount = 1;
                skin.meshes = model.meshes;
                UpdateModelAnimationBones(skin, hawkRig.scratch, 0);
                Mesh& mesh = model.meshes[0];
                SkinRuinsMesh(mesh);
                for (int i = 0; i < mesh.vertexCount; ++i) {
                    Vector3 p = { mesh.animVertices[i * 3], mesh.animVertices[i * 3 + 1], mesh.animVertices[i * 3 + 2] },
                            n = { mesh.animNormals[i * 3], mesh.animNormals[i * 3 + 1], mesh.animNormals[i * 3 + 2] };
                    check(std::isfinite(Vector3LengthSqr(p)) && Vector3Length(p) < 10);
                    check(Vector3LengthSqr(n) > .9f && Vector3LengthSqr(n) < 1.1f);
                }
            }
        }
    Enemy bird;
    bird.uid = -700;
    bird.flying = true;
    bird.facing = 1;
    UpdateHawkMotion(bird, 0, 0);
    bird.facing = -1;
    for (int i = 0; i < 120; ++i) {
        float before = hawkFlight[bird.uid].yaw;
        UpdateHawkMotion(bird, 1 / 60.0f, i / 60.0f);
        check(std::fabs(hawkFlight[bird.uid].yaw - before) <= 10 / 60.0f + .0001f);
    }
    float before = hawkFlight[bird.uid].yaw;
    bird.facing = 1;
    UpdateHawkMotion(bird, 0, 4);
    check(hawkFlight[bird.uid].yaw == before);
    bird.bstate = 2;
    bird.vel = { 250, 300 };
    for (int i = 0; i < 90; ++i) UpdateHawkMotion(bird, 1 / 60.0f, 5 + i / 60.0f);
    check(hawkFlight[bird.uid].pitch < -.5f);
    check(hawkFlight[bird.uid].fold > .70f);
    HawkFlightPose still = hawkFlight[bird.uid];
    bird.bstate = 0;
    bird.vel = { -200, -100 };
    UpdateHawkMotion(bird, 0, 8);
    check(hawkFlight[bird.uid].pitch == still.pitch && hawkFlight[bird.uid].bank == still.bank && hawkFlight[bird.uid].fold == still.fold);
    hawkFlight.erase(bird.uid);
    if (FILE* f = std::fopen("hawk-check.txt", "w")) {
        for (int i = 0; i < 5; ++i)
            std::fprintf(f, "part %d: %d vertices, %d triangles\n", i, hawkModels[i].meshes[0].vertexCount,
                         hawkModels[i].meshes[0].triangleCount);
        std::fprintf(f, "%d skinning, geometry and turn checks over 80 flight/dive poses; %d failures\n", checks, bad);
        std::fclose(f);
    }
    return bad == 0;
}
