//======================================================================
// OrbitCameraComponent.h
//======================================================================
#pragma once

#include "Camera/TrackingCameraComponent.h"
#include "Utils/MathUtil.h"

namespace toy {

//======================================================================
// OrbitCameraComponent
//
//  ・ターゲット Actor の周囲を公転する 3rd Person カメラ
//  ・左手座標系（+Z が奥）前提
//  ・フィールドアクション / 見下ろし寄りのゲーム向け
//
//  主な特徴
//  ------------------------------------------------------------
//  - 左右入力で水平回転（Yaw）
//  - 上下入力で視点の高さを変え、高さに合わせて対象との距離も調整する。
//  - 空中時の Y 追従制御（CameraAirYController）
//
//  - 壁/遮蔽対策：
//    「target→camera のレイ」で遮蔽/衝突を検出し、
//    “上に逃がさず” target 側へ距離を詰める。
//    距離はスムーズに縮め、壁が無ければゆっくり戻す。
//======================================================================
class OrbitCameraComponent : public TrackingCameraComponent
{
public:
    explicit OrbitCameraComponent(class Actor* owner);

    //------------------------------------------------------------------
    // CameraComponent overrides
    //------------------------------------------------------------------
    void OnInput(const struct InputState& state) override;
    void UpdateCamera(float deltaTime) override;

    void OnActivated(const Vector3& prevPos,
                     const Vector3& prevTarget) override;

    //------------------------------------------------------------------
    // Orbit tuning
    //------------------------------------------------------------------
    void SetDistanceScale(float scale);
    // 同一対象の追従カメラから切り替えた直後に呼ぶ。
    void InheritView(const Vector3& eye, const Vector3& target);
    float GetYawSpeed() const { return mYawSpeed; }
    void  SetYawSpeed(float speed) { mYawSpeed = speed; }

private:
    //==================================================================
    // Internal helpers
    //==================================================================
    void   UpdateOrbit(float dt);
    void   UpdateHeightAndDistance(float dt);

    Vector3 ComputeTarget() const;
    Vector3 ComputeIdealPos(const Vector3& target) const;

    void   EnsureInitialPos(const Vector3& idealPos);
    void   ApplyPositionLerp(const Vector3& idealPos, float dt);

    // 壁衝突：許可距離に応じて mDistance をスムーズ更新
    void ApplyWallCollisionDistance(float dt,
                                    const Vector3& target,
                                    const Vector3& desiredPos);


private:
    //==================================================================
    // Orbit base parameters
    //==================================================================
    Vector3 mOffset{0.0f, 4.0f, -5.0f};
    Vector3 mUpVector{Vector3::UnitY};

    float mYawSpeed{};

    // Distance (zoom)
    float mDistanceScale{1.f};
    Vector3 mLookOffset{};
    bool mInherited{};
    float mDistance{};
    float mTargetDistance{};
    float mMinDistance{5.0f};
    float mMaxDistance{20.0f};

    // Height (offset Y)
    float mMinOffsetY{-2.0f};
    float mMaxOffsetY{8.0f};

    // Input accumulation
    float mHeightInput{};

    // Smooth movement
    Vector3 mCurrentPos{};
    bool    mHasCurrentPos{};
    float   mPosLerpSpeed{8.0f};

    // 遮蔽で寄せる補間（強すぎると“飛び”やすいので 12 推奨）
    float   mWallLerpSpeed{12.0f};


    //==================================================================
    // Wall collision tuning (distance control)
    //==================================================================
    float mCollisionShrinkSpeed{20.0f};   // 壁がある時：縮む速度（速め）
    float mCollisionExpandSpeed{6.0f};   // 壁がない時：戻る速度（遅め）
    float mCollisionMinDistance{1.0f};   // 最低距離（詰まりすぎ防止）
};

} // namespace toy
