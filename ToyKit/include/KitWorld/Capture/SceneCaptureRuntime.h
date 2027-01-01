#pragma once
#include "KitWorld/Capture/SceneCaptureDesc.h"
#include "Graphics/Effect/SceneCaptureComponent.h"

namespace toy::kit {

// 追従先の Actor やボーンから撮影用カメラの姿勢を更新する。
class MountedCapture : public SceneCaptureComponent
{
public:
    explicit MountedCapture(Actor* actor);
    void Bind(ActorHandle target);
    void OnUpdate(float dt) override;
    // 追従先やボーンが見つからない場合、または注視方向が定まらない場合は、
    // カメラの姿勢を変えずに false を返す。
    bool ApplyPose();
    CaptureAttachment attachment;

private:
    ActorHandle mTarget;
    Vector3 mPosition;
    Quaternion mRotation;
    float mScale;
};

// 撮影用コンポーネントを追加し、surface が有効なら表示用の板も同じ Actor に追加する。
// Water は Actor の配置回転に X 軸 90 度を加える。追従先は戻り値の Bind で指定する。
MountedCapture* AttachCapture(Actor& actor, const SceneCaptureDesc& data);

} // namespace toy::kit
