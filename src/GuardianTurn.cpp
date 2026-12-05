#include "R3DInternal.h"

void Renderer::UpdateGuardianTurns(const Game& g) {
    std::unordered_map<int, bool> seen;
    for (const auto& e : g.enemies)
        if (e.alive && e.kind == 5) {
            seen[e.uid] = true;
            float dt = g.state == State::Playing && e.freezeT <= 0 && e.stunT <= 0 ? frameDt : 0;
            int facing = guardianTurnPreview ? (std::fmod(g.time, 2.4f) < 0.65f ? 1 : -1) : e.facing;
            guardianTurns[e.uid].Update(facing, dt, e.onGround);
        }
    for (auto it = guardianTurns.begin(); it != guardianTurns.end();) {
        if (!seen.count(it->first))
            it = guardianTurns.erase(it);
        else
            ++it;
    }
}
