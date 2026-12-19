#pragma once

#include "Environment/SkyDomeComponent.h"
#include "Environment/EnvironmentState.h"

namespace toy {

// 全天球の背景。シーンの時刻や照明は変更しない。
class SpaceDomeComponent final : public SkyDomeComponent
{
public:
    explicit SpaceDomeComponent(Actor* owner, int drawOrder = 0);
    void SetSettings(const SpaceDomeSettings& settings) { mSettings = settings; }
    void OnUpdate(float deltaTime) override;

private:
    void FillSkyPayload(SkyDomePayload& sky) const override;
    SpaceDomeSettings mSettings;
    float mAngle { 0 };
};

} // namespace toy
