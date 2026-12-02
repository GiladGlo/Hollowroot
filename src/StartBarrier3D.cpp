// Hollowroot - the obstacle at the left end of every map: the road carries on behind it (the scenery apron), but the way
// is shut - a rockfall with a fallen giant in the forest, a cave-in in the caves, collapsed masonry in the Ruins Deep.
#include "R3DInternal.h"

using namespace r3d;

void Renderer::BuildStartBarrier(MB& mb, const world::Level& L, const Palette& pal) {
    const int region = world::Region(L.depth);
    const bool under = world::Underground(L.depth), ruin = region == 2;
    const float ax = (float)L.apron, y0 = (float)(L.h - L.surf[L.apron]);
    const int sd = (int)L.seed * 31 + L.depth;
    auto R = [&](int i, int k) { return H(sd + i, k, 707); };
    // shared: a pile of boulders hard against the edge, from the back of the path to the front
    auto Pile = [&](Color base, Color moss, bool mossy) {
        struct B { float x, y, z, rx, ry, rz; };
        const B bs[] = {
            { -1.0f, 1.0f, -2.3f, 1.35f, 1.1f, 1.0f }, { -0.75f, 0.85f, -0.35f, 1.15f, 0.95f, 1.0f }, { -1.1f, 0.7f, 1.35f, 1.0f, 0.75f, 0.8f },
            { -1.2f, 2.35f, -1.4f, 1.05f, 0.95f, 0.95f }, { -0.95f, 2.05f, 0.5f, 0.9f, 0.8f, 0.85f }, { -1.35f, 3.45f, -0.6f, 0.85f, 0.75f, 0.8f },
            { -2.3f, 0.9f, -1.0f, 1.0f, 0.9f, 1.1f }, { -2.4f, 2.2f, -0.2f, 0.9f, 0.8f, 0.9f },
        };
        int i = 0;
        for (const B& b : bs) {
            const Color c = Shade(base, 0.82f + 0.3f * R(i, 1));
            mb.Blob({ ax + b.x, y0 + b.y, b.z }, { b.rx, b.ry, b.rz }, c, 255, sd + i * 13, 7, 12);
            if (mossy && R(i, 2) < 0.7f) Ellipsoid(mb, { ax + b.x, y0 + b.y + b.ry * 0.78f, b.z }, { b.rx * 0.55f, b.ry * 0.22f, b.rz * 0.55f }, Mix(moss, Color{ 118, 140, 56, 255 }, R(i, 3)), 4, 8);
            ++i;
        }
        for (int k = 0; k < 7; ++k)                                     // scree at the foot, spilling onto the road
            mb.Blob({ ax + 0.15f - 0.5f * R(k, 4), y0 + 0.12f, -2.6f + 4.2f * R(k, 5) }, { 0.18f + 0.2f * R(k, 6), 0.12f + 0.1f * R(k, 7), 0.18f + 0.15f * R(k, 8) },
                    Shade(base, 0.75f + 0.3f * R(k, 9)), 255, sd + 300 + k, 4, 7);
    };
    if (!ruin && !under) {                                              // forest: rockfall + a fallen giant leaning over it + brambles
        Pile(pal.rock, Color{ 70, 100, 36, 255 }, true);
        const Vector3 a = { ax - 4.2f, y0 + 4.6f, -1.1f }, b = { ax - 0.25f, y0 + 0.45f, -0.4f };   // a fallen giant lying across the rocks, top-left down to the road
        for (int k = 0; k <= 18; ++k) {                                 // the trunk, a chain of bark segments
            const float t = k / 18.0f, r = 0.62f - 0.14f * t;
            const Vector3 p = { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
            mb.Blob(p, { r, r, r * 1.05f }, Shade(pal.trunk, 0.8f + 0.25f * R(k, 11)), 255, sd + 500 + k, 6, 10);
        }
        mb.Blob({ b.x + 0.05f, b.y + 0.2f, b.z }, { 0.35f, 0.75f, 0.9f }, Shade(pal.dirtDark, 0.9f), 255, sd + 520, 6, 10);   // splintered end on the road
        for (int k = 0; k < 5; ++k)                                     // snapped branches sticking up
            mb.Prism({ a.x + (b.x - a.x) * (0.15f + 0.17f * k), a.y + (b.y - a.y) * (0.15f + 0.17f * k) + 0.4f, a.z + 0.3f * (k % 2 ? 1 : -1) }, 0.1f, 0.04f, 0.9f + 0.6f * R(k, 12), 5, Shade(pal.trunk, 0.9f), 0.5f * (R(k, 13) - 0.5f));
        for (int k = 0; k < 12; ++k)                                    // brambles and ferns over the pile
            mb.Blob({ ax - 0.4f - 2.2f * R(k, 14), y0 + 0.5f + 3.2f * R(k, 15), -2.6f + 4.0f * R(k, 16) }, { 0.35f + 0.25f * R(k, 17), 0.25f + 0.2f * R(k, 18), 0.35f },
                    Shade(pal.leaf[k % 4], 0.7f + 0.3f * R(k, 19)), 160, sd + 600 + k, 4, 7);
    } else if (!ruin) {                                                 // crystal caves: a cave-in with crystals jutting from it
        Pile(Color{ 82, 88, 104, 255 }, Color{ 60, 120, 110, 255 }, false);
        const Color cr[3] = { { 120, 220, 255, 255 }, { 190, 130, 255, 255 }, { 110, 240, 190, 255 } };
        for (int k = 0; k < 6; ++k)
            mb.Cone({ ax - 0.4f - 2.0f * R(k, 21), y0 + 0.6f + 2.6f * R(k, 22), -2.0f + 3.6f * R(k, 23) }, 0.18f + 0.12f * R(k, 24), 0.9f + 0.9f * R(k, 25), 6, cr[k % 3], 255, sd + 700 + k);
        for (int k = 0; k < 4; ++k)                                     // the cave roof sagging down onto the pile
            mb.Blob({ ax - 1.0f - 1.2f * R(k, 26), y0 + 4.6f + 0.8f * R(k, 27), -2.2f + 3.2f * R(k, 28) }, { 1.1f, 0.9f, 1.0f }, Shade(Color{ 62, 66, 80, 255 }, 0.85f + 0.2f * R(k, 29)), 255, sd + 720 + k, 6, 10);
    } else {                                                            // Ruins Deep: a wall of collapsed masonry and a fallen column
        const Color st = under ? CRYPT_STONE : RUIN_STONE;
        for (int k = 0; k < 46; ++k) {                                  // a mound of tumbled blocks, highest against the edge
            const float x = ax - 0.3f - 3.0f * R(k, 31), z = -2.6f + 4.0f * R(k, 32);
            const float top = std::max(0.4f, 4.0f - 1.1f * std::fabs(x - (ax - 1.1f)) - 0.35f * std::fabs(z + 0.6f));
            const float y = 0.25f + (top - 0.25f) * std::sqrt(R(k, 33));
            mb.BoxAt({ x, y0 + y, z }, { 0.55f + 0.35f * R(k, 34), 0.38f + 0.18f * R(k, 35), 0.5f + 0.3f * R(k, 36) }, Shade(st, 0.76f + 0.32f * R(k, 37)), 3.1f * R(k, 38));
        }
        mb.Prism({ ax - 3.0f, y0, -2.2f }, 0.4f, 0.36f, 2.4f, 12, Shade(st, 0.95f), 0);                         // a broken column still standing behind
        mb.BoxAt({ ax - 3.0f, y0 + 0.12f, -2.2f }, { 1.0f, 0.24f, 1.0f }, Shade(st, 0.85f));
        mb.Blob({ ax - 1.0f, y0 + 0.4f, 1.05f }, { 1.0f, 0.4f, 0.4f }, Shade(st, 0.95f), 255, sd + 760, 6, 12);   // a fallen drum in front
        for (int k = 0; k < 10; ++k)                                    // rubble on the road
            mb.BoxAt({ ax + 0.1f - 0.6f * R(k, 39), y0 + 0.1f, -2.6f + 4.2f * R(k, 40) }, { 0.25f + 0.2f * R(k, 41), 0.18f, 0.22f + 0.2f * R(k, 42) }, Shade(st, 0.75f + 0.3f * R(k, 43)), 3.0f * R(k, 44));
        if (!under)
            for (int k = 0; k < 6; ++k)                                 // weeds in the cracks
                mb.Blob({ ax - 0.5f - 2.4f * R(k, 45), y0 + 0.6f + 2.8f * R(k, 46), -2.4f + 3.8f * R(k, 47) }, { 0.3f, 0.2f, 0.3f }, Shade(RUIN_MOSS, 0.8f + 0.3f * R(k, 48)), 160, sd + 800 + k, 4, 7);
    }
}
