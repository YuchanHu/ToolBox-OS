#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace toolbox {
// Vertical travel in pixels, velocity in pixels per second. The lighting
// console and LVGL lists use identical drag resistance and damped springs.
struct ListMotion {
    float position = 0, velocity = 0, goal = 0;
    bool moving = false, spring = false;
    float limit = 0, pitch = 100;
    void drag(float raw, float speed);
    void release();
    void step(uint32_t ms);
};

inline void ListMotion::drag(float raw, float speed) {
    float edge = std::clamp(raw, 0.f, limit), delta = raw - edge;
    position = edge + std::copysign(72 * (1 - 1 / (1 + .009f * std::abs(delta))), delta);
    velocity = std::clamp(speed, -3200.f, 3200.f);
}
inline void ListMotion::release() {
    moving = true;
    spring = false;
}
inline void ListMotion::step(uint32_t ms) {
    // Catch up on slower display frames without making the spring integrator unstable.
    ms = std::min<uint32_t>(ms, 96);
    while (ms > 32 && moving) {
        step(32);
        ms -= 32;
    }
    const float dt = std::clamp(ms * .001f, .001f, .032f) * .25f;
    for (int i = 0; i < 4 && moving; i++) {
        if (!spring) {
            velocity *= std::exp(-5 * dt);
            position += velocity * dt;
            if (position < 0 || position > limit) {
                goal = std::clamp(position, 0.f, limit);
                velocity = std::clamp(velocity * .65f, -1500.f, 1500.f);
                spring = true;
            } else if (std::abs(velocity) < 150) {
                goal = std::clamp(std::round((position + velocity * .07f) / pitch) * pitch, 0.f, limit);
                spring = true;
            }
        } else {
            velocity += (270 * (goal - position) - 22 * velocity) * dt;
            position += velocity * dt;
            if (std::abs(position - goal) < .12f && std::abs(velocity) < 1.7f) {
                position = goal;
                moving = false;
                velocity = 0;
            }
        }
    }
}
} // namespace toolbox
