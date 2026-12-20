#include "Graphics/Effect/PointComputeComponent.h"
#include "VKPointCompute.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include <stdexcept>

namespace toy {

PointComputeComponent::PointComputeComponent(Actor* owner, const std::filesystem::path& shader,
                                             std::span<const CloudPoint> initial)
    : Component(owner)
{
    auto* renderer = dynamic_cast<VKRenderer*>(owner->GetApp()->GetRenderer());
    if (!renderer)
    {
        throw std::logic_error("Point compute requires a Vulkan renderer");
    }
    mState = std::make_shared<VKPointCompute>(*renderer, shader);
    Reset(initial);
}

std::weak_ptr<const PointStream> PointComputeComponent::Output() const
{
    return mState;
}

void PointComputeComponent::Dispatch(float deltaTime)
{
    mState->Dispatch(deltaTime);
}

void PointComputeComponent::Reset(std::span<const CloudPoint> initial)
{
    mState->Reset(initial);
}

} // namespace toy
