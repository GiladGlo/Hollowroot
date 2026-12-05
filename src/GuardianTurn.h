#pragma once
#include <algorithm>
#include <cmath>

namespace sentinel_pose {
// Render-only state. Attack direction and timers remain in the game simulation.
struct TurnState {
    float hips = 0, chest = 0, head = 0, foot[2]{}, lift[2]{}, weight = 0;
    float fromHips = 0, fromChest = 0, fromHead = 0, fromFoot[2]{}, fromLift[2]{}, fromWeight = 0, target = 0, elapsed = 0,
          duration = 0.62f;
    int facing = 0;
    bool initialized = false;
    static float FacingYaw(int side) { return side > 0 ? -0.35f : -2.791592654f; }
    static float Ease(float phase, float start, float end) {
        float t = std::clamp((phase - start) / (end - start), 0.0f, 1.0f);
        return t * t * t * (t * (t * 6 - 15) + 10);
    }
    void Update(int wanted, float dt, bool grounded = true) {
        if (!initialized) {
            facing = wanted;
            hips = chest = head = foot[0] = foot[1] = target = FacingYaw(wanted);
            elapsed = duration;
            initialized = true;
            return;
        }
        if (wanted != facing) {
            facing = wanted;
            fromHips = hips;
            fromChest = chest;
            fromHead = head;
            fromFoot[0] = foot[0];
            fromFoot[1] = foot[1];
            fromLift[0] = lift[0];
            fromLift[1] = lift[1];
            fromWeight = weight;
            float goal = FacingYaw(wanted);
            target = hips + std::atan2(std::sin(goal - hips), std::cos(goal - hips));
            duration = std::max(0.28f, 0.62f * std::fabs(target - hips) / 2.441592654f);
            elapsed = 0;
        }
        if (elapsed >= duration) {
            lift[0] = lift[1] = weight = 0;
            return;
        }
        // A pause/freeze must preserve the entire pose, including either raised foot.
        if (dt <= 0) return;
        elapsed = std::min(duration, elapsed + std::min(dt, 0.05f));
        float phase = elapsed / duration;
        hips = fromHips + (target - fromHips) * Ease(phase, 0.12f, 0.94f);
        chest = fromChest + (target - fromChest) * Ease(phase, 0.02f, 0.78f);
        head = fromHead + (target - fromHead) * Ease(phase, 0.0f, 0.53f);
        const int first = target < fromHips ? 0 : 1;
        for (int i = 0; i < 2; ++i) {
            float start = i == first ? 0.08f : 0.42f, end = i == first ? 0.55f : 0.96f;
            float t = std::clamp((phase - start) / (end - start), 0.0f, 1.0f);
            foot[i] = fromFoot[i] + (target - fromFoot[i]) * Ease(phase, start, end);
            float arc = std::sin(3.141592654f * t);
            lift[i] = grounded ? 0.13f * arc * arc + fromLift[i] * (1 - Ease(phase, 0, 0.25f)) : 0;
        }
        float settle = std::sin(3.141592654f * phase);
        weight = std::min(1.0f, settle * settle + fromWeight * (1 - Ease(phase, 0, 0.20f)));
        if (elapsed >= duration) {
            hips = chest = head = foot[0] = foot[1] = target;
            lift[0] = lift[1] = weight = 0;
        }
    }
};
}
