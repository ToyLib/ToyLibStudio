#pragma once
#include "Camera/CameraComponent.h"
#include "Camera/CameraAirYController.h"

namespace toy {
// 追従カメラ共通の設定。補正の適用順と壁から離れるときの補間は派生側で決める。
class TrackingCameraComponent : public CameraComponent
{
public:
    void SetWallCollisionEnabled(bool enabled) { mWallCollisionEnabled = enabled; }
    bool IsWallCollisionEnabled() const { return mWallCollisionEnabled; }
    void SetFreezeYInAir(bool enabled) { mAirY.SetEnabled(enabled); }
    bool GetFreezeYInAir() const { return mAirY.IsEnabled(); }
    // 着地時に注視点とカメラの高さが追従に戻るまでの時間を、それぞれ秒で指定する。
    void SetRecoverSeconds(float target, float camera) { mAirY.SetRecoverSeconds(target, camera); }
    void SetFallAssistSeconds(float target, float camera) { mAirY.SetFallAssistSeconds(target, camera); }
    void SetFallOutOfViewThreshold(float y, float hysteresis)
    {
        mAirY.SetFallOutOfViewThreshold(y, hysteresis);
    }

protected:
    TrackingCameraComponent(Actor* owner, bool walls)
        : CameraComponent(owner), mWallCollisionEnabled(walls) {}

    void ApplyCameraFloor(Vector3& eye, const Vector3& target) const;
    CameraAirYController mAirY;
    bool mWallCollisionEnabled;
};
} // namespace toy
