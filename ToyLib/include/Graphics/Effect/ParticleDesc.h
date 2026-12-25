#pragma once
#include "Utils/MathUtil.h"
#include <cmath>
#include <cstdint>

namespace toy {
// シェーダー側のモード番号と一致させる。
enum class ParticleMode { Spark, Water, Smoke, SnowField };

struct ParticleDesc
{
    bool operator==(const ParticleDesc&) const = default;
    ParticleMode mode = ParticleMode::Spark;
    struct Emission
    {
        bool operator==(const Emission&) const = default;
        uint32_t capacity = 64;
        float duration = 0.f; // 秒。0 は無期限
        float rate = 60.f;
        float ramp = 0.f;
        bool warmStart = true;
        Vector3 offset = Vector3::Zero;
        bool worldSpaceOffset = false;
    } emission;
    struct Particle
    {
        bool operator==(const Particle&) const = default;
        float lifetime = .6f;
        float size = 1.f;
    } particle;
    struct Motion
    {
        bool operator==(const Motion&) const = default;
        float spread = 2.f;
        float gravity = 0.f;
        float lift = 0.f;
        Vector3 wind = Vector3::Zero;
    } motion;
    struct Field
    {
        bool operator==(const Field&) const = default;
        Vector3 extent{20,12,20};
        bool followCamera = false;
        bool respawnTop = true;
    } field;
    struct Render
    {
        bool operator==(const Render&) const = default;
        bool additive = true;
        Vector3 tint = Vector3::One;
        float opacity = 1.f;
        bool useActorScale = false;
    } render;

    bool IsValid() const
    {
        const auto finite = [](Vector3 v) {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
        };
        const auto valid = [](float x, float min = 0.f) { return std::isfinite(x) && x >= min; };
        return mode >= ParticleMode::Spark && mode <= ParticleMode::SnowField &&
            emission.capacity > 0 && emission.capacity <= 65536 && valid(emission.duration) &&
            valid(emission.rate) && valid(emission.ramp) && finite(emission.offset) &&
            valid(particle.lifetime, .01f) && valid(particle.size, .01f) &&
            valid(motion.spread) && valid(motion.gravity) && valid(motion.lift) && finite(motion.wind) &&
            finite(field.extent) && field.extent.x > 0 && field.extent.y > 0 && field.extent.z > 0 &&
            finite(render.tint) && valid(render.opacity) && render.opacity <= 1.f;
    }
};

namespace ParticlePreset {
inline ParticleDesc Spark() { return {}; }
inline ParticleDesc Water() { return {.mode = ParticleMode::Water, .motion = {.gravity = 9.8f}}; }
inline ParticleDesc Smoke() { return {.mode = ParticleMode::Smoke, .motion = {.lift = 2.f}}; }
inline ParticleDesc SnowField()
{
    return {.mode = ParticleMode::SnowField, .emission = {.capacity = 256, .rate = 0.f},
            .particle = {.lifetime = 8.f}, .motion = {.gravity = .6f},
            .field = {.followCamera = true}, .render = {.additive = false}};
}
} // namespace ParticlePreset
} // namespace toy
