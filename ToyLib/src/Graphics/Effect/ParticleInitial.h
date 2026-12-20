#pragma once
#include "Graphics/Effect/ParticleDesc.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include <vector>

namespace toy::particle {
inline Vector3 Origin(const ParticleDesc& desc, Actor& owner)
{
    const auto& world = owner.GetWorldTransform();
    Vector3 emitterPos = desc.emission.worldSpaceOffset ? owner.GetPosition() + desc.emission.offset
        : Vector3::Transform(desc.emission.offset, world);
    if (desc.field.followCamera && owner.GetApp()->GetRenderer())
    {
        emitterPos = owner.GetApp()->GetRenderer()->GetInvViewMatrix().GetTranslation() + desc.emission.offset;
    }

    return emitterPos;
}

// GL と VK の頂点配置を保ちながら、同じ種から初期位置・速度・寿命を決める。
template<class T>
std::vector<T> Initial(const ParticleDesc& desc, Actor& owner, bool warmStart)
{
    std::vector<T> init(desc.emission.capacity);

    const float lifeMax = std::max(0.01f, desc.particle.lifetime);

    const auto emitterPos = Origin(desc, owner);

    auto hash11 = [](float n) -> float
    {
        float x = std::sin(n) * 43758.5453123f;
        return x - std::floor(x);
    };

    auto hash31 = [&](float n) -> Vector3
    {
        return Vector3(
            hash11(n + 1.0f),
            hash11(n + 2.0f),
            hash11(n + 3.0f)
        );
    };

    auto randomDir = [&](int id, float t) -> Vector3
    {
        float n = static_cast<float>(id) * 12.9898f + t * 78.233f;
        Vector3 r = hash31(n) * 2.0f - Vector3(1.0f, 1.0f, 1.0f);

        float lenSq = r.LengthSq();
        if (lenSq < 1.0e-6f)
        {
            return Vector3::UnitY;
        }

        r *= (1.0f / Math::Sqrt(lenSq));
        return r;
    };

    for (uint32_t i = 0; i < desc.emission.capacity; ++i)
    {
        T p{};

        //======================================================
        // 基本は dead 状態で emitter に置く
        //======================================================
        p.px   = emitterPos.x;
        p.py   = emitterPos.y;
        p.pz   = emitterPos.z;
        p.life = lifeMax + 1.0f;

        p.vx  = 0.0f;
        p.vy  = 0.0f;
        p.vz  = 0.0f;

        //======================================================
        // warmStart のときだけ alive にして初速も与える
        //======================================================
        if (warmStart && desc.mode == ParticleMode::SnowField)
        {
            const auto r = hash31(float(i) * 13.7f);
            p.px += (r.x - .5f) * desc.field.extent.x;
            p.py += (r.y - .5f) * desc.field.extent.y;
            p.pz += (r.z - .5f) * desc.field.extent.z;
            p.life = lifeMax * hash11(float(i));
            p.vx = desc.motion.wind.x;
            p.vy = desc.motion.wind.y - .35f - r.y * .55f;
            p.vz = desc.motion.wind.z;
        }
        else if (warmStart)
        {
            p.life = lifeMax * (static_cast<float>(i) / static_cast<float>(desc.emission.capacity));

            Vector3 dir = randomDir(static_cast<int>(i), 0.0f);

            if (desc.mode == ParticleMode::Water)
            {
                dir.y = -std::abs(dir.y) * 0.6f - 0.4f;
            }
            else if (desc.mode == ParticleMode::Smoke)
            {
                dir.y = std::abs(dir.y) * 0.6f + 0.4f;
            }

            p.vx = dir.x * desc.motion.spread + desc.motion.wind.x;
            p.vy = dir.y * desc.motion.spread + desc.motion.wind.y;
            p.vz = dir.z * desc.motion.spread + desc.motion.wind.z;
        }

        init[i] = p;
    }

    return init;
}
} // namespace toy::particle
