#pragma once
#include "KitLight/LocalLightDesc.h"
#include <optional>
#include "Graphics/Effect/ParticleDesc.h"
#include <filesystem>
#include <vector>

namespace toy {
class Application;
class Actor;
class ParticleComponent;
}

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
// ParticleDefinition
//  テクスチャと粒子の挙動をまとめた保存用の定義。
//  Attach() で配置ごとの指定を反映し、Actor 上のコンポーネントに適用する。
//=============================================================================
struct ParticleDefinition
{
    bool operator==(const ParticleDefinition&) const = default;
    std::string id, texture;
    ParticleDesc desc;
    std::optional<LocalLightDesc> light;
    ParticleComponent* Attach(Actor& actor, const ParticleRef& ref = {}, ParticleComponent* reuse = nullptr,
                              bool play = true) const;
};

std::string ParticleJson(const ParticleDefinition& value);
ParticleDefinition ReadParticle(const std::filesystem::path& file);
void SaveParticle(const std::filesystem::path& file, const ParticleDefinition& value, const ParticleDefinition* original = nullptr);
ParticleDefinition LoadParticle(Application& app, const std::string& id);
std::vector<std::string> ParticleIds(Application& app);
}
