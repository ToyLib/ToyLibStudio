#pragma once

namespace toy {

// 被弾時の水平方向の押し戻し。distance は移動する総距離、duration は移動にかける秒数。
struct Knockback
{
    bool operator==(const Knockback&) const = default;
    bool enabled   { true };
    float distance { 1.2f };
    float duration { 0.15f };
};

} // namespace toy
