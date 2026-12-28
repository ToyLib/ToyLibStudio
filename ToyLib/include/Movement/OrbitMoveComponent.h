#pragma once

#include "Movement/MoveComponent.h"
#include <functional>
#include <utility>

namespace toy {

//=============================================================================
// OrbitMoveComponent
//  対象を中心にした円周方向の移動と、近づく・離れるための半径方向の移動を組み合わせる。
//  中心の Actor は移動直前に取得し、半径は設定範囲に収める。
//=============================================================================
class OrbitMoveComponent : public MoveComponent
{
public:
    OrbitMoveComponent(class Actor* owner, int updateOrder = 10);

    void OnUpdate(float deltaTime) override;
    void OnInput(const struct InputState& state) override;

    // 移動直前に中心を解決する。対象が消滅した場合は nullptr を返す。
    void SetCenterResolver(std::function<Actor*()> resolve) { mResolveCenter = std::move(resolve); }

    // 入力からセットされる速度の最大値（[unit/sec]）
    void SetMaxOrbitSpeed(float s)  { mMaxOrbitSpeed  = s; } // 公転（円周方向）
    void SetMaxRadialSpeed(float s) { mMaxRadialSpeed = s; } // 近づく/離れる（半径方向）

    void SetRadiusRange(float minR, float maxR)
    {
        mMinRadius = minR;
        mMaxRadius = maxR;
    }

private:
    std::function<Actor*()> mResolveCenter;

    float mOrbitRadius{5.0f};        // 現在の距離
    float mMinRadius{1.0f};
    float mMaxRadius{30.0f};

    // ProcessInput で mForwardSpeed / mRightSpeed に入れるときの上限値
    float mMaxOrbitSpeed{5.0f};      // 円周方向の最大速度
    float mMaxRadialSpeed{6.0f};     // 半径方向の最大速度

    float mCurrentAngle{};       // デバッグ用
};

} // namespace toy
