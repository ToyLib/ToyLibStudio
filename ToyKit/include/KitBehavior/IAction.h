#pragma once

#include "KitGameplay/MovementUtil.h"
#include "KitPrefab/Prefab.h"

namespace toy::kit {

//=============================================================================
// ActionContext
//  行動と遷移条件に渡す情報。参照は各コールバック内でのみ使う。
//  移動後の位置を判定に反映するため、対象との水平距離は呼び出すたびに求める。
//=============================================================================
struct ActionContext
{
    Prefab& body;
    Prefab* target;        // 対象がいない場合は nullptr（距離は無限大）
    float elapsedTime;     // 現在の状態に入ってからの経過時間（秒）
    float duration;        // 状態に入るときに決めた行動時間（秒）
    Vector3 homePosition;  // Behavior 開始時の位置

    float TargetDistance() const
    {
        return target ? GetDistanceXZ(body, target->GetPosition()) : Math::Infinity;
    }
};

// 同じ状態に戻るときもインスタンスを再利用する。行動ごとの初期化は OnEnter で行う。
class IAction
{
public:
    virtual ~IAction() = default;
    virtual void OnEnter(const ActionContext& ctx) {}

    // 更新中に本体を動かすと、直後の遷移条件は移動後の TargetDistance() を参照する。
    virtual void OnUpdate(const ActionContext& ctx, float deltaTime) {}
    // 外側の Behavior に戻ったときは抽選や目的地を維持し、表示だけを復元する。
    virtual void OnResume(const ActionContext& ctx) {}
    virtual void OnExit(const ActionContext& ctx) {}
};

} // namespace toy::kit
