#pragma once

#include "Movement/MoveComponent.h"
#include <optional>

namespace toy {

// カメラや入力を参照せず、ワールド座標で移動と向きを独立して指定する。
// 移動は命令時に一度だけ反映するため、同じ Tick で到着・命中を判定できる。
class AgentMoveComponent final : public MoveComponent
{
public:
    using MoveComponent::MoveComponent;

    // 速度はワールド単位/秒。基底のローカル速度は使わず、壁判定も行わない。
    void MoveBy(const Vector3& displacement);
    void Move(const Vector3& velocity, float dt);

    // 角速度は度/秒。0 以下なら即時に向き、正なら最短方向に補間する。
    // 移動禁止中も旋回できる。旋回禁止中は目標を保持し、新しい命令は無視する。
    void TurnTo(const Quaternion& rotation, float degreesPerSecond = 0.f);
    void StopTurning() { mTarget.reset(); }

private:
    void OnUpdate(float dt) override;
    std::optional<Quaternion> mTarget;
    float mRadiansPerSecond { 0.f };
};

} // namespace toy
