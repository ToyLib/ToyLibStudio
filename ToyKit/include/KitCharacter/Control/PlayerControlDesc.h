#pragma once

#include <optional>

namespace toy::kit {

struct PlayerControlDesc
{
    bool operator==(const PlayerControlDesc&) const = default;
    std::optional<bool> lockOn; // 未指定時は近接攻撃の有無に追従する。
    float breakDistance{35.0f};  // この距離を超えるとロックを即時解除
    float lostGraceSec{0.7f};    // 対象を見失ってから解除するまでの猶予（秒）

    float battleIdleBlendSec{};
    float idleBlendSec{};

    // カメラの壁判定は個別に指定できる。既定では周回カメラだけで有効にする。
    bool orbitWallCollision{true};
    bool followWallCollision{};
    float orbitDistanceScale{1.f};
    float followDistance{10.f};
    float followHeight{4.f};
    float followTargetDistance{10.f};
    bool inheritFollowView{true};
};

} // namespace toy::kit
