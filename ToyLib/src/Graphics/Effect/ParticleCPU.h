#pragma once
#include "Graphics/Effect/ParticleEmitter.h"
#include <algorithm>
#include <cmath>
#include <span>

namespace toy::particle {
// CPU フォールバック。雪は発生率に依存せず、放出中だけ領域外の粒子を戻す。
template<class T>
void StepCPU(std::span<T> particles, const ParticleDesc& desc, const ParticleFrameParams& frame)
{
    const auto hash = [](float n) {
        const float h = std::sin(n) * 43758.5453123f;
        return h - std::floor(h);
    };
    const auto random = [&](float n) { return Vector3(hash(n+1), hash(n+2), hash(n+3)); };
    const auto& motion = desc.motion;
    const auto& emission = desc.emission;
    const bool snow = desc.mode == ParticleMode::SnowField;
    const float dt = frame.deltaTime, time = frame.elapsed;
    const float ramp = emission.ramp > 0 ? std::min(time / emission.ramp, 1.f) : 1.f;
    const float probability = (1.f - std::exp(-emission.rate * dt)) * ramp;
    const auto half = desc.field.extent * .5f;
    for (size_t i = 0; i < particles.size(); ++i)
    {
        auto& p = particles[i];
        Vector3 pos(p.px, p.py, p.pz), vel(p.vx, p.vy, p.vz);
        bool spawn = p.life >= desc.particle.lifetime;
        if (!spawn)
        {
            if (snow || desc.mode == ParticleMode::Water)
            {
                vel.y -= motion.gravity * dt;
            }
            if (desc.mode == ParticleMode::Smoke)
            {
                vel.y += motion.lift * dt;
            }
            if (snow)
            {
                vel.x += .02f * (motion.wind.x - vel.x);
                vel.z += .02f * (motion.wind.z - vel.z);
            }
            pos += vel * dt;
            p.life += dt;
            const auto d = pos - frame.origin;
            spawn = snow && (std::abs(d.x) > half.x || std::abs(d.z) > half.z || d.y < -half.y);
        }
        if (spawn && frame.emitting && (snow || hash(i * 3.17f + std::floor(time*60.f)*.77f) < probability))
        {
            auto dir = random(i * 12.9898f + time * 78.233f) * 2.f - Vector3::One;
            dir *= 1.f / std::sqrt(std::max(dir.LengthSq(), 1.e-6f));
            pos = frame.origin;
            p.life = 0.f;
            if (snow)
            {
                const auto r = random(i * 17.13f + std::floor(time*60.f)*.37f);
                pos.x += (2*r.x-1)*half.x;
                pos.z += (2*r.z-1)*half.z;
                pos.y += (desc.field.respawnTop ? 1.f-.65f*r.y : 2*r.y-1)*half.y;
                vel = motion.wind + Vector3(dir.x*.12f, -.35f-std::abs(dir.y)*.55f, dir.z*.12f);
            }
            else
            {
                if (desc.mode == ParticleMode::Smoke)
                {
                    dir.y = std::abs(dir.y)*.6f+.4f;
                }
                if (desc.mode == ParticleMode::Water)
                {
                    dir.y = -std::abs(dir.y)*.6f-.4f;
                }
                vel = dir * motion.spread + motion.wind;
            }
        }
        p.px = pos.x; p.py = pos.y; p.pz = pos.z;
        p.vx = vel.x; p.vy = vel.y; p.vz = vel.z;
    }
}
} // namespace toy::particle
