#pragma once
#include "Input/InputSystem.h"
#include "Utils/MathUtil.h"

namespace toy {
struct CameraOrbitInput
{
    float yawSpeed;
    float height;

    static CameraOrbitInput Read(const InputState& state)
    {
        const auto stick = state.RightStick();
        return {stick.x * Math::ToRadians(120.f), -stick.y};
    }
};
} // namespace toy
