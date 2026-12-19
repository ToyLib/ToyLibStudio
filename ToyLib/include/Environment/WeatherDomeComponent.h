#pragma once
#include "Environment/SkyDomeComponent.h"

namespace toy {
// 空の描画だけを担当する。太陽と月の方向は画面効果と共通。
class WeatherDomeComponent final : public SkyDomeComponent
{
public:
    explicit WeatherDomeComponent(Actor* owner) : SkyDomeComponent(owner) {}
private:
    void FillSkyPayload(SkyDomePayload& sky) const override;
};
} // namespace toy
