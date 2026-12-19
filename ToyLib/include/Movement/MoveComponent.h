#pragma once

#include "Engine/Core/Component.h"
#include "Utils/MathUtil.h"

namespace toy {

//==============================================================
// MoveComponent
//
// Actor の移動と回転を扱う基底クラス。移動時の壁判定は派生クラスでも共有する。
//
// ・Actor の更新時に OnUpdate() が呼ばれ、速度に応じて位置更新。
// ・派生クラス（FollowMoveComponent, OrbitMoveComponent, FPSMoveComponent など）
//   で入力処理や挙動を上書きしやすいよう、速度パラメータを持つ。
// ・壁すり抜け防止（TryMoveWithRayCheck）にも対応。
//==============================================================
class MoveComponent : public Component
{
public:
    MoveComponent(class Actor* owner, int updateOrder = 10);

    //==============================
    // 毎フレーム更新
    //==============================
    // ・角速度 → 回転更新
    // ・前後/左右/上下 → 位置更新
    // ・壁のレイ判定つき移動もサポート
    void OnUpdate(float deltaTime) override;

    //==============================
    // Getter / Setter
    //==============================
    float GetAngularSpeed()   const { return mAngularSpeed;   }
    float GetForwardSpeed()   const { return mForwardSpeed;   }
    float GetRightSpeed()     const { return mRightSpeed;     }
    float GetVerticalSpeed()  const { return mVerticalSpeed;  }

    void SetAngularSpeed(float speed)  { mAngularSpeed = speed; }
    void SetForwardSpeed(float speed)  { mForwardSpeed = speed; }
    void SetRightSpeed(float speed)    { mRightSpeed   = speed; }
    void SetVerticalSpeed(float speed) { mVerticalSpeed = speed; }

    //==============================
    // 移動可能 ／ 回転可能
    //==============================
    // false にした時点で角速度と移動速度をクリアし、TryMoveWithRayCheck も停止する。
    // 派生クラスが速度を直接設定するときは、入力を反映する前に移動可否を確認する。
    void SetIsMovable(const bool b)
    {
        mIsMovable = b;
        if (!b)
        {
            Reset();
        }
    }
    bool GetIsMovable() const { return mIsMovable; }

    void SetIsTurnable(const bool b) { mIsTurnable = b; }
    bool GetIsTurnable() const { return mIsTurnable; }

    //==============================
    // 移動量リセット
    //==============================
    // ・アニメ中の移動制御や、特殊状態（ダウン、攻撃硬直）で利用。
    void Reset();

    //==============================
    // 壁すり抜け防止移動
    //==============================
    // moveVec はワールド座標系の秒速。内部で deltaTime（秒）を掛ける。
    // 複数の高さで壁を調べ、移動先を制限した後に残っためり込みを補正する。
    // 所有者がいないか移動がロックされている場合だけ false。壁で止まっても true を返す。
    bool TryMoveWithRayCheck(const Vector3& moveVec, float deltaTime);

protected:
    //==============================
    // 移動パラメータ
    //==============================
    float mAngularSpeed  {};   // 角速度（ヨー方向、度/秒）
    float mForwardSpeed  {};   // 前後移動
    float mRightSpeed    {};   // 左右ストレイフ
    float mVerticalSpeed {};   // 上下（主に飛行や重力）

    //==============================
    // ステート管理
    //==============================
    bool mIsMovable  { true };  // 移動可能か（行動ロック時などに false）
    bool mIsTurnable { true };  // 回転可能か
};

} // namespace toy
