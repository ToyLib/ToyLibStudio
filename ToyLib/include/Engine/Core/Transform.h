#pragma once
#include "Utils/MathUtil.h"
#include <algorithm>
#include <optional>

namespace toy::detail {

// 位置、回転、拡大率をまとめ、ローカル座標からワールド座標への変換を管理する。
class Transform
{
public:
    const Vector3& Position() const { return mPosition; }
    const Quaternion& Rotation() const { return mRotation; }
    const Quaternion& Pose() const { return mPoseRotation; }
    float Scale() const { return mScale; }
    const Matrix4& World() const { return mWorldTransform; }
    const Matrix4& RenderWorld() const { return mRenderWorldTransform; }

    void SetScale(float scale) { mScale = scale; mWorldDirty = true; }
    void SetRotation(const Quaternion& rotation) { mRotation = rotation; mWorldDirty = true; }
    void SetPose(const Quaternion& pose) { mPoseRotation = pose; mPoseDirty = true; }

    void SetPosition(const Vector3& pos)
    {
        mPosition = pos;
        if (mPositionBoundsXZ)
        {
            const auto& bounds = *mPositionBoundsXZ;
            mPosition.x = std::clamp(mPosition.x, bounds.min.x, bounds.max.x);
            mPosition.z = std::clamp(mPosition.z, bounds.min.z, bounds.max.z);
        }
        mWorldDirty = true;
    }

    void SetPositionBoundsXZ(const Vector3& min, const Vector3& max)
    {
        mPositionBoundsXZ = PositionBoundsXZ{
            Vector3{std::min(min.x, max.x), 0.0f, std::min(min.z, max.z)},
            Vector3{std::max(min.x, max.x), 0.0f, std::max(min.z, max.z)},
        };
        SetPosition(mPosition);
    }

    // 描画用の姿勢だけが変わったときは物理系への通知を発生させない。
    bool Recompute()
    {
        if (!mWorldDirty && !mPoseDirty)
        {
            return false;
        }
        const bool changed = mWorldDirty;
        if (changed)
        {
            mWorldTransform = Matrix4::CreateScale(mScale);
            mWorldTransform *= Matrix4::CreateFromQuaternion(mRotation);
            mWorldTransform *= Matrix4::CreateTranslation(mPosition);
        }
        mRenderWorldTransform = Matrix4::CreateFromQuaternion(mPoseRotation) * mWorldTransform;
        mWorldDirty = mPoseDirty = false;
        return changed;
    }

private:
    Matrix4     mWorldTransform { Matrix4::Identity };     // ワールド行列
    struct PositionBoundsXZ
    {
        Vector3 min;
        Vector3 max;
    };
    std::optional<PositionBoundsXZ> mPositionBoundsXZ;

    Vector3     mPosition       { Vector3::Zero };         // 位置（ワールド）
    Quaternion  mRotation       { Quaternion::Identity };  // 回転（ワールド）
    float       mScale          { 1.0f };                  // スケール（ワールド）
    bool        mWorldDirty { true };
    bool        mPoseDirty { true };

    //=========================================================================
    // Pose (render-only)
    //=========================================================================
    Quaternion  mPoseRotation         { Quaternion::Identity };
    Matrix4     mRenderWorldTransform { Matrix4::Identity };
};
} // namespace toy::detail
