#pragma once
#include "raymath.h"
#include <algorithm>
#include <cmath>

namespace sentinel_pose {
// Conservative bounds include the sculpted bevels, bronze binding and the curved timber haft.
// The same correction is applied to the grip before the arms and weapon are drawn.
template <class SurfaceAt>
float GroundLift(Vector3 grip, float angle, const Matrix& root, float scale, float clearance, SurfaceAt&& surfaceAt) {
    const float a = angle * DEG2RAD;
    const Vector3 direction = { std::cos(a), std::sin(a), 0 };
    const Vector3 head = Vector3Add(grip, Vector3Scale(direction, 1.35f));
    const Vector3 tail = Vector3Subtract(grip, Vector3Scale(direction, 0.45f));
    float required = 0;
    auto Check = [&](Vector3 center, Vector3 half, const Matrix& rotation) {
        Matrix transform = MatrixMultiply(MatrixMultiply(rotation, MatrixTranslate(center.x, center.y, center.z)), root);
        float minX = 1e9f, maxX = -1e9f, minY = 1e9f;
        for (int x : { -1, 1 })
            for (int y : { -1, 1 })
                for (int z : { -1, 1 }) {
                    Vector3 p = Vector3Transform({ half.x * x, half.y * y, half.z * z }, transform);
                    minX = std::min(minX, p.x);
                    maxX = std::max(maxX, p.x);
                    minY = std::min(minY, p.y);
                }
        // Start lifting just before a higher step so the hands do not snap upward at its edge.
        // Actual overlap always receives the full correction; absent columns remain empty.
        const float anticipate = 0.24f * scale;
        for (int col = (int)std::floor(minX - anticipate); col <= (int)std::floor(maxX + anticipate); ++col) {
            float distance = std::max({ col - maxX, minX - (col + 1.0f), 0.0f });
            float t = std::clamp(1 - distance / anticipate, 0.0f, 1.0f), weight = t * t * (3 - 2 * t);
            required = std::max(required, (surfaceAt(col) + clearance - minY) * weight);
        }
    };
    Check(head, { 0.22f, 0.32f, 0.22f }, MatrixRotateZ(a));
    Check(head, { 0.24f, 0.065f, 0.24f }, MatrixRotateZ(a));
    Vector3 dv = Vector3Subtract(head, tail);
    float length = Vector3Length(dv);
    Matrix shaftRotation = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Scale(dv, 1.0f / length)));
    Check(Vector3Lerp(tail, head, 0.5f), { 0.095f, length * 0.5f + 0.005f, 0.095f }, shaftRotation);
    return std::max(0.0f, required) / std::max(0.001f, scale);
}
}
