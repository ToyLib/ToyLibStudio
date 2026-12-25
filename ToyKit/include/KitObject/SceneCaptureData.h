#pragma once

#include "Graphics/Effect/SceneCaptureComponent.h"
#include "Graphics/Effect/RenderSurfaceComponent.h"
#include <filesystem>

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

struct SceneCaptureData
{
    std::string id = "NewCapture";
    CaptureMode mode = CaptureMode::Mirror;
    // camera の幅と高さは画像のピクセル数。area は撮影に使う面の寸法で、
    // 映像を表示する板の width、height とは別に設定できる。
    SceneCaptureComponent::Desc camera{.updateHz = 30};
    CaptureAttachment attachment;
    SurfaceInfo area{10, 10};
    bool surface = true;
    SurfaceMode material = SurfaceMode::Mirror;
    float width = 10, height = 10, opacity = 1;
    bool flipX = true, flipY = false;
    Vector3 tint{1, 1, 1};
    float scanlineStrength = 1;
    void ApplySurface(RenderSurfaceComponent& plane) const;
};

std::string CaptureJson(const SceneCaptureData& data);
SceneCaptureData ReadCapture(const std::filesystem::path& file);
// 新規作成時は original を省略する。更新時は読み込み直後の SceneCaptureData を渡す。
// ファイル名から拡張子を除いた部分と data.id は一致させる。
void SaveCapture(const std::filesystem::path& file, const SceneCaptureData& data,
                 const SceneCaptureData* original = nullptr);
// 撮影用コンポーネントを追加し、surface が有効なら表示用の板も同じ Actor に追加する。
// 追従先は戻り値の Bind で指定する。
MountedCapture* AttachCapture(Actor& actor, const SceneCaptureData& data);

} // namespace toy::kit
