#include "KitScene/EnvironmentDesc.h"
#include "KitCore/DefinitionPaths.h"
#include "KitCharacter/Character.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include <cmath>
#include <stdexcept>

namespace toy::kit {

void CharacterRenderStyle::Apply(SkeletalMeshComponent& mesh, const CharacterRenderStyle* previous) const
{
    // 環境の更新時は、演出が個体ごとに変更した値を維持する。
    if (!previous || (toon != previous->toon && mesh.GetToon() == previous->toon))
    {
        mesh.SetToonRender(toon);
    }
    if (!previous || (outlineFactor != previous->outlineFactor && mesh.GetContourFactor() == previous->outlineFactor))
    {
        mesh.SetContourFactor(outlineFactor);
    }
    if (!previous || (outlineColor != previous->outlineColor && mesh.GetContourColor() == previous->outlineColor))
    {
        mesh.SetContourColor(outlineColor);
    }
}

void CharacterRendering::Apply(Character& body, const CharacterRendering* previous) const
{
    auto* actor = body.GetActorHandle().Resolve();
    auto* mesh = actor ? actor->GetComponent<SkeletalMeshComponent>() : nullptr;
    if (!mesh)
    {
        return;
    }
    const auto& id = body.DefinitionId();
    const auto style = Resolve(id);
    if (previous)
    {
        const auto before = previous->Resolve(id);
        style.Apply(*mesh, &before);
    }
    else
    {
        style.Apply(*mesh);
    }
}

CharacterRenderStyle CharacterRendering::Resolve(const std::string& definitionId) const
{
    const auto it = overrides.find(definitionId);
    if (it == overrides.end())
    {
        return defaults;
    }
    const auto& style = it->second;
    return {style.toon.value_or(defaults.toon), style.outlineFactor.value_or(defaults.outlineFactor),
            style.outlineColor.value_or(defaults.outlineColor)};
}

EnvironmentSettings::Fog EnvironmentDesc::ResolveFog() const
{
    return {fog.base, fog.distanceScale, sky == SkyType::Weather && fog.weatherEnabled};
}

float EnvironmentDesc::FogFactor(WeatherType type) const
{
    return ResolveFog().weatherDistance ? WeatherFogFactor(type) : 1.f;
}

float EnvironmentDesc::FogFar(WeatherType type) const
{
    return EnvironmentFogFar(ResolveFog(), type);
}

// データの入力元にかかわらず、描画や時計に渡す前に値の範囲を確認する。
void EnvironmentDesc::Validate() const
{
    const auto& d = *this;
    const auto require = [](bool valid, const char* key) {
        if (!valid)
        {
            throw std::invalid_argument(key);
        }
    };
    auto range = [](float value, float low, float high) {
        return std::isfinite(value) && low <= value && value <= high;
    };
    auto positive = [](float v) { return std::isfinite(v) && v >= 0; };
    auto vector = [](const Vector3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
    auto color = [&](const Vector3& v) { return positive(v.x) && positive(v.y) && positive(v.z); };
    auto validateStyle = [&](const CharacterRenderStyle& style)
    {
        require(range(style.outlineFactor, .9f, 1.2f), "characterRendering.outline.factor");
        const auto& rgb = style.outlineColor;
        require(range(rgb.x, 0, 1) && range(rgb.y, 0, 1) && range(rgb.z, 0, 1), "characterRendering.outline.color");
    };
    validateStyle(characterRendering.defaults);
    for (const auto& [id, entry] : characterRendering.overrides)
    {
        require(DefinitionPaths::ValidId(id), "characterRendering.overrides");
        validateStyle(characterRendering.Resolve(id));
    }
    if (d.postEffect)
    {
        require(static_cast<size_t>(d.postEffect->type) < std::size(PostEffectNames) &&
                range(d.postEffect->intensity, 0, 1), "postEffect");
    }
    require(d.time.hour >= 0 && d.time.hour < 24 && d.time.minute >= 0 && d.time.minute < 60, "time");
    require(range(d.time.scale, 0, 86400), "time.scale");
    require(static_cast<size_t>(d.weather.type) < std::size(WeatherNames) && range(d.weather.intensity, 0, 1), "weather");
    require(static_cast<size_t>(d.sky) < std::size(SkyNames), "sky");
    require(range(d.space.starDensity, 0, 1) && range(d.space.starBrightness, 0, 5) &&
            range(d.space.nebulaStrength, 0, 3) && range(d.space.rotationSpeed, -1, 1), "sky");
    const auto& sun = d.lighting.sun;
    require(vector(sun.Position) && vector(sun.Target) && sun.Position != sun.Target,
            "directional position equals target");
    require(color(sun.DiffuseColor) && color(sun.SpecColor) && positive(d.lighting.intensity) &&
            color(d.lighting.ambient), "lighting");
    require(color(d.fog.base.Color) && positive(d.fog.base.MinDist) && std::isfinite(d.fog.base.MaxDist) &&
            d.fog.base.MaxDist > d.fog.base.MinDist && range(d.fog.distanceScale, .1f, 5.f), "fog range");
    for (const auto& particle : d.particles)
    {
        require(DefinitionPaths::ValidId(particle.type) && vector(particle.offset) &&
                std::isfinite(particle.scale) && particle.scale > 0, "particle");
    }
    for (const auto& light : d.lighting.localLights)
    {
        require(light.IsValid(), "localLight");
    }
}

} // namespace toy::kit
