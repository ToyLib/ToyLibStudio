#pragma once
#include "Graphics/Effect/SceneCaptureTypes.h"
#include "Utils/MathUtil.h"
#include <string>

namespace toy::kit {

enum class CaptureMount { World, FollowActor, FollowBone, LookAt };
inline constexpr const char* CaptureMountNames[] = {"World", "FollowActor", "FollowBone", "LookAt"};

// World 以外の取り付け方法は Fixed カメラ専用。FollowBone では bone に追従先の名前を指定する。
struct CaptureAttachment
{
    CaptureMount mode = CaptureMount::World;
    // 追従時は採用した回転に合わせて位置をずらす。LookAt では注視点にワールド座標で加算する。
    Vector3 position = Vector3::Zero;
    // 基準姿勢に加えるオイラー角（度）。
    Vector3 rotation = Vector3::Zero;
    std::string bone;
    bool followPosition = true, followRotation = true, followScale = false, hideTarget = false;
};

struct CaptureCameraDesc
{
    int width = 512, height = 512;
    float fov = 45, updateHz = 30;
};

struct SceneCaptureDesc
{
    std::string id = "NewCapture";
    CaptureMode mode = CaptureMode::Mirror;
    // camera の幅と高さは画像のピクセル数。area は撮影に使う面の寸法で、
    // 映像を表示する板の width、height とは別に設定できる。
    CaptureCameraDesc camera;
    CaptureAttachment attachment;
    SurfaceInfo area{10, 10};
    bool surface = true;
    SurfaceMode material = SurfaceMode::Mirror;
    float width = 10, height = 10, opacity = 1;
    bool flipX = true, flipY = false;
    Vector3 tint{1, 1, 1};
    float scanlineStrength = 1;
    void Validate() const;
};

} // namespace toy::kit
