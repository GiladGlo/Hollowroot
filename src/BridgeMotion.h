#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace rope_bridge {
constexpr int LoadCount = 8;
constexpr float Pi = 3.141592654f;
struct Offset {
    float y = 0, z = 0;
};
struct Load {
    int id = -1;
    float x = 0, targetX = 0, xVelocity = 0, force = 0, forceVelocity = 0, mass = 0, lastX = 0, distance = 0;
    bool active = false;
};
struct Motion {
    float a = 0, b = 1, top = 0, clock = 0, sway = 0, swayVelocity = 0;
    std::array<Load, LoadCount> loads{};
    bool Supports(float x, float feet, bool grounded, bool flying = false) const {
        return grounded && !flying && x >= a && x <= b && std::fabs(feet - top) < 0.16f;
    }
    void Begin() {
        for (auto& l : loads) l.active = false;
    }
    void Contact(int id, float x, float mass) {
        Load* found = nullptr;
        for (auto& l : loads)
            if (l.id == id) {
                found = &l;
                break;
            }
        if (!found)
            for (auto& l : loads)
                if (l.id < 0) {
                    found = &l;
                    break;
                }
        // Reserve the hero's contact even in a very crowded crossing.
        if (!found && id == 0)
            for (auto& l : loads)
                if (l.id != 0 && (!found || std::fabs(l.force) < std::fabs(found->force))) found = &l;
        if (!found) return;
        auto& l = *found;
        if (l.id != id) {
            l = {};
            l.id = id;
            l.x = l.targetX = l.lastX = x;
            l.forceVelocity = 0.16f * std::min(mass, 2.0f);
        }
        float travel = std::fabs(x - l.lastX);
        if (travel < 0.7f) l.distance += travel;
        l.lastX = x;
        l.targetX = std::clamp(x, a, b);
        l.mass = mass;
        l.active = true;
        if (l.distance > 0.72f) {
            l.distance = std::fmod(l.distance, 0.72f);
            l.forceVelocity += 0.13f * std::min(mass, 2.0f);
            swayVelocity += (id % 2 ? 1 : -1) * 0.022f;
        }
    }
    void Step(float dt) {
        if (dt <= 0) return;
        dt = std::min(dt, 0.10f);
        float mass = 0;
        for (const auto& l : loads)
            if (l.active) mass += l.mass;
        const float normalization = std::max(1.0f, mass * 0.7f);
        int steps = std::max(1, (int)std::ceil(dt * 120));
        float h = dt / steps;
        for (int step = 0; step < steps; ++step) {
            clock += h;
            for (auto& l : loads)
                if (l.id >= 0) {
                    float target = l.active ? std::min(0.075f, 0.045f * l.mass / normalization) : 0;
                    l.xVelocity += (196 * (l.targetX - l.x) - 25 * l.xVelocity) * h;
                    l.x += l.xVelocity * h;
                    l.x = std::clamp(l.x, a, b);
                    l.forceVelocity += (196 * (target - l.force) - 16 * l.forceVelocity) * h;
                    l.force += l.forceVelocity * h;
                    l.force = std::clamp(l.force, -0.02f, 0.095f);
                }
            float wind = 0.004f * std::sin(clock * 0.9f + a * 0.37f);
            swayVelocity += (49 * (wind - sway) - 8 * swayVelocity) * h;
            sway = std::clamp(sway + swayVelocity * h, -0.026f, 0.026f);
        }
        for (auto& l : loads)
            if (l.id >= 0 && !l.active && std::fabs(l.force) < 0.00002f && std::fabs(l.forceVelocity) < 0.0002f) l = Load{};
    }
    float Radius() const { return std::clamp((b - a) * 0.28f, 0.9f, 3.0f); }
    Offset Sample(float x) const {
        if (x <= a || x >= b) return {};
        float u = (x - a) / (b - a), s = std::sin(Pi * u), envelope = s * s, load = 0, radius = Radius();
        for (const auto& l : loads)
            if (l.id >= 0) {
                float q = (x - l.x) / radius;
                load += l.force * std::exp(-q * q);
            }
        float dip = std::clamp(0.028f + load, 0.005f, 0.135f);
        return { -envelope * dip, envelope * (sway + 0.003f * std::sin(clock * 1.1f + u * 2 * Pi)) };
    }
};
}
