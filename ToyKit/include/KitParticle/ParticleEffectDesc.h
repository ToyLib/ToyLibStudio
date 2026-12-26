#pragma once
#include "KitLight/LocalLightDesc.h"
#include <optional>
#include "Graphics/Effect/ParticleDesc.h"
#include <string>

namespace toy::kit {

inline constexpr const char* ParticleModes[] = {"Spark", "Water", "Smoke", "SnowField"};

// 配置ごとの指定。type で共有する定義を選び、位置や倍率は取り付け先に合わせて調整する。
struct ParticleRef
{
    bool operator==(const ParticleRef&) const = default;
    std::string type;
    Vector3 offset    { Vector3::Zero };
    float scale       { 1 };
    bool followCamera { false };
    bool useLight { true };
};

//=============================================================================
// ParticleEffectDesc
//  テクスチャと粒子の挙動をまとめた保存用の定義。
//=============================================================================
struct ParticleEffectDesc
{
    bool operator==(const ParticleEffectDesc&) const = default;
    std::string id, texture;
    ParticleDesc desc;
    std::optional<LocalLightDesc> light;
    void Validate() const;
};
}
