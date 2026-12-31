#pragma once
#include "Camera/CameraPose.h"
#include "Camera/CameraRegistry.h"
#include "Camera/CameraTransition.h"
#include "Utils/Tween.h"
#include <optional>
#include <vector>

namespace toy {
class IRenderer;
class CameraFloorComponent;

// シーン内のカメラを管理し、描画に使用する視点を選ぶ。
class CameraManager
{
public:
    // 空ハンドルで解除。期限切れの指定は現在の選択を変更しない。
    bool Activate(CameraHandle handle);
    CameraComponent* Resolve(CameraHandle handle) const { return mRegistry.Resolve(handle); }
    CameraHandle ActiveHandle() const { return mActive; }
    CameraComponent* GetActiveCamera() const { return Resolve(mActive); }
    std::size_t CameraCount() const { return mRegistry.Count(); }

    // 出力先は Application が所有する。初期化後に接続し、終了前に切り離す。
    void BindOutput(IRenderer* output) { mOutput = output; }
    // 出力先が未接続の場合や一時視点の使用中は false。成功してもカメラの選択は変わらず、
    // 次に有効なカメラが姿勢を送ると、そのビューで上書きされる。
    bool SetManualView(const Matrix4& view);

    // 一時視点の更新は開始した側が行う。0 は開始失敗。古い ID からの操作は無視する。
    using ViewID = std::uint64_t;
    enum class ViewState { Inactive, Moving, Holding, Returning, Restored };
    [[nodiscard]] ViewID BeginTemporaryView(const Vector3& eye,
                                            const Vector3& target, float seconds,
                                            Ease ease = Ease::SmoothStep);
    // 復帰先を維持したまま、現在の構図から次の構図へ切り替える。
    bool RetargetTemporaryView(ViewID id, const Vector3& eye,
                               const Vector3& target, float seconds);
    // 開始画角と補間の進み具合を保ち、移動する被写体に追従する。
    bool FollowTemporaryView(ViewID id, const Vector3& eye, const Vector3& target);
    bool HasTemporaryView() const { return mView.has_value(); }
    float TemporaryViewWeight(ViewID id) const;
    bool ReturnTemporaryView(ViewID id, float seconds);
    // 復帰したフレームだけ Restored を返す。中断では完了通知を行わない。
    ViewState UpdateTemporaryView(ViewID id, float dt);
    // 出力中の構図を維持して一時視点の所有権だけを解放する。
    bool ReleaseTemporaryView(ViewID id);
    bool CancelTemporaryView(ViewID id);

    // 追従カメラの視点が平面の範囲内にあるときだけ、高さの下限を適用する。
    void ApplyCameraFloor(Vector3& eye, const Vector3& target) const;

private:
    friend class CameraFloorComponent;
    std::vector<const CameraFloorComponent*> mCameraFloors;
    struct TemporaryView
    {
        Matrix4 original;
        CameraTransition path;
        Tween tween;
        bool returning{};
        bool retargeted{};
    };
    std::optional<TemporaryView> mView;
    ViewID mViewID{};
    friend class CameraComponent;
    void Submit(CameraHandle source, const CameraPose& pose);
    IRenderer* mOutput{};
    CameraHandle RegisterCamera(CameraComponent& camera) { return mRegistry.Add(camera); }
    void UnregisterCamera(CameraHandle handle);
    CameraRegistry mRegistry;
    CameraHandle mActive;
};
} // namespace toy
