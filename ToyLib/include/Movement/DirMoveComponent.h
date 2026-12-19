#pragma once
#include "Movement/MoveComponent.h"

namespace toy {

//------------------------------------------------------------------------------
// DirMoveComponent
//------------------------------------------------------------------------------
// ・カメラの前方と右方向を XZ 平面に投影し、移動方向の基準にする。
// ・WASD / 左スティック入力を "カメラの向き" に合わせて前後左右へ移動する。
// ・移動後は進行方向へ自然に回転する（AdjustDir）。
//------------------------------------------------------------------------------
class DirMoveComponent : public MoveComponent
{
public:
    DirMoveComponent(class Actor* owner, int updateOrder = 10);

    // メイン更新（カメラ基準移動 → 衝突付き移動 → 向き調整）
    void OnUpdate(float deltaTime) override;

    // 入力受付（左スティック・DPad を速度に反映）
    void OnInput(const struct InputState& state) override;

    // Runtime-controlled characters receive movement through their selected behavior.
    void UseExternalInput(bool enabled) { mExternalInput = enabled; }
    void ApplyInput(const InputState& state);

private:
    bool mExternalInput = false;
    // カメラ基準の移動速度（前後左右の最大値）
    float mSpeed { 9.0f };

    // 前フレーム位置（回転の補助用）
    Vector3 mPrevPosition { Vector3::Zero };

    // 実際に動いた方向へ Actor を向ける
    void AdjustDir(const Vector3& moveDir, float deltaTime);
    
    // ユーザーインプットによる自発的な動きか
    bool mDidMoveByInput { false };
};

} // namespace toy
