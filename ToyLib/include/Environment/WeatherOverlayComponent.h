#pragma once
#include "Graphics/VisualComponent.h"

namespace toy {
class WeatherOverlayComponent final : public VisualComponent
{
public:
    explicit WeatherOverlayComponent(Actor* owner, int drawOrder = 1000,
                                     VisualLayer layer = VisualLayer::OverlayScreen);
    void GatherRenderItems(RenderQueue& queue) override;
};
} // namespace toy
