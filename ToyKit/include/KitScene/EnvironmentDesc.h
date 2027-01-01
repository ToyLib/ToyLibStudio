#pragma once

#include "KitScene/WeatherNames.h"
#include "KitLight/LocalLightDesc.h"
#include "KitScene/ScenePostEffect.h"
#include "KitParticle/ParticleEffectDesc.h"

#include "Environment/EnvironmentState.h"
#include "Environment/SpaceDomeComponent.h"
#include "Render/LightingManager.h"
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace toy { class SkeletalMeshComponent; }

namespace toy::kit {

class Character;

using SkyType = SkyMode;
inline constexpr const char* SkyNames[] = {"None", "Weather", "Space"};

struct TimeDesc
{
    bool operator==(const TimeDesc&) const = default;
    int hour{12};
    int minute{};
    float scale{60};
    bool running{true};
    // true は日付・秒まで復元する。false は時刻を引き継ぐ。速度と進行の有無は常に復元する。
    bool restoreOnExit{};
};

struct WeatherDesc
{
    bool operator==(const WeatherDesc&) const = default;
    WeatherType type{WeatherType::CLEAR};
    float intensity{1.f};
    bool overlay{true};
};

struct LightingDesc
{
    bool operator==(const LightingDesc&) const = default;
    // 自動制御中も手動設定は変更せず、自動制御を解除したときに復元する。
    std::optional<bool> automatic; // 未指定なら空の種類に追従する。
    DirectionalLight sun;
    float intensity{1};
    Vector3 ambient{0.5f, 0.5f, 0.5f};
    std::vector<LocalLightDesc> localLights;
};

struct FogDesc
{
    bool operator==(const FogDesc&) const = default;
    FogInfo base; // 保存する基準距離。倍率は描画に渡すときだけ適用する。
    float distanceScale{1.f};
    bool weatherEnabled{};
};

struct CharacterRenderStyle
{
    bool operator==(const CharacterRenderStyle&) const = default;
    bool toon{};
    float outlineFactor{1.f};
    Vector3 outlineColor{.2f, .2f, .2f};

    void Apply(SkeletalMeshComponent& mesh, const CharacterRenderStyle* previous = nullptr) const;
};

struct CharacterRenderOverride
{
    bool operator==(const CharacterRenderOverride&) const = default;
    std::optional<bool> toon;
    std::optional<float> outlineFactor;
    std::optional<Vector3> outlineColor;
};

struct CharacterRendering
{
    bool operator==(const CharacterRendering&) const = default;
    CharacterRenderStyle defaults;
    std::map<std::string, CharacterRenderOverride> overrides;

    CharacterRenderStyle Resolve(const std::string& definitionId) const;
    void Apply(Character& body, const CharacterRendering* previous = nullptr) const;
};

struct EnvironmentDesc
{
    bool operator==(const EnvironmentDesc&) const = default;
    TimeDesc time;
    WeatherDesc weather;
    SkyType sky{SkyType::Weather};
    SpaceDomeSettings space;
    LightingDesc lighting;
    FogDesc fog;
    std::vector<ParticleRef> particles;
    std::optional<PostEffectStage> postEffect;
    CharacterRendering characterRendering;

    void Validate() const;
    bool ResolveAutomaticLighting() const
    {
        return lighting.automatic.value_or(sky == SkyType::Weather);
    }

    EnvironmentSettings::Fog ResolveFog() const;
    float FogFactor(WeatherType type) const;
    float FogFar(WeatherType type) const;
};

} // namespace toy::kit
