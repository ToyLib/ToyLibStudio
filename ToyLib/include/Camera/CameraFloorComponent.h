#pragma once
#include "Engine/Core/Component.h"

namespace toy {

// Actor の位置を中心とする水平な正方形。追従カメラだけに作用する。
class CameraFloorComponent final : public Component
{
public:
    CameraFloorComponent(Actor* owner, float size);
    ~CameraFloorComponent() override;
    void Apply(Vector3& eye) const;

private:
    float mHalfSize;
};

} // namespace toy
