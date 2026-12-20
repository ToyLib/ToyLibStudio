//======================================================================
// CameraComponent
//
// Actor に取り付け、UpdateCamera() で求めた視点を SubmitPose() で CameraManager に渡す。
// 新しく選択されると OnActivated() に前のカメラの位置と注視点が渡る。
// 直前のカメラがない場合はどちらもゼロベクトルになる。
//======================================================================
#pragma once
#include "Camera/CameraPose.h"
#include "Camera/CameraRegistry.h"

#include "Engine/Core/Component.h"
#include "Utils/MathUtil.h"
#include "Engine/Core/Actor.h"
#include "Engine/Core/Application.h"
#include <memory>

namespace toy {

// Actor に取り付けた視点から描画に使うカメラ情報を提供する。
class CameraComponent : public Component
{
public:
    CameraComponent(class Actor* owner, int updateOrder = 200);
    virtual ~CameraComponent();
    CameraHandle Handle() const { return mHandle; }

    //------------------------------------------------------------------
    // Component::OnUpdate()
    //
    //  選択中かつ有効なカメラを更新する。一時視点の間は通常カメラの更新を休止する。
    //------------------------------------------------------------------
    void OnUpdate(float deltaTime) override;

    //------------------------------------------------------------------
    // 各カメラ固有の挙動
    //
    //  ・派生クラスで「位置更新」「ターゲット更新」
    //  ・最後に 視点を SubmitPose() で登録する想定
    //------------------------------------------------------------------
    virtual void UpdateCamera(float deltaTime) {}

    //------------------------------------------------------------------
    // 有効 / 無効
    //
    //  ・CameraManager がアクティブ切替時に制御
    //  ・無効の場合は OnUpdate() から UpdateCamera() を呼ばない
    //------------------------------------------------------------------
    bool GetIsEnabled() const { return mIsEnabled; }
    void SetIsEnabled(bool enable) { mIsEnabled = enable; }

    //------------------------------------------------------------------
    // 現在のカメラ位置 / 注視点
    //
    //  ・CameraManager が
    //        prevPos / prevTarget として取得するために使用
    //------------------------------------------------------------------
    const Vector3& GetCameraPosition() const { return mCameraPosition; }
    const Vector3& GetCameraTarget()   const { return mCameraTarget;   }

    //------------------------------------------------------------------
    // OnActivated()
    //
    //  ・「このカメラがアクティブになった瞬間」に CameraManager が呼ぶ
    //  ・引数：
    //        prevPos    = 直前まで使われていたカメラ位置
    //        prevTarget = 直前まで使われていた注視点
    //
    //  ・スムーズな遷移をしたい場合は、
    //        - これを使って初期状態を合わせる
    //        - そこから Lerp / Spring などで理想カメラへ寄せる
    //------------------------------------------------------------------
    virtual void OnActivated(const Vector3& prevPos,
                             const Vector3& prevTarget)
    {
        // デフォルトは何もしない
    }

protected:
    //------------------------------------------------------------------
    // 派生クラスが毎フレーム更新する値
    //
    //  ・CameraManager はこの値を参照して
    //      prevPos / prevTarget を取得する
    //------------------------------------------------------------------
    Vector3 mCameraPosition { Vector3::Zero };
    Vector3 mCameraTarget   { Vector3::Zero };

    void SubmitPose(const CameraPose& pose);

    bool mIsEnabled { true };

private:
    CameraHandle mHandle;
};

} // namespace toy
