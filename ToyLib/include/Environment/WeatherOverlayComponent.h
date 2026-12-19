#pragma once
#include "Graphics/VisualComponent.h"

namespace toy {
// EnvironmentSystem の評価結果とカメラの位置から、画面全体に重ねる降水・霧・フレアを組み立てる。
class WeatherOverlayComponent final : public VisualComponent
{
public:
    explicit WeatherOverlayComponent(Actor* owner, int drawOrder = 1000,
                                     VisualLayer layer = VisualLayer::OverlayScreen);
    void GatherRenderItems(RenderQueue& queue) override;
};
} // namespace toy
