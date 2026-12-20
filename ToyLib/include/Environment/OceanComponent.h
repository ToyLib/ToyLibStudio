#pragma once

#include <optional>
#include "Environment/OceanShoreSettings.h"
#include "Environment/GroundPlaneComponent.h"
#include "Render/RenderItemPayloads.h"

namespace toy {

// 波はワールド XZ 上の法線で表現し、地形登録用の平面は変形させない。
class OceanComponent final : public GroundPlaneComponent
{
public:
    explicit OceanComponent(Actor* owner, int drawOrder = 100);
    void OnUpdate(float deltaTime) override;

    void SetHeightMap(std::shared_ptr<const struct OceanHeightMap> map) { mHeightMap = std::move(map); }
    bool HasHeightMap() const { return mHeightMap != nullptr; }
    void SetShoreSettings(const OceanShoreSettings& settings) { mShore = settings; }

    // 一時停止中の編集用。通常の波の位相や設定は変更しない。
    void PreviewSurface(const OceanPayload& surface, float elapsed,
                        const OceanShoreSettings& shore, float deltaTime);
    void ClearPreview() { mPreview.reset(); }

    void SetDeepColor(const Vector3& color) { SetColor(color); }
    void SetShallowColor(const Vector3& color) { mSurface.shallowColor = color; }
    void SetWaveScale(float scale)
    {
        if (scale > 0.f)
        {
            mSurface.waveScale = scale;
        }
    }
    void SetWaveSpeed(float speed) { mWaveSpeed = speed; }
    void SetWaveStrength(float strength) { mSurface.waveStrength = Math::Max(0.f, strength); }
    void SetWindDirection(const Vector2& direction);
    void SetReflectionStrength(float strength) { mSurface.reflection = Math::Clamp(strength, 0.f, 1.f); }
    void SetSunGlitterStrength(float strength) { mSurface.glitter = Math::Max(0.f, strength); }

protected:
    void PrepareSurface(RenderItem& item, RenderQueue& queue) override;

private:
    std::shared_ptr<const OceanHeightMap> mHeightMap;
    OceanShoreSettings mShore;
    std::optional<OceanPayload> mPreview;
    OceanPayload mSurface;
    float mWaveSpeed { 1.f };
};

} // namespace toy
