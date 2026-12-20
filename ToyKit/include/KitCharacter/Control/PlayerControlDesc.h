#pragma once

#include <optional>

namespace toy::kit {

//=============================================================================
// PlayerMotions
//  プレイヤーの動作ごとに、再生するアニメーションのクリップ ID を保持する。
//=============================================================================
struct PlayerMotions
{
    int idle       { 0 };
    int run        { 0 };
    int jump       { 0 };
    int lockOnMove { 0 };
    int attack     { 0 };
    int hitReact   { 0 };
    int death      { 0 };
};

//=============================================================================
// PlayerControlDesc
//  プレイヤー専用の設定。MakePlayerCreateInfo でロックオンとカメラの設定を本体に渡す。
//=============================================================================
struct PlayerControlDesc
{
    PlayerMotions motions;
    std::optional<bool> lockOn; // 未指定時は近接攻撃の有無に追従する。
    float breakDistance      { 35.0f };  // この距離を超えるとロックを即時解除
    float lostGraceSec       { 0.7f };    // 対象を見失ってから解除するまでの猶予（秒）

    // カメラの壁判定は個別に指定できる。既定では周回カメラだけで有効にする。
    bool orbitWallCollision  { true };
    bool followWallCollision { false };
};

} // namespace toy::kit

namespace toy::kit::character {

// 設定キーと表示名を PlayerMotions のメンバに対応付ける。
struct PlayerMotionBinding
{
    const char* key;
    const char* label;
    int PlayerMotions::* member;
    bool once         { false };
    const char* alias { nullptr };
};

inline constexpr PlayerMotionBinding PlayerMotionBindings[] = {
    {"idle", "Idle", &PlayerMotions::idle, false, "Stand"},
    {"run", "Run", &PlayerMotions::run, false, "Walk"},
    {"jump", "Jump", &PlayerMotions::jump, true},
    {"lockOnMove", "Lock-on move", &PlayerMotions::lockOnMove, false, "WalkSS"},
    {"attack", "Attack", &PlayerMotions::attack, true, "Slash"},
    {"hitReact", "Hit reaction", &PlayerMotions::hitReact, true, "Hit1"},
    {"death", "Death", &PlayerMotions::death, true, "Dead"},
};

} // namespace toy::kit::character
