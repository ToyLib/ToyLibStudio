#pragma once

#include "Utils/MathUtil.h"
#include <algorithm>
#include <cmath>

namespace toy {

// Y 軸を上とするカメラの回り込み。時間とイージングは呼び出し側で制御する。
class CameraTransition
{
public:
    CameraTransition(const Matrix4& startView, const Vector3& eye, const Vector3& target)
        : mStartView(startView), mEye(eye), mTarget(target)
    {
        auto world = startView;
        world.Invert();
        const auto start = world.GetTranslation();
        const auto forward = world.GetZAxis();
        // 元の視線上で、新しい注視点に最も近い前方の点から移動する。
        mStartTarget = start + forward * std::max(1.f, Vector3::Dot(target - start, forward));
        const auto from = start - mStartTarget;
        const auto to = eye - target;
        mStartRadius = std::hypot(from.x, from.z);
        mEndRadius = std::hypot(to.x, to.z);
        mStartHeight = from.y;
        mEndHeight = to.y;
        // 真上・真下では水平の視線がないため、元の右方向から方位を得る。
        const auto right = world.GetXAxis();
        mYaw = mStartRadius > 1.e-6f ? std::atan2(from.x, from.z) : std::atan2(right.z, -right.x);
        mTurn = mEndRadius > 1.e-6f ? std::remainder(std::atan2(to.x, to.z) - mYaw, Math::TwoPi) : 0.f;
    }

    Matrix4 ViewAt(float weight) const
    {
        if (weight <= 0.f)
        {
            return mStartView;
        }
        const float t = std::min(weight, 1.f);
        const float yaw = mYaw + mTurn * t;
        const float s = std::sin(yaw), c = std::cos(yaw);
        const auto target = Vector3::Lerp(mStartTarget, mTarget, t);
        float radius = Math::Lerp(mStartRadius, mEndRadius, t);
        // 鉛直方向を反転する場合も注視点を通過しないように回り込む。
        if (mStartRadius < 1.e-6f && mEndRadius < 1.e-6f && mStartHeight * mEndHeight < 0.f)
        {
            radius += std::sin(Math::Pi * t) * std::min(std::abs(mStartHeight), std::abs(mEndHeight));
        }
        const Vector3 arm(s * radius, Math::Lerp(mStartHeight, mEndHeight, t), c * radius);
        const auto eye = t == 1.f ? mEye : target + arm;
        const auto at = t == 1.f ? mTarget : target;
        auto forward = at - eye;
        if (forward.IsZero())
        {
            forward = Vector3(-s, 0.f, -c);
        }
        // 水平な右方向を基準にすれば、視線と UnitY が平行でも上方向を求められる。
        const auto up = Vector3::Cross(forward, Vector3(-c, 0.f, s));
        return Matrix4::CreateLookAt(eye, eye + forward, up);
    }

private:
    Matrix4 mStartView;
    Vector3 mEye, mTarget, mStartTarget;
    float mStartRadius, mEndRadius, mStartHeight, mEndHeight, mYaw, mTurn;
};

} // namespace toy
