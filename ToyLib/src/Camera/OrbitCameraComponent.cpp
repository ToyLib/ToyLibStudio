//======================================================================
// OrbitCameraComponent.cpp
//======================================================================
#include "Camera/OrbitCameraComponent.h"

#include "Engine/Core/Actor.h"
#include "Input/InputSystem.h"
#include "Engine/Core/Application.h"
#include "CameraCollision.h"
#include "CameraOrbitInput.h"

#include <cmath>
#include <cfloat>
#include <algorithm>

namespace toy {

namespace
{
//======================================================================
// FrameRateIndependentAlpha
//  60 FPS での補間率を基準に、今回の経過時間に対応する減衰率を求める。
//  フレーム間隔が変わっても、同じ実時間でほぼ同じ距離だけ追従する。
//======================================================================
float FrameRateIndependentAlpha(float speed, float deltaTime)
{
    constexpr float referenceFPS = 60.0f;

    if (speed <= 0.0f || deltaTime <= 0.0f)
    {
        return 0.0f;
    }

    const float baseAlpha =
        Math::Clamp(speed / referenceFPS, 0.0f, 1.0f);

    // baseAlpha == 1 のとき pow(0, ...) を避けて即追従
    if (baseAlpha >= 1.0f)
    {
        return 1.0f;
    }

    const float alpha =
        1.0f -
        std::pow(
            1.0f - baseAlpha,
            deltaTime * referenceFPS
        );

    return Math::Clamp(alpha, 0.0f, 1.0f);
}

} // namespace


//======================================================================
// Constructor
//======================================================================
OrbitCameraComponent::OrbitCameraComponent(Actor* owner)
    : TrackingCameraComponent(owner, true)
{
    // 初期距離を mOffset から算出
    mDistance = mOffset.Length();
    mDistance = Math::Clamp(mDistance, mMinDistance, mMaxDistance);
    mTargetDistance = mDistance;

    // Y オフセットを制限
    mOffset.y = Math::Clamp(mOffset.y, mMinOffsetY, mMaxOffsetY);

}


//======================================================================
// OnActivated
//======================================================================
void OrbitCameraComponent::OnActivated(const Vector3& prevPos,
                                       const Vector3& /*prevTarget*/)
{
    mInherited = false;
    mLookOffset = Vector3::Zero;
    mCurrentPos    = prevPos;
    mHasCurrentPos = true;

    Vector3 target = ComputeTarget();

    // AirY の基準も同期（切替直後に急変しないように）
    mAirY.Reset(GetOwner(), prevPos, target);

    mCameraPosition = prevPos;
    mCameraTarget   = target;
}


void OrbitCameraComponent::SetDistanceScale(float scale)
{
    if (std::isfinite(scale) && scale > 0.f)
    {
        mDistanceScale = scale;
    }
}

void OrbitCameraComponent::InheritView(const Vector3& eye, const Vector3& target)
{
    const auto pivot = ComputeTarget();
    const auto offset = (eye - pivot) * (1.f / mDistanceScale);
    if ((eye - target).IsZero() || offset.IsZero())
    {
        return;
    }
    mOffset = offset;
    mDistance = mTargetDistance = offset.Length();
    mCurrentPos = mCameraPosition = eye;
    mHasCurrentPos = true;
    mCameraTarget = target;
    mLookOffset = target - pivot;
    mInherited = true;
    mYawSpeed = mHeightInput = 0.f;
    mAirY.Reset(GetOwner(), eye, target);
}

//======================================================================
// ProcessInput
//======================================================================
void OrbitCameraComponent::OnInput(const InputState& state)
{
    const auto input = CameraOrbitInput::Read(state);
    mYawSpeed = input.yawSpeed;
    mHeightInput = input.height;
}


//======================================================================
// UpdateCamera (main loop)
//======================================================================
void OrbitCameraComponent::UpdateCamera(float dt)
{
    //--------------------------------------------------------------
    // 0) 入力による公転・高さ変更
    //--------------------------------------------------------------
    if (std::abs(mHeightInput) > 1.e-4f || std::abs(mYawSpeed) > Math::NearZeroEpsilon)
    {
        mInherited = false;
    }
    if (!mInherited)
    {
        mLookOffset *= 1.f - FrameRateIndependentAlpha(8.f, dt);
    }
    UpdateOrbit(dt);
    UpdateHeightAndDistance(dt);

    //--------------------------------------------------------------
    // 1) 注視点
    //--------------------------------------------------------------
    Vector3 target = ComputeTarget();

    //--------------------------------------------------------------
    // 2) 現在距離を前提とした理想位置
    //--------------------------------------------------------------
    Vector3 idealPos = ComputeIdealPos(target);

    //--------------------------------------------------------------
    // 3) 壁衝突
    //
    // mDistance を
    //
    //  ・壁あり → allowedDist へ素早く縮める
    //  ・壁なし → mTargetDistance へ戻す
    //
    // 距離追従はここで一元管理する。
    //--------------------------------------------------------------
    ApplyWallCollisionDistance(dt, target, idealPos);

    //--------------------------------------------------------------
    // 4) mDistance が変化したので理想位置を再計算
    //--------------------------------------------------------------
    idealPos = ComputeIdealPos(target);

    //--------------------------------------------------------------
    // 5) カメラ位置追従
    //--------------------------------------------------------------
    EnsureInitialPos(idealPos);
    ApplyPositionLerp(idealPos, dt);

    Vector3 cameraPos = mCurrentPos;

    //--------------------------------------------------------------
    // 6) 空中Y制御
    //--------------------------------------------------------------
    target += mLookOffset;
    mAirY.Apply(GetOwner(), dt, cameraPos, target);
    // 前方の注視点と操作キャラの間の壁は遮蔽補正に含めない。
    const auto pivot = target - mLookOffset;

    //--------------------------------------------------------------
    // 7) 壁による遮蔽回避
    //--------------------------------------------------------------
    if (const auto wall = mWallCollisionEnabled ? camera::FindWall(*GetOwner(), pivot, cameraPos) : std::nullopt)
    {
        const float limit = Math::Clamp(wall->distance - camera::WallMargin,
                                        mCollisionMinDistance, wall->rayLength);
        const auto desired = pivot + wall->direction * limit;
        cameraPos = Vector3::Lerp(cameraPos, desired, FrameRateIndependentAlpha(mWallLerpSpeed, dt));
    }

    //--------------------------------------------------------------
    // 8) 地面衝突補正
    //--------------------------------------------------------------
    camera::ResolveGround(*GetOwner(), cameraPos, target, FrameRateIndependentAlpha(18.0f, dt));

    //--------------------------------------------------------------
    // 9) 最終状態
    //--------------------------------------------------------------
    ApplyCameraFloor(cameraPos, target);
    mCurrentPos = cameraPos;

    SubmitPose({cameraPos, target, mUpVector});
}


//======================================================================
// Orbit rotation
//
// mYawSpeed : rad/sec
//======================================================================
void OrbitCameraComponent::UpdateOrbit(float dt)
{
    if (Math::Abs(mYawSpeed) <= Math::NearZeroEpsilon)
    {
        return;
    }

    const Quaternion yawRot(
        Vector3::UnitY,
        mYawSpeed * dt
    );

    mOffset =
        Vector3::Transform(mOffset, yawRot);

    mUpVector =
        Vector3::Transform(mUpVector, yawRot);
}


//======================================================================
// Height & distance control
//
// ここでは
//
//  ・高さ変更
//  ・高さに応じた「目標距離 mTargetDistance」の算出
//
// のみを行う。
//
// 実際の mDistance の追従は ApplyWallCollisionDistance() に
// 一元化する。
//======================================================================
void OrbitCameraComponent::UpdateHeightAndDistance(float dt)
{
    if (mInherited)
    {
        return;
    }
    constexpr float heightSpeed = 7.0f;

    //--------------------------------------------------------------
    // 高さ操作
    //--------------------------------------------------------------
    if (std::fabs(mHeightInput) > 1e-4f)
    {
        mOffset.y +=
            mHeightInput *
            heightSpeed *
            dt;

        mOffset.y =
            Math::Clamp(
                mOffset.y,
                mMinOffsetY,
                mMaxOffsetY
            );
    }

    // 入力は1フレームで消費
    mHeightInput = 0.0f;

    //--------------------------------------------------------------
    // 高さ → 理想距離
    //--------------------------------------------------------------
    const float range =
        mMaxOffsetY - mMinOffsetY;

    float t = 0.0f;

    if (Math::Abs(range) > Math::NearZeroEpsilon)
    {
        t =
            (mOffset.y - mMinOffsetY) /
            range;

        t = Math::Clamp(t, 0.0f, 1.0f);
    }

    mTargetDistance =
        mMinDistance +
        (mMaxDistance - mMinDistance) * t;

    //--------------------------------------------------------------
    // 高さ変更で mOffset の方向が変わっている可能性があるので、
    // 現在の mDistance を維持したまま方向だけ反映する。
    //--------------------------------------------------------------
    Vector3 dir = mOffset;

    if (!dir.IsZero())
    {
        dir.Normalize();
        mOffset = dir * mDistance;
    }
}


//======================================================================
// Target / Ideal position
//======================================================================
Vector3 OrbitCameraComponent::ComputeTarget() const
{
    return
        GetOwner()->GetPosition() +
        Vector3(0.0f, 2.5f, 0.0f);
}

Vector3 OrbitCameraComponent::ComputeIdealPos(
    const Vector3& target) const
{
    return target + mOffset * mDistanceScale;
}


//======================================================================
// Initial position handling
//======================================================================
void OrbitCameraComponent::EnsureInitialPos(
    const Vector3& idealPos)
{
    if (!mHasCurrentPos)
    {
        mCurrentPos    = idealPos;
        mHasCurrentPos = true;

        Vector3 target = ComputeTarget();

        mAirY.Reset(
            GetOwner(),
            mCurrentPos,
            target
        );
    }
}


//======================================================================
// Position lerp
//
// 60FPS時の既存フィーリングを維持しながら
// FPS非依存の補間にする。
//======================================================================
void OrbitCameraComponent::ApplyPositionLerp(
    const Vector3& idealPos,
    float dt)
{
    const float alpha =
        FrameRateIndependentAlpha(
            mPosLerpSpeed,
            dt
        );

    mCurrentPos =
        Vector3::Lerp(
            mCurrentPos,
            idealPos,
            alpha
        );
}


void OrbitCameraComponent::ApplyWallCollisionDistance(
    float dt, const Vector3& target, const Vector3& desiredPos)
{
    const auto wall = mWallCollisionEnabled ? camera::FindWall(*GetOwner(), target, desiredPos) : std::nullopt;
    const float distance = wall ? std::max(wall->distance - camera::Radius, mCollisionMinDistance) / mDistanceScale
                                : mTargetDistance;
    const float speed = wall ? mCollisionShrinkSpeed : mCollisionExpandSpeed;
    mDistance += (distance - mDistance) * FrameRateIndependentAlpha(speed, dt);

    mDistance =
        Math::Clamp(
            mDistance,
            mInherited ? std::min(mMinDistance, mTargetDistance) : mMinDistance,
            mInherited ? std::max(mMaxDistance, mTargetDistance) : mMaxDistance
        );

    //--------------------------------------------------------------
    // mOffsetの方向を維持して距離だけ更新
    //--------------------------------------------------------------
    Vector3 dir = mOffset;

    if (dir.IsZero())
    {
        dir =
            Vector3(
                0.0f,
                0.0f,
                -1.0f
            );
    }

    dir.Normalize();

    mOffset =
        dir * mDistance;
}

} // namespace toy
