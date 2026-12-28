#include "Render/LightingManager.h"
#include "Graphics/Light/PointLightComponent.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

namespace toy {

SelectedLocalLights LightingManager::SelectLocalLights(const Vector3& camera) const
{
    SelectedLocalLights selected{};
    std::array<float, kMaxScenePointLights> scores;
    scores.fill(std::numeric_limits<float>::infinity());
    for (const auto* light : mPointLights)
    {
        if (!light || !light->IsEnabled() || !(light->GetIntensity() > 0.f))
        {
            continue;
        }
        const float radius = light->GetRadius();
        if (!(radius > 0.f) || !std::isfinite(radius))
        {
            continue;
        }

        // 距離 / 影響半径の二乗。カメラが範囲外でも、視野内の物体は照らし得る。
        const float score = ((light->GetPosition() - camera) * (1.f / radius)).LengthSq();
        if (!(score < scores.back()))
        {
            continue;
        }

        // 上位だけを保持する。等距離・同スコアは登録順にして入れ替わりを防ぐ。
        const auto pos = std::upper_bound(scores.begin(), scores.end(), score);
        const auto slot = selected.begin() + (pos - scores.begin());
        std::move_backward(pos, scores.end() - 1, scores.end());
        std::move_backward(slot, selected.end() - 1, selected.end());
        *pos = score;
        *slot = light;
    }
    return selected;
}

//-------------------------------------------------------------
// BuildLightData()
//  バックエンド非依存の POD 収集。GL / VK 両方から利用可能。
//-------------------------------------------------------------
SceneLightData LightingManager::BuildLightData(const Matrix4& viewMatrix) const
{
    SceneLightData d;

    // Camera position（view の逆行列から取得）
    Matrix4 invView = viewMatrix;
    invView.Invert();
    d.cameraPos = invView.GetTranslation();

    // Ambient / Sun
    d.ambientColor = mAmbientColor;
    d.sunIntensity = mSunIntensity;

    // Directional light
    d.dirDirection = mDirLight.GetDirection();
    d.dirDiffuse   = mDirLight.DiffuseColor;
    d.dirSpecular  = mDirLight.SpecColor;

    for (const auto* comp : SelectLocalLights(d.cameraPos))
    {
        if (!comp)
        {
            break;
        }
        PointLightData& pl = d.pointLights[d.numPointLights++];
        pl.position  = comp->GetPosition();
        pl.color     = comp->GetColor();
        pl.intensity = comp->GetIntensity();
        pl.constant  = comp->GetConstant();
        pl.linear    = comp->GetLinear();
        pl.quadratic = comp->GetQuadratic();
        pl.radius    = comp->GetRadius();
        comp->ApplyCone(pl);
    }

    // Fog
    d.fogMaxDist = mAtmosphereEnabled ? mFog.MaxDist : 1.e9f;
    d.fogMinDist = mAtmosphereEnabled ? mFog.MinDist : 1.e8f;
    d.fogColor   = mFog.Color;

    return d;
}

void LightingManager::RegisterPointLight(PointLightComponent* light)
{
    if (!light)
    {
        return;
    }

    auto it = std::find(mPointLights.begin(), mPointLights.end(), light);
    if (it == mPointLights.end())
    {
        mPointLights.emplace_back(light);
    }
}

void LightingManager::UnregisterPointLight(PointLightComponent* light)
{
    if (!light)
    {
        return;
    }

    auto it = std::find(mPointLights.begin(), mPointLights.end(), light);
    if (it != mPointLights.end())
    {
        mPointLights.erase(it);
    }
}

} // namespace toy
