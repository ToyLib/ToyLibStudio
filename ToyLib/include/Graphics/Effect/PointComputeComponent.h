#pragma once

#include "Graphics/Effect/PointCloudComponent.h"
#include <filesystem>

namespace toy {

// Vulkan 専用。表示の有無や描画パスの回数にかかわらず、呼び出し側が Dispatch で計算を進める。
// Output は描画側に渡す弱参照。計算元の Component を破棄しても描画側が寿命を延ばさない。
class PointComputeComponent final : public Component
{
public:
    PointComputeComponent(Actor* owner, const std::filesystem::path& shader,
                          std::span<const CloudPoint> initial);
    std::weak_ptr<const PointStream> Output() const;
    void Dispatch(float deltaTime);
    void Reset(std::span<const CloudPoint> initial);

private:
    std::shared_ptr<class VKPointCompute> mState;
};

} // namespace toy
