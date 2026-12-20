#pragma once
#include "Utils/MathUtil.h"
#include <cmath>

namespace toy {
// eye と target はワールド座標の位置。up は画面の上方向を決める基準ベクトル。
struct CameraPose
{
    Vector3 eye = Vector3::Zero;
    Vector3 target = Vector3::UnitZ;
    Vector3 up = Vector3::UnitY;

    Matrix4 ToViewMatrix() const
    {
        // 同一点や真上からの視点でも正規直交基底を作れるようにする。
        Vector3 at = target;
        Vector3 forward = at - eye;
        if (forward.IsZero())
        {
            forward = Vector3::UnitZ;
            at = eye + forward;
        }
        forward.Normalize();
        Vector3 axis = up;
        if (axis.IsZero())
        {
            axis = Vector3::UnitY;
        }
        axis.Normalize();
        if (std::fabs(Vector3::Dot(forward, axis)) > .99f)
        {
            axis = std::fabs(Vector3::Dot(forward, Vector3::UnitX)) > .99f
                       ? Vector3::UnitZ
                       : Vector3::UnitX;
        }
        return Matrix4::CreateLookAt(eye, at, axis);
    }
};
} // namespace toy
